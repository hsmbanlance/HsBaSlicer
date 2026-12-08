/** @file ColoredMesh.hpp
 * @brief Standalone per-face colour carrier for the coating (painting) pipeline.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_COLOREDMESH_HPP
#define HSBA_SLICER_COLOREDMESH_HPP

#include <Eigen/Dense>

#include <string>
#include <string_view>
#include <vector>

#include "2D/FloatPolygons.hpp"

namespace HsBa::Slicer
{
/**
 * @struct ColorChannel
 * @brief One ink channel: a named colour shared by a group of faces.
 */
struct ColorChannel
{
    std::string name;                        ///< Material name from .mtl, or a generated "#rrggbb" label for .ply.
    Eigen::Vector3f rgb{0.0F, 0.0F, 0.0F};   ///< Diffuse colour, normalized to [0, 1].
};

/**
 * @class ColoredMesh
 * @brief Triangle mesh that keeps the face colours of an authored model.
 *
 * Deliberately *not* an IModel subclass: colour is only consumed by the coating
 * pipeline, so it stays out of the shared model interface, out of the geometry
 * pool and out of every other pipeline. The class only knows how to read the formats that can
 * actually carry per-face colour without extra dependencies - a Wavefront .obj plus its .mtl
 * library, a .ply with color properties, and a glTF (.glb/.gltf) whose material base colour, or
 * COLOR_0 vertices, mark the inked area - and how to turn a colour into a horizontal XY coverage
 * region. The glTF reader is optional: without the cgltf dependency the two classic formats are all
 * that is accepted.
 *
 * Faces without a colour keep the kNoChannel index, which lets an uncoloured
 * coating zone behave exactly as it did before colours existed.
 */
class ColoredMesh final
{
public:
    /// Channel index of an uncoloured face.
    static constexpr int kNoChannel = -1;

    ColoredMesh() = default;

    /**
     * @brief Read colours and geometry from a file.
     * @param fileName UTF-8 path; only .obj (with .mtl), .ply and .glb/.gltf carry colours.
     * @return true when the file parsed as a triangle mesh, false otherwise. A
     *         successful load may still be uncoloured - check HasColors().
     */
    bool Load(std::string_view fileName);

    /**
     * @brief Check whether an extension is one ColoredMesh can read.
     * @param fileName File name or path.
     * @return true for .obj, .ply and - when cgltf is available - .glb/.gltf, false for every other
     *         format.
     */
    static bool Supports(std::string_view fileName);

    /**
     * @brief Name the readable colour-source formats for a diagnostic message.
     * @return Format list matching what Supports() actually accepts in this build, so an error text
     *         never promises a glTF source to a build configured without cgltf.
     */
    static std::string_view SupportedFormats() noexcept;

    /// Per-vertex positions, row-wise (N x 3), in the units of the source file.
    const Eigen::MatrixXf& Vertices() const noexcept { return vertices_; }
    /// Triangle vertex indices (M x 3).
    const Eigen::MatrixXi& Faces() const noexcept { return faces_; }
    /// Channel index per triangle, same length as Faces().size(); kNoChannel when uncoloured.
    const std::vector<int>& FaceChannel() const noexcept { return faceChannel_; }
    /**
     * @brief Triangle indices belonging to one channel.
     *
     * Built once and cached, so a caller that walks a single channel per coating level does not
     * rescan the whole mesh.
     * @param channel Palette index; an out-of-range channel yields an empty list.
     */
    const std::vector<int>& ChannelFaces(int channel) const;
    /// Palette of the loaded file, in first-seen order.
    const std::vector<ColorChannel>& Channels() const noexcept { return channels_; }
    /// Whether any face carries a colour.
    bool HasColors() const noexcept { return !channels_.empty(); }
    /// Number of colour channels.
    int ChannelCount() const noexcept { return static_cast<int>(channels_.size()); }
    /// Path the colours were read from (UTF-8), empty before a successful Load.
    const std::string& SourcePath() const noexcept { return fileName_; }

    /**
     * @brief Look a channel up by name, case-insensitively.
     * @param name Material or generated channel name.
     * @return Channel index, or kNoChannel when absent.
     */
    int FindChannel(std::string_view name) const;

    /**
     * @brief Look a channel up by colour.
     * @param rgb Desired colour, components in [0, 1].
     * @param tolerance Maximum per-component distance still considered a match.
     * @return Nearest matching channel index, or kNoChannel when nothing is close enough.
     */
    int FindChannel(const Eigen::Vector3f& rgb, float tolerance) const;

    /**
     * @brief Resolve a textual colour spec against the palette.
     *
     * Tries a case-insensitive material name first, then a colour literal
     * (see ParseColor) matched within @p tolerance.
     * @param spec Name or colour literal.
     * @param tolerance Colour distance used for the literal branch.
     * @return Channel index, or kNoChannel.
     */
    int ResolveChannel(std::string_view spec, float tolerance) const;

    /**
     * @brief Colour of one channel.
     * @param channel Channel index; invalid values yield black.
     * @return The stored rgb triplet.
     */
    Eigen::Vector3f ChannelColor(int channel) const;

    /**
     * @brief XY coverage of one channel inside a horizontal slab.
     *
     * Each triangle of the channel is clipped against z >= zMin and z < zMax and
     * the surviving polygon is projected onto the XY plane. Used to turn an
     * authored surface colour into the area that has to be inked at that height.
     * @param channel Channel index.
     * @param zMin Lower slab bound (inclusive).
     * @param zMax Upper slab bound (exclusive).
     * @return Projected polygons; empty when the channel misses the slab or only stands in it vertically.
     */
    PolygonsD ChannelSlabFootprint(int channel, double zMin, double zMax) const;

    /**
     * @brief Whether one channel has any face reaching into a horizontal slab.
     *
     * Complements ChannelSlabFootprint: a colour painted onto vertical walls does reach a slab while
     * its projected area stays zero, so a caller that only looked at the footprint could not tell
     * "colour stands here" apart from "colour is elsewhere".
     * @param channel Channel index.
     * @param zMin Lower slab bound (inclusive).
     * @param zMax Upper slab bound (exclusive).
     * @return true when at least one face of the channel crosses the slab.
     */
    bool ChannelCrossesSlab(int channel, double zMin, double zMax) const;

    /// Translate the colour source so it stays aligned with the sliced model.
    void Translate(const Eigen::Vector3f& translation);
    /// Rotate the colour source by a quaternion.
    void Rotate(const Eigen::Quaternionf& rotation);
    /// Uniformly scale the colour source.
    void Scale(float scale);
    /// Apply a 4x4 homogeneous transform to the colour source.
    void Transform(const Eigen::Matrix4f& transform);
    /// Axis-aligned bounding box of the colour source.
    void BoundingBox(Eigen::Vector3f& min, Eigen::Vector3f& max) const;

    /**
     * @brief Parse a colour literal.
     *
     * Accepted forms: "#rrggbb"/"rrggbb", or one to three numeric components
     * ("0.8, 0.1, 0.1"). Components larger than 1 are read as 0-255 values.
     * @param spec Literal text.
     * @param rgb Parsed colour in [0, 1] on success.
     * @return true when the literal could be parsed.
     */
    static bool ParseColor(std::string_view spec, Eigen::Vector3f& rgb);

private:
    /// Read an .obj together with the .mtl libraries it references.
    bool LoadObj(const std::string& path);
    /// Read a .ply with per-face or per-vertex colour properties.
    bool LoadPly(const std::string& path);
    /**
     * @brief Read a .glb/.gltf whose primitives carry a material or COLOR_0 vertices.
     *
     * Always declared, and always returns false when the build has no cgltf, so the dispatch in
     * Load() does not need a conditional member.
     */
    bool LoadGltf(const std::string& path);
    /// Append a palette entry, returning its index.
    int AddChannel(const std::string& name, const Eigen::Vector3f& rgb);

    Eigen::MatrixXf vertices_{};
    Eigen::MatrixXi faces_{};
    std::vector<int> faceChannel_{};
    std::vector<ColorChannel> channels_{};
    std::string fileName_;
    /// Channel index -> triangle indices, filled on first ChannelFaces call.
    mutable std::vector<std::vector<int>> channelFaces_;
};
}  // namespace HsBa::Slicer

#endif  // HSBA_SLICER_COLOREDMESH_HPP
