/** @file ColoredMesh.cpp
 * @brief Implementation of the coating-only per-face colour carrier.
 * @author HsBa
 */
#include "ColoredMesh.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <sstream>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include <igl/list_to_matrix.h>
#include <igl/polygon_corners.h>
#include <igl/polygons_to_triangles.h>
#include <igl/readOBJ.h>
#include <igl/readPLY.h>

#ifdef USE_GLTF
// cgltf is a single-file loader shipped as a header-only port: the implementation half of the
// header has to be compiled into exactly one translation unit, and this file is that unit.
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#endif

#include "base/ModelFormat.hpp"
#include "base/encoding_convert.hpp"

namespace HsBa::Slicer
{
namespace
{
// Projected polygons smaller than this (square model units) are clipping noise,
// not an area worth an ink channel.
constexpr double kMinSlabArea = 1e-9;

std::string Lower(std::string_view text)
{
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return out;
}

std::string Trim(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
    {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first, last - first + 1));
}

// newmtl/usemtl names are compared on their first token: libigl scans usemtl with
// sscanf("%s"), so anything past the first whitespace is already lost there.
std::string NameToken(std::string_view text)
{
    const std::string trimmed = Trim(text);
    const std::size_t space = trimmed.find_first_of(" \t");
    return space == std::string::npos ? trimmed : trimmed.substr(0, space);
}

int HexValue(char ch)
{
    if (ch >= '0' && ch <= '9')
    {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f')
    {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F')
    {
        return ch - 'A' + 10;
    }
    return -1;
}

int ColorByte(float value)
{
    return static_cast<int>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

// Channel label used for formats that carry no material names.
std::string HexName(const Eigen::Vector3f& rgb)
{
    char buffer[8] = "";
    std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x", ColorByte(rgb.x()), ColorByte(rgb.y()), ColorByte(rgb.z()));
    return std::string(buffer);
}

Eigen::Vector3f ClampColor(const Eigen::Vector3f& rgb)
{
    return Eigen::Vector3f(std::clamp(rgb.x(), 0.0F, 1.0F), std::clamp(rgb.y(), 0.0F, 1.0F),
                           std::clamp(rgb.z(), 0.0F, 1.0F));
}

std::string DirectoryOf(const std::string& path)
{
    const std::size_t sep = path.find_last_of("/\\");
    return sep == std::string::npos ? std::string() : path.substr(0, sep + 1);
}

/**
 * @brief Read the material blocks of one .mtl file.
 *
 * Kept minimal on purpose: the only property the coating pipeline needs is the
 * diffuse colour, with ambient as a fallback for files that never set Kd.
 * @param localPath .mtl path in local encoding.
 * @param colors Palette filled with lowercased material names.
 */
void ParseMtl(const std::string& localPath, std::unordered_map<std::string, Eigen::Vector3f>& colors)
{
    std::ifstream in(localPath);
    if (!in)
    {
        return;
    }
    std::string current;
    Eigen::Vector3f diffuse = Eigen::Vector3f::Zero();
    Eigen::Vector3f ambient = Eigen::Vector3f::Zero();
    bool hasDiffuse = false;
    const auto flush = [&colors, &current, &diffuse, &ambient, &hasDiffuse] {
        if (!current.empty() && colors.find(Lower(current)) == colors.end())
        {
            colors.emplace(Lower(current), hasDiffuse ? ClampColor(diffuse) : ClampColor(ambient));
        }
    };
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream ss(line);
        std::string keyword;
        if (!(ss >> keyword))
        {
            continue;
        }
        const std::string key = Lower(keyword);
        if (key == "newmtl")
        {
            flush();
            std::string rest;
            std::getline(ss, rest);
            current = NameToken(rest);
            diffuse = ambient = Eigen::Vector3f::Zero();
            hasDiffuse = false;
        }
        else if (key == "kd" || key == "ka")
        {
            float r = 0.0F;
            float g = 0.0F;
            float b = 0.0F;
            if (!(ss >> r >> g >> b))
            {
                continue;
            }
            if (key == "kd")
            {
                diffuse = Eigen::Vector3f(r, g, b);
                hasDiffuse = true;
            }
            else
            {
                ambient = Eigen::Vector3f(r, g, b);
            }
        }
    }
    flush();
}

// readOBJ ignores mtllib, so the referenced libraries are collected separately.
std::unordered_map<std::string, Eigen::Vector3f> ReadMaterialColors(const std::string& localObjPath)
{
    std::unordered_map<std::string, Eigen::Vector3f> colors;
    std::ifstream in(localObjPath);
    if (!in)
    {
        return colors;
    }
    const std::string dir = DirectoryOf(localObjPath);
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream ss(line);
        std::string keyword;
        if (!(ss >> keyword) || Lower(keyword) != "mtllib")
        {
            continue;
        }
        std::string name;
        while (ss >> name)
        {
            ParseMtl(dir + name, colors);
            if (!dir.empty())
            {
                // some exporters already write a path relative to the working directory
                ParseMtl(name, colors);
            }
        }
    }
    return colors;
}

/** @struct PlyProperty
 * @brief One property of a ply element, as far as colour loading cares.
 */
struct PlyProperty
{
    std::string name;
    double divisor = 1.0;   ///< Value range divisor turning the stored scalar into [0, 1].
};

/** @struct PlyInfo
 * @brief Summary of a ply header, used to stay out of libigl's rough edges.
 */
struct PlyInfo
{
    bool parsed = false;
    bool hasFaceIndices = false;
    std::vector<PlyProperty> vertexProps;
    std::vector<PlyProperty> faceProps;
};

// 8-bit and 32-bit ply colour properties store 0-255 by convention, 16-bit ones
// store 0-65535, and floating point ones are already normalized.
double TypeDivisor(std::string_view type)
{
    const std::string t = Lower(type);
    if (t == "float" || t == "float32" || t == "double" || t == "float64")
    {
        return 1.0;
    }
    if (t == "short" || t == "int16" || t == "ushort" || t == "uint16")
    {
        return 65535.0;
    }
    return 255.0;
}

// Property name groups that stand for a colour triplet, most common first.
constexpr std::array<std::array<std::string_view, 3>, 3> kColorGroups{{
    {{"red", "green", "blue"}},
    {{"diffuse_red", "diffuse_green", "diffuse_blue"}},
    {{"r", "g", "b"}},
}};

/**
 * @brief Scan a ply header without touching libigl.
 *
 * Two reasons to do it by hand: the property types are needed to rescale colour
 * values, and libigl's readPLY dereferences its face handle whenever the header
 * declares a non-standard face property, which a face-less or index-less ply
 * would turn into a null dereference instead of a clean failure.
 * @param localPath .ply path in local encoding.
 * @return Header summary; @c parsed stays false for non-ascii ply headers.
 */
PlyInfo ScanPlyHeader(const std::string& localPath)
{
    PlyInfo info;
    std::ifstream in(localPath, std::ios::binary);
    if (!in)
    {
        return info;
    }
    std::string line;
    std::getline(in, line);
    if (Lower(Trim(line)) != "ply")
    {
        return info;
    }
    std::string element;
    bool headerEnded = false;
    while (std::getline(in, line))
    {
        std::istringstream ss(line);
        std::vector<std::string> tokens;
        std::copy(std::istream_iterator<std::string>(ss), std::istream_iterator<std::string>(), std::back_inserter(tokens));
        if (tokens.empty())
        {
            continue;
        }
        const std::string keyword = Lower(tokens[0]);
        if (keyword == "end_header")
        {
            headerEnded = true;
            break;
        }
        if (keyword == "element" && tokens.size() > 1)
        {
            element = Lower(tokens[1]);
            continue;
        }
        if (keyword != "property")
        {
            continue;
        }
        std::string type;
        std::string name;
        if (Lower(tokens[1]) == "list")
        {
            if (tokens.size() < 5)
            {
                continue;
            }
            type = tokens[3];
            name = tokens[4];
        }
        else if (tokens.size() >= 3)
        {
            type = tokens[1];
            name = tokens[2];
        }
        else
        {
            continue;
        }
        const std::string lowerName = Lower(name);
        if (element == "vertex")
        {
            info.vertexProps.push_back({lowerName, TypeDivisor(type)});
        }
        else if (element == "face")
        {
            if (lowerName == "vertex_indices" || lowerName == "vertex_index")
            {
                info.hasFaceIndices = true;
            }
            info.faceProps.push_back({lowerName, TypeDivisor(type)});
        }
    }
    info.parsed = headerEnded;
    return info;
}

int IndexOfName(const std::vector<std::string>& names, std::string_view wanted)
{
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (Lower(names[i]) == wanted)
        {
            return static_cast<int>(i);
        }
    }
    return ColoredMesh::kNoChannel;
}

// First colour triplet declared by an element, with the divisor of each channel.
bool FindColorGroup(const std::vector<PlyProperty>& props, std::array<std::string, 3>& names, std::array<double, 3>& divisors)
{
    for (const auto& group : kColorGroups)
    {
        std::array<int, 3> found{};
        for (int i = 0; i < 3; ++i)
        {
            found[i] = static_cast<int>(std::distance(
                props.begin(), std::find_if(props.begin(), props.end(),
                                           [&group, i](const PlyProperty& prop) {
                                               return std::string_view(prop.name) == group[i];
                                           })));
            if (found[i] >= static_cast<int>(props.size()))
            {
                break;
            }
        }
        if (found[0] < static_cast<int>(props.size()) && found[1] < static_cast<int>(props.size()) &&
            found[2] < static_cast<int>(props.size()))
        {
            for (int i = 0; i < 3; ++i)
            {
                names[i] = props[found[i]].name;
                divisors[i] = props[found[i]].divisor;
            }
            return true;
        }
    }
    return false;
}

/**
 * @brief Clip a convex polygon against one horizontal plane (Sutherland-Hodgman).
 * @param io Polygon vertices, replaced by the clipped ones.
 * @param limit Plane height.
 * @param keepAbove Keep z >= limit, otherwise keep z < limit.
 */
void ClipSlab(std::vector<Eigen::Vector3d>& io, double limit, bool keepAbove)
{
    if (io.empty())
    {
        return;
    }
    const std::vector<Eigen::Vector3d> src = io;
    io.clear();
    const std::size_t n = src.size();
    for (std::size_t i = 0; i < n; ++i)
    {
        const Eigen::Vector3d& a = src[i];
        const Eigen::Vector3d& b = src[(i + 1) % n];
        const bool aIn = keepAbove ? (a.z() >= limit) : (a.z() < limit);
        const bool bIn = keepAbove ? (b.z() >= limit) : (b.z() < limit);
        if (aIn)
        {
            io.push_back(a);
        }
        if (aIn != bIn)
        {
            const double dz = b.z() - a.z();
            if (std::abs(dz) > 1e-12)
            {
                io.push_back(a + (b - a) * ((limit - a.z()) / dz));
            }
        }
    }
}

double SignedAreaXY(const std::vector<Eigen::Vector3d>& pts)
{
    double area = 0.0;
    const std::size_t n = pts.size();
    for (std::size_t i = 0; i < n; ++i)
    {
        const Eigen::Vector3d& a = pts[i];
        const Eigen::Vector3d& b = pts[(i + 1) % n];
        area += a.x() * b.y() - b.x() * a.y();
    }
    return area * 0.5;
}

#ifdef USE_GLTF
// glTF keeps its node transforms as column-major 4x4 matrices of plain floats.
Eigen::Matrix4f GltfMatrix(const std::array<cgltf_float, 16>& source)
{
    return Eigen::Map<const Eigen::Matrix<float, 4, 4, Eigen::ColMajor>>(source.data());
}

/**
 * @brief The y-up to z-up conversion a glTF source needs in order to share space with the model.
 *
 * glTF defines +Y as up while the slicer cuts along +Z, so an authored .glb would otherwise be a
 * quarter turn away from the slices it is meant to ink. (x, y, z) -> (x, -z, y) is a rotation, so
 * handedness and the winding of every triangle survive the conversion.
 */
Eigen::Matrix4f GltfUpToZ()
{
    Eigen::Matrix4f up;
    up << 1.0F, 0.0F, 0.0F, 0.0F,
          0.0F, 0.0F, -1.0F, 0.0F,
          0.0F, 1.0F, 0.0F, 0.0F,
          0.0F, 0.0F, 0.0F, 1.0F;
    return up;
}

/// One vertex attribute of a primitive, null when the primitive does not declare it.
const cgltf_accessor* FindAttribute(const cgltf_primitive& prim, cgltf_attribute_type type, int index)
{
    for (cgltf_size i = 0; i < prim.attributes_count; ++i)
    {
        const cgltf_attribute& attr = prim.attributes[i];
        if (attr.type == type && attr.index == index)
        {
            return attr.data;
        }
    }
    return nullptr;
}

/**
 * @brief Read an accessor into floats, normalization applied.
 * @param accessor Attribute accessor, may be null.
 * @return The element data, empty when the accessor is absent, malformed or GPU-only compressed.
 */
std::vector<float> UnpackFloats(const cgltf_accessor* accessor)
{
    if (accessor == nullptr || accessor->count == 0)
    {
        return {};
    }
    std::vector<float> out(accessor->count * cgltf_num_components(accessor->type));
    if (cgltf_accessor_unpack_floats(accessor, out.data(), out.size()) != out.size())
    {
        return {};
    }
    return out;
}
#endif
}  // namespace

bool ColoredMesh::Load(std::string_view fileName)
{
    const std::string path{fileName};
    if (!Supports(path))
    {
        return false;
    }
    *this = ColoredMesh{};
    const ModelFormat format = ModelTypeFromExtName(path);
    bool ok = false;
    if (format == ModelFormat::OBJ)
    {
        ok = LoadObj(path);
    }
    else if (format == ModelFormat::GLTF || format == ModelFormat::GLB)
    {
        ok = LoadGltf(path);
    }
    else
    {
        ok = LoadPly(path);
    }
    if (!ok)
    {
        *this = ColoredMesh{};
        return false;
    }
    fileName_ = path;
    return true;
}

bool ColoredMesh::Supports(std::string_view fileName)
{
    switch (ModelTypeFromExtName(std::string{fileName}))
    {
    case ModelFormat::OBJ:
    case ModelFormat::UnknownPLY:
    case ModelFormat::ASCIIPLY:
    case ModelFormat::BinaryPLY:
#ifdef USE_GLTF
    case ModelFormat::GLTF:
    case ModelFormat::GLB:
#endif
        return true;
    default:
        return false;
    }
}

std::string_view ColoredMesh::SupportedFormats() noexcept
{
#ifdef USE_GLTF
    return "a .obj with its .mtl library, a coloured .ply or a coloured .glb/.gltf";
#else
    return "a .obj with its .mtl library or a coloured .ply";
#endif
}

bool ColoredMesh::LoadObj(const std::string& path)
{
    const std::string local = utf8_to_local(path);
    std::vector<std::vector<double>> vV, vTC, vN;
    std::vector<std::vector<int>> vF, vFTC, vFN;
    std::vector<std::tuple<std::string, int, int>> FM;
    if (!igl::readOBJ(local, vV, vTC, vN, vF, vFTC, vFN, FM))
    {
        return false;
    }
    // obj may store a fourth coordinate, which has no meaning for a slab projection
    for (auto& row : vV)
    {
        row.resize(std::min<std::size_t>(row.size(), 3));
    }
    Eigen::MatrixXd V;
    if (!igl::list_to_matrix(vV, V) || V.rows() == 0)
    {
        return false;
    }
    // obj faces may have any degree: triangulate while keeping the source face id
    Eigen::VectorXi I, C, J;
    igl::polygon_corners(vF, I, C);
    Eigen::MatrixXi F;
    igl::polygons_to_triangles(I, C, F, J);
    if (F.rows() == 0)
    {
        return false;
    }

    vertices_ = V.cast<float>();
    faces_ = F;
    faceChannel_.assign(static_cast<std::size_t>(F.rows()), kNoChannel);

    if (FM.empty())
    {
        // no usemtl anywhere in the file: geometry without colours is still a valid load
        return true;
    }

    const auto materialColors = ReadMaterialColors(local);
    std::unordered_map<std::string, int> channelByName;
    std::vector<int> channelByPolygon(vF.size(), kNoChannel);
    for (const auto& [material, first, last] : FM)
    {
        const std::string name = NameToken(material);
        if (name.empty())
        {
            continue;
        }
        auto it = channelByName.find(Lower(name));
        if (it == channelByName.end())
        {
            const auto colorIt = materialColors.find(Lower(name));
            const Eigen::Vector3f rgb = colorIt != materialColors.end() ? colorIt->second : Eigen::Vector3f::Zero();
            it = channelByName.emplace(Lower(name), AddChannel(name, rgb)).first;
        }
        // FM stores inclusive face ranges into the original polygon list
        for (int p = first; p <= last && p < static_cast<int>(channelByPolygon.size()); ++p)
        {
            if (p >= 0)
            {
                channelByPolygon[static_cast<std::size_t>(p)] = it->second;
            }
        }
    }
    for (Eigen::Index t = 0; t < F.rows(); ++t)
    {
        const int polygon = static_cast<int>(J(t));
        if (polygon >= 0 && polygon < static_cast<int>(channelByPolygon.size()))
        {
            faceChannel_[static_cast<std::size_t>(t)] = channelByPolygon[static_cast<std::size_t>(polygon)];
        }
    }
    return true;
}

bool ColoredMesh::LoadPly(const std::string& path)
{
    const std::string local = utf8_to_local(path);
    const PlyInfo info = ScanPlyHeader(local);
    if (!info.parsed || !info.hasFaceIndices)
    {
        return false;
    }

    Eigen::MatrixXf V;
    Eigen::MatrixXi F, E;
    Eigen::MatrixXf N, UV;
    Eigen::MatrixXd VD, FD, ED;
    std::vector<std::string> Vheader, Fheader, Eheader, comments;
    if (!igl::readPLY(local, V, F, E, N, UV, VD, Vheader, FD, Fheader, ED, Eheader, comments) || F.rows() == 0)
    {
        return false;
    }
    vertices_ = V;
    faces_ = F;
    faceChannel_.assign(static_cast<std::size_t>(F.rows()), kNoChannel);

    // A per-face colour is what the author painted with, so it wins over vertex colours.
    std::array<std::string, 3> faceNames{};
    std::array<double, 3> faceDivisors{1.0, 1.0, 1.0};
    std::array<std::string, 3> vertexNames{};
    std::array<double, 3> vertexDivisors{1.0, 1.0, 1.0};
    const bool faceColors = FindColorGroup(info.faceProps, faceNames, faceDivisors);
    const bool vertexColors = FindColorGroup(info.vertexProps, vertexNames, vertexDivisors);
    if (!faceColors && !vertexColors)
    {
        return true;
    }

    std::array<int, 3> srcColumns{};
    std::array<double, 3> divisors{1.0, 1.0, 1.0};
    const Eigen::MatrixXd* table = nullptr;
    if (faceColors)
    {
        table = &FD;
        divisors = faceDivisors;
        // Fheader mirrors the header order of non-standard face properties, so the
        // colour columns have to be resolved against it rather than assumed.
        for (int i = 0; i < 3; ++i)
        {
            srcColumns[i] = IndexOfName(Fheader, faceNames[i]);
            if (srcColumns[i] < 0)
            {
                return true;
            }
        }
    }
    else
    {
        table = &VD;
        divisors = vertexDivisors;
        for (int i = 0; i < 3; ++i)
        {
            srcColumns[i] = IndexOfName(Vheader, vertexNames[i]);
            if (srcColumns[i] < 0)
            {
                return true;
            }
        }
    }

    std::unordered_map<int, int> channelByRgb;
    const auto channelFor = [this, &channelByRgb](double r, double g, double b) {
        const Eigen::Vector3f rgb =
            ClampColor(Eigen::Vector3f(static_cast<float>(r), static_cast<float>(g), static_cast<float>(b)));
        const int key = (ColorByte(rgb.x()) << 16) | (ColorByte(rgb.y()) << 8) | ColorByte(rgb.z());
        auto it = channelByRgb.find(key);
        if (it != channelByRgb.end())
        {
            return it->second;
        }
        const int index = AddChannel(HexName(rgb), rgb);
        channelByRgb.emplace(key, index);
        return index;
    };

    if (faceColors)
    {
        for (Eigen::Index f = 0; f < faces_.rows() && f < table->rows(); ++f)
        {
            faceChannel_[static_cast<std::size_t>(f)] =
                channelFor((*table)(f, srcColumns[0]) / divisors[0], (*table)(f, srcColumns[1]) / divisors[1],
                           (*table)(f, srcColumns[2]) / divisors[2]);
        }
    }
    else
    {
        for (Eigen::Index f = 0; f < faces_.rows(); ++f)
        {
            double rgb[3] = {0.0, 0.0, 0.0};
            bool valid = true;
            for (Eigen::Index c = 0; c < faces_.cols() && c < 3; ++c)
            {
                const Eigen::Index v = faces_(f, c);
                if (v < 0 || v >= table->rows())
                {
                    valid = false;
                    break;
                }
                for (int i = 0; i < 3; ++i)
                {
                    rgb[i] += (*table)(v, srcColumns[i]) / divisors[i];
                }
            }
            if (!valid)
            {
                continue;
            }
            faceChannel_[static_cast<std::size_t>(f)] = channelFor(rgb[0] / 3.0, rgb[1] / 3.0, rgb[2] / 3.0);
        }
    }
    return true;
}

#ifdef USE_GLTF
bool ColoredMesh::LoadGltf(const std::string& path)
{
    const std::string local = utf8_to_local(path);
    cgltf_options options{};
    cgltf_data* parsed = nullptr;
    if (cgltf_parse_file(&options, local.c_str(), &parsed) != cgltf_result_success || parsed == nullptr)
    {
        return false;
    }
    const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(parsed, &cgltf_free);
    // A .glb carries its buffer inside the container, a .gltf points at a .bin or a base64 data uri:
    // loading buffers resolves all three, which is why both extensions take the same route.
    if (cgltf_load_buffers(&options, data.get(), local.c_str()) != cgltf_result_success)
    {
        return false;
    }
    if (data->meshes_count == 0)
    {
        return false;
    }

    std::vector<float> xyz;
    std::vector<int> tri;
    faceChannel_.clear();

    std::unordered_map<const cgltf_material*, int> channelByMaterial;
    std::unordered_map<std::string, int> channelByName;
    std::unordered_map<int, int> channelByRgb;

    // Colour-keyed channels are what an authored vertex-colour glTF degenerates to, exactly like the
    // palette of a .ply.
    const auto channelForRgb = [&channelByRgb, this](const Eigen::Vector3f& rgb) {
        const Eigen::Vector3f color = ClampColor(rgb);
        const int key = (ColorByte(color.x()) << 16) | (ColorByte(color.y()) << 8) | ColorByte(color.z());
        auto it = channelByRgb.find(key);
        if (it != channelByRgb.end())
        {
            return it->second;
        }
        const int index = AddChannel(HexName(color), color);
        channelByRgb.emplace(key, index);
        return index;
    };

    // A material is the ink the author picked, so it becomes one channel by name the way an .mtl
    // block does; a nameless material is labelled by its own colour instead.
    const auto channelForMaterial = [&channelByMaterial, &channelByName, &channelForRgb, this](
                                        const cgltf_material* material) {
        const auto known = channelByMaterial.find(material);
        if (known != channelByMaterial.end())
        {
            return known->second;
        }
        const cgltf_float* factor = material->pbr_metallic_roughness.base_color_factor;
        const Eigen::Vector3f rgb(factor[0], factor[1], factor[2]);
        const std::string name = material->name != nullptr ? NameToken(material->name) : std::string();
        int index = kNoChannel;
        if (name.empty())
        {
            index = channelForRgb(rgb);
        }
        else
        {
            const auto named = channelByName.find(Lower(name));
            if (named != channelByName.end())
            {
                index = named->second;
            }
            else
            {
                index = AddChannel(name, ClampColor(rgb));
                channelByName.emplace(Lower(name), index);
            }
        }
        channelByMaterial.emplace(material, index);
        return index;
    };

    const Eigen::Matrix4f upToZ = GltfUpToZ();
    const auto appendPrimitive = [&channelForMaterial, &channelForRgb, &upToZ, &xyz, &tri, this](
                                     const cgltf_primitive& prim, const Eigen::Matrix4f& nodeMatrix) {
        if (prim.type != cgltf_primitive_type_triangles)
        {
            return;  // points and lines have no surface to ink
        }
        const std::vector<float> pos = UnpackFloats(FindAttribute(prim, cgltf_attribute_type_position, 0));
        if (pos.empty())
        {
            return;
        }
        const cgltf_accessor* colorAccessor = FindAttribute(prim, cgltf_attribute_type_color, 0);
        const std::vector<float> color = UnpackFloats(colorAccessor);
        const std::size_t colorStride = colorAccessor != nullptr ? cgltf_num_components(colorAccessor->type) : 0;
        const bool useVertexColors = !color.empty() && colorStride >= 3;
        const std::size_t vertexCount = pos.size() / 3;
        const cgltf_accessor* indexAccessor = prim.indices;
        const std::size_t indexCount = indexAccessor != nullptr ? indexAccessor->count : vertexCount;
        // The up-axis fix belongs to the format, not to one call site: a mesh that no node refers to
        // still describes a y-up model.
        const Eigen::Matrix4f world = upToZ * nodeMatrix;
        const Eigen::Index first = static_cast<Eigen::Index>(xyz.size() / 3);
        for (std::size_t v = 0; v < vertexCount; ++v)
        {
            const Eigen::Vector4f p = world * Eigen::Vector4f(pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2], 1.0F);
            xyz.push_back(p.x());
            xyz.push_back(p.y());
            xyz.push_back(p.z());
        }
        const int materialChannel = prim.material != nullptr ? channelForMaterial(prim.material) : kNoChannel;
        for (std::size_t i = 0; i + 2 < indexCount; i += 3)
        {
            std::size_t src[3] = {0, 0, 0};
            bool valid = true;
            for (std::size_t k = 0; k < 3; ++k)
            {
                src[k] = indexAccessor != nullptr
                             ? static_cast<std::size_t>(cgltf_accessor_read_index(indexAccessor, i + k))
                             : i + k;
                if (src[k] >= vertexCount)
                {
                    valid = false;
                    break;
                }
            }
            if (!valid)
            {
                continue;  // an out-of-range index would read past the vertex table
            }
            for (const std::size_t v : src)
            {
                tri.push_back(static_cast<int>(first + static_cast<Eigen::Index>(v)));
            }
            int channel = materialChannel;
            if (channel == kNoChannel && useVertexColors)
            {
                // The author painted per vertex here: the triangle takes the average of its corners,
                // the same fallback a colour-keyed .ply uses.
                float rgb[3] = {0.0F, 0.0F, 0.0F};
                for (const std::size_t v : src)
                {
                    for (std::size_t c = 0; c < 3; ++c)
                    {
                        rgb[c] += color[v * colorStride + c] / 3.0F;
                    }
                }
                channel = channelForRgb(Eigen::Vector3f(rgb[0], rgb[1], rgb[2]));
            }
            faceChannel_.push_back(channel);
        }
    };

    std::unordered_set<const cgltf_mesh*> placed;
    std::vector<const cgltf_node*> pending;
    if (data->scene != nullptr)
    {
        for (cgltf_size n = 0; n < data->scene->nodes_count; ++n)
        {
            pending.push_back(data->scene->nodes[n]);
        }
    }
    else
    {
        for (cgltf_size n = 0; n < data->nodes_count; ++n)
        {
            if (data->nodes[n].parent == nullptr)
            {
                pending.push_back(&data->nodes[n]);
            }
        }
    }
    // breadth-first over the scene graph: cgltf_node_transform_world already walks the ancestors, so
    // the loop only has to queue children and pick up the meshes hanging off each node
    for (std::size_t n = 0; n < pending.size(); ++n)
    {
        const cgltf_node* node = pending[n];
        for (cgltf_size c = 0; c < node->children_count; ++c)
        {
            pending.push_back(node->children[c]);
        }
        if (node->mesh == nullptr)
        {
            continue;
        }
        std::array<cgltf_float, 16> matrix{};
        cgltf_node_transform_world(node, matrix.data());
        placed.insert(node->mesh);
        for (cgltf_size p = 0; p < node->mesh->primitives_count; ++p)
        {
            appendPrimitive(node->mesh->primitives[p], GltfMatrix(matrix));
        }
    }
    if (placed.empty())
    {
        // geometry-only file: meshes without any node are still the model the colours belong to
        for (cgltf_size m = 0; m < data->meshes_count; ++m)
        {
            for (cgltf_size p = 0; p < data->meshes[m].primitives_count; ++p)
            {
                appendPrimitive(data->meshes[m].primitives[p], Eigen::Matrix4f::Identity());
            }
        }
    }

    if (xyz.empty() || tri.empty())
    {
        return false;
    }
    vertices_ = Eigen::Map<const Eigen::Matrix<float, Eigen::Dynamic, 3, Eigen::RowMajor>>(
        xyz.data(), static_cast<Eigen::Index>(xyz.size() / 3), 3);
    faces_ = Eigen::Map<const Eigen::Matrix<int, Eigen::Dynamic, 3, Eigen::RowMajor>>(
        tri.data(), static_cast<Eigen::Index>(tri.size() / 3), 3);
    return true;
}
#else
// No cgltf in this build: Supports() never routes a .glb/.gltf here, the stub only keeps the class
// complete for builds configured without the optional colour-source reader.
bool ColoredMesh::LoadGltf(const std::string&)
{
    return false;
}
#endif

int ColoredMesh::AddChannel(const std::string& name, const Eigen::Vector3f& rgb)
{
    channels_.push_back({name, ClampColor(rgb)});
    return static_cast<int>(channels_.size()) - 1;
}

int ColoredMesh::FindChannel(std::string_view name) const
{
    const std::string wanted = Lower(Trim(name));
    if (wanted.empty())
    {
        return kNoChannel;
    }
    for (std::size_t i = 0; i < channels_.size(); ++i)
    {
        if (Lower(channels_[i].name) == wanted)
        {
            return static_cast<int>(i);
        }
    }
    return kNoChannel;
}

int ColoredMesh::FindChannel(const Eigen::Vector3f& rgb, float tolerance) const
{
    const float limit = std::max(0.0F, tolerance);
    int best = kNoChannel;
    float bestDistance = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < channels_.size(); ++i)
    {
        const Eigen::Vector3f delta = channels_[i].rgb - rgb;
        const float distance = std::sqrt(delta.squaredNorm());
        if (distance <= limit && distance < bestDistance)
        {
            bestDistance = distance;
            best = static_cast<int>(i);
        }
    }
    return best;
}

int ColoredMesh::ResolveChannel(std::string_view spec, float tolerance) const
{
    const int byName = FindChannel(spec);
    if (byName != kNoChannel)
    {
        return byName;
    }
    Eigen::Vector3f rgb;
    if (!ParseColor(spec, rgb))
    {
        return kNoChannel;
    }
    return FindChannel(rgb, tolerance);
}

const std::vector<int>& ColoredMesh::ChannelFaces(int channel) const
{
    static const std::vector<int> kEmpty;
    if (channel < 0 || channel >= static_cast<int>(channels_.size()))
    {
        return kEmpty;
    }
    if (channelFaces_.size() != channels_.size())
    {
        channelFaces_.assign(channels_.size(), {});
        for (std::size_t f = 0; f < faceChannel_.size(); ++f)
        {
            const int index = faceChannel_[f];
            if (index >= 0 && index < static_cast<int>(channelFaces_.size()))
            {
                channelFaces_[static_cast<std::size_t>(index)].push_back(static_cast<int>(f));
            }
        }
    }
    return channelFaces_[static_cast<std::size_t>(channel)];
}

Eigen::Vector3f ColoredMesh::ChannelColor(int channel) const
{
    if (channel < 0 || channel >= static_cast<int>(channels_.size()))
    {
        return Eigen::Vector3f::Zero();
    }
    return channels_[static_cast<std::size_t>(channel)].rgb;
}

PolygonsD ColoredMesh::ChannelSlabFootprint(int channel, double zMin, double zMax) const
{
    PolygonsD out;
    if (channel < 0 || channel >= static_cast<int>(channels_.size()) || faces_.rows() == 0 || vertices_.cols() < 3 ||
        zMax <= zMin)
    {
        return out;
    }
    std::vector<Eigen::Vector3d> slab;
    slab.reserve(8);
    for (const int face : ChannelFaces(channel))
    {
        Eigen::Vector3d corner[3];
        double lo = std::numeric_limits<double>::max();
        double hi = std::numeric_limits<double>::lowest();
        bool valid = true;
        for (Eigen::Index c = 0; c < 3; ++c)
        {
            const Eigen::Index v = faces_(face, c);
            if (v < 0 || v >= vertices_.rows())
            {
                valid = false;
                break;
            }
            corner[c] = Eigen::Vector3d(vertices_(v, 0), vertices_(v, 1), vertices_(v, 2));
            lo = std::min(lo, corner[c].z());
            hi = std::max(hi, corner[c].z());
        }
        if (!valid || hi < zMin || lo >= zMax)
        {
            continue;
        }
        slab.assign(std::begin(corner), std::end(corner));
        ClipSlab(slab, zMin, true);
        ClipSlab(slab, zMax, false);
        if (slab.size() < 3 || std::abs(SignedAreaXY(slab)) <= kMinSlabArea)
        {
            continue;
        }
        PolygonD path;
        path.reserve(slab.size());
        for (const Eigen::Vector3d& p : slab)
        {
            path.push_back(Point2D{p.x(), p.y()});
        }
        out.push_back(std::move(path));
    }
    return out;
}

bool ColoredMesh::ChannelCrossesSlab(int channel, double zMin, double zMax) const
{
    if (channel < 0 || channel >= static_cast<int>(channels_.size()) || faces_.rows() == 0 ||
        vertices_.cols() < 3 || zMax <= zMin)
    {
        return false;
    }
    for (const int face : ChannelFaces(channel))
    {
        double lo = std::numeric_limits<double>::max();
        double hi = std::numeric_limits<double>::lowest();
        for (Eigen::Index c = 0; c < 3; ++c)
        {
            const Eigen::Index v = faces_(face, c);
            if (v < 0 || v >= vertices_.rows())
            {
                continue;
            }
            const double z = vertices_(v, 2);
            lo = std::min(lo, z);
            hi = std::max(hi, z);
        }
        if (hi >= zMin && lo < zMax)
        {
            return true;
        }
    }
    return false;
}

void ColoredMesh::Translate(const Eigen::Vector3f& translation)
{
    if (vertices_.rows() == 0)
    {
        return;
    }
    vertices_.rowwise() += translation.transpose();
}

void ColoredMesh::Rotate(const Eigen::Quaternionf& rotation)
{
    if (vertices_.rows() == 0)
    {
        return;
    }
    // row storage: p' = R*p is the same as multiplying the row vector by R^T
    vertices_ = vertices_ * rotation.toRotationMatrix().transpose();
}

void ColoredMesh::Scale(float scale)
{
    vertices_ *= scale;
}

void ColoredMesh::Transform(const Eigen::Matrix4f& transform)
{
    if (vertices_.rows() == 0)
    {
        return;
    }
    vertices_ = (vertices_.rowwise().homogeneous() * transform.transpose()).rowwise().hnormalized();
}

void ColoredMesh::BoundingBox(Eigen::Vector3f& min, Eigen::Vector3f& max) const
{
    if (vertices_.rows() == 0 || vertices_.cols() < 3)
    {
        min = Eigen::Vector3f::Zero();
        max = Eigen::Vector3f::Zero();
        return;
    }
    const Eigen::MatrixXf xyz = vertices_.leftCols(3);
    min = xyz.colwise().minCoeff();
    max = xyz.colwise().maxCoeff();
}

bool ColoredMesh::ParseColor(std::string_view spec, Eigen::Vector3f& rgb)
{
    const std::string text = Trim(spec);
    if (text.empty())
    {
        return false;
    }
    const std::string body = (text.front() == '#') ? text.substr(1) : text;
    if (body.find_first_of(".,") == std::string::npos && (body.size() == 3 || body.size() == 6))
    {
        int nibbles[6] = {0, 0, 0, 0, 0, 0};
        for (std::size_t i = 0; i < body.size(); ++i)
        {
            const int value = HexValue(body[i]);
            if (value < 0)
            {
                return false;
            }
            nibbles[body.size() == 3 ? i * 2 : i] = value;
        }
        if (body.size() == 3)
        {
            // "#f80" shorthand: every nibble stands for one byte of itself
            for (std::size_t i = 0; i < 3; ++i)
            {
                nibbles[i * 2 + 1] = nibbles[i * 2];
            }
        }
        rgb = ClampColor(Eigen::Vector3f(static_cast<float>(nibbles[0] * 16 + nibbles[1]) / 255.0F,
                                         static_cast<float>(nibbles[2] * 16 + nibbles[3]) / 255.0F,
                                         static_cast<float>(nibbles[4] * 16 + nibbles[5]) / 255.0F));
        return true;
    }

    std::string normalized = body;
    std::replace(normalized.begin(), normalized.end(), ',', ' ');
    std::replace(normalized.begin(), normalized.end(), ';', ' ');
    std::istringstream ss(normalized);
    std::vector<float> parts;
    float value = 0.0F;
    while (ss >> value)
    {
        parts.push_back(value);
    }
    // a stray token leaves the stream non-exhausted rather than failing, so both are checked
    if (parts.empty() || parts.size() > 3 || !ss.eof())
    {
        return false;
    }
    const float divisor = *std::max_element(parts.begin(), parts.end()) > 1.0F ? 255.0F : 1.0F;
    const float first = parts[0] / divisor;
    const float second = parts.size() > 1 ? parts[1] / divisor : first;
    const float third = parts.size() > 2 ? parts[2] / divisor : second;
    rgb = ClampColor(Eigen::Vector3f(first, second, third));
    return true;
}
}  // namespace HsBa::Slicer
