/** @file coating_export.hpp
 * @brief Coating post-processing export package types, robot-program writer and mask renderer.
 *
 * The COATING kernel partitions and plans; this layer emits the deliverables: a brand-specific
 * spray program plus, for inkjet colouring, one raster mask per coating level. Same layering as
 * waam_export (path data in, text file out, optional Lua override).
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_LIB_COATING_EXPORT_HPP
#define HSBA_SLICER_LIB_COATING_EXPORT_HPP

#include <string>
#include <vector>

#include <Eigen/Core>

#include "../export.h"
#include "2D/FloatPolygons.hpp"

namespace HsBa::Slicer
{
/**
 * @brief A spray program handed to the robot exporter.
 *
 * @p paths are ordered nozzle-centre polylines in the part frame (mm). Each polyline is sprayed in
 * one continuous motion: the writer emits a joint move to its first point and linear moves along
 * the rest, so the order of the paths is the order the gun opens in.
 */
struct CoatingProgram
{
    std::vector<std::vector<Eigen::Vector3f>> paths;  ///< gun passes, in execution order
    std::string brand = "ABB";                        ///< controller language: ABB / KUKA / FANUC
    float travel_velocity = 100.0F;                   ///< speed of the non-spraying repositioning
    float spray_velocity = 30.0F;                     ///< speed of the spraying moves
};

/**
 * @brief Write a spray program as brand-specific robot code.
 * @param program The planned spray paths and gun speeds.
 * @param output_path Destination program file.
 * @param lua_script Optional Lua export script file path (empty = built-in generator). Follows the
 *        SLA/SLS convention: the script defines `export_coating()` and returns the program text.
 * @param error_out Optional out-parameter receiving the failure detail message.
 * @return true if the program was written, false otherwise.
 */
HSBA_SLICER_LIB_API bool SaveCoatingProgram(const CoatingProgram& program, const std::string& output_path,
                                            const std::string& lua_script = {}, std::string* error_out = nullptr);

/**
 * @brief Render one mask image per coating level into a directory.
 *
 * Masks are the inkjet deliverable: a level's zone contours rasterised white-on-black so a head
 * driver can consume them directly. Files are named `layer_%04d.png` under @p mask_dir, which is
 * created when missing.
 * @param masks Zone contours per level (each level may hold several disjoint zones).
 * @param zs Level heights (mm), parallel to @p masks; only used to name the height of a level whose
 *        mask could not be rendered, so a partial export is traceable back to the plan.
 * @param mask_dir Directory the PNGs are written to.
 * @param pixel_size Face size of one mask pixel (mm); 0 falls back to 0.2 mm.
 * @param written Optional out-parameter receiving the number of masks successfully written.
 * @param error_out Optional out-parameter receiving the failure detail message.
 * @return true when every level produced a mask, false on the first failure.
 */
HSBA_SLICER_LIB_API bool WriteCoatingMasks(const std::vector<PolygonsD>& masks, const std::vector<float>& zs,
                                           const std::string& mask_dir, double pixel_size, int* written = nullptr,
                                           std::string* error_out = nullptr);

/**
 * @brief One ink channel of a coloured coating run.
 *
 * A channel is a single colour of the authored model together with the areas that have to be
 * inked with it on every coating level.
 */
struct CoatingMaskChannel
{
    std::string name;                 ///< palette name from the colour source: material name or "#rrggbb"
    float r = 0.0F;                   ///< channel colour, components normalized to [0, 1]
    float g = 0.0F;
    float b = 0.0F;
    std::vector<PolygonsD> levels;    ///< areas to ink with this channel, one entry per coating level
};

/**
 * @brief Write one mask stack per colour channel plus a `channels.json` manifest.
 *
 * Every channel gets a sub-directory of @p mask_dir named `ch<N>[-<name>]` holding the same
 * `layer_%04d.png` layout as the plain mask export, so a multi-head driver picks one directory per
 * ink while a single-head driver keeps reading the parent directory untouched. The manifest records
 * the directory, colour and image count of each channel so the mapping survives a rename.
 * @param channels Channels to export; their order decides the `ch<N>` numbering.
 * @param zs Level heights (mm), parallel to every channel's levels; only used in error text.
 * @param mask_dir Parent mask directory, the one the plain export reports.
 * @param pixel_size Face size of one mask pixel (mm); 0 falls back to 0.2 mm.
 * @param written Optional out-parameter receiving the total number of PNGs written.
 * @param error_out Optional out-parameter receiving the failure detail message.
 * @return true when every channel stack and the manifest were written; an empty @p channels is a no-op.
 */
HSBA_SLICER_LIB_API bool WriteCoatingChannelMasks(const std::vector<CoatingMaskChannel>& channels,
                                                  const std::vector<float>& zs, const std::string& mask_dir,
                                                  double pixel_size, int* written = nullptr,
                                                  std::string* error_out = nullptr);

}  // namespace HsBa::Slicer

#endif  // !HSBA_SLICER_LIB_COATING_EXPORT_HPP
