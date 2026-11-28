/** @file machine_export.hpp
 * @brief Subtractive post-processing tool-path package types and the G-code/NC writer API.
 *
 * The MACHINE kernel plans the cuts; this layer turns the plan into a machine file. It is the
 * same split the other processes use (see sls_export / waam_export): path data in, text file out,
 * with an optional inline Lua post-processor in between.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_LIB_MACHINE_EXPORT_HPP
#define HSBA_SLICER_LIB_MACHINE_EXPORT_HPP

#include <string>
#include <vector>

#include <Eigen/Core>

#include "../export.h"

namespace HsBa::Slicer
{
/**
 * @brief One depth-of-cut level of a subtractive tool path.
 *
 * @p passes are ordered tool-centre polylines in the part frame (mm). Each polyline is cut in
 * one continuous motion: the writer rapid-positions above the level, plunges at the first point
 * and feeds along the rest, so the order of both the passes and their points is the machine order.
 */
struct MachineLayerPass
{
    float z = 0.0F;                                ///< depth-of-cut height (mm)
    std::vector<std::vector<Eigen::Vector3f>> passes;  ///< tool-centre polylines, in cut order
};

/**
 * @brief A complete subtractive tool path handed to the writer.
 */
struct MachineToolPath
{
    std::vector<MachineLayerPass> layers;  ///< levels in machining order (typically descending Z)
    float rapid_height = 5.0F;             ///< clearance held above the part between levels (mm)
    float travel_feed = 5000.0F;           ///< feed for non-cutting moves (mm/min)
    float cut_feed = 1000.0F;              ///< feed for in-material moves (mm/min)
    float plunge_feed = 300.0F;            ///< feed for the entry move onto a level (mm/min)
    std::string comment;                   ///< optional header comment line
};

/**
 * @brief Write a subtractive tool path to a G-code/NC file.
 *
 * Only motion words are emitted (G21/G90/G17, G0 travels, G1 cuts): spindle, coolant and tool
 * changes are machine-specific and belong to the post-processor. When @p post_process_lua is a
 * non-empty inline script, it runs with globals @p points (each entry carrying @c type, @c p1,
 * @c center, @c velocity, @c extrusion), @c startPoint and @c units, and must return the finished
 * program text (or set the global @c result) - the same contract as the other path writers.
 * @param path The planned tool path.
 * @param output_path Destination file (.nc/.gcode/.tap).
 * @param post_process_lua Inline Lua post-processor text, empty = emit the native program.
 * @param error_out Optional out-parameter receiving the failure detail message.
 * @return true if the file was written, false otherwise.
 */
HSBA_SLICER_LIB_API bool SaveMachinePath(const MachineToolPath& path, const std::string& output_path,
                                         const std::string& post_process_lua = {}, std::string* error_out = nullptr);

}  // namespace HsBa::Slicer

#endif  // !HSBA_SLICER_LIB_MACHINE_EXPORT_HPP
