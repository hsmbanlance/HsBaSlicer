/** @file machine_pipeline.hpp
 * @brief Pipeline orchestration kernel for subtractive post-processing (grind/mill of a printed part).
 *
 * Single source of truth for the MACHINE stage sequence: load the target CAD, align and remesh the
 * measured point cloud, derive the stock that must be removed, generate 2.5D tool paths layer by
 * layer and write them out. Progress percentages, cooperative cancellation and layer-geometry
 * capture follow the same contract as the additive kernels, so the C ABI and the C++20 module both
 * call this one implementation.
 *
 * CAM semantics (spindle start, tool change, coolant) are not modelled here: G-code carries only
 * motion words, and the host injects the rest through the post-processing Lua script.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_MACHINE_PIPELINE_KERNEL_HPP
#define HSBA_SLICER_MACHINE_PIPELINE_KERNEL_HPP

#include <string>

#include "LibHsBaSlicer/Pipeline/kernel_types.hpp"
#include "LibHsBaSlicer/export.h"
#include "pipelinetypes/pipeline_types.h"

namespace HsBa::Slicer::Kernel
{

/**
 * @brief Result of a synchronous subtractive post-processing run.
 *
 * Never throws for expected pipeline failures; they surface through @p success/@p cancelled/@p
 * error. @p scan_point_count and @p removed_volume describe the plan that was computed, so a host
 * can report how much material the program is expected to take off.
 */
struct MachineOutput
{
    bool success = false;
    int total_layers = 0;
    std::string export_path;      ///< Written tool path file (empty on failure)
    std::string error;            ///< Human readable failure/cancellation reason (empty on success)
    double elapsed_seconds = 0.0;
    bool cancelled = false;       ///< True when a cancel request stopped the run
    GeometryCapture geometry;     ///< Populated only when config.capture_geometry was set
    int scan_point_count = 0;     ///< Points that took part after outlier filtering (0 without a scan)
    float removed_volume = 0.0F;  ///< Planned removal volume (mm^3)
};

/**
 * @brief Run the full subtractive post-processing pipeline synchronously.
 * @param cfg The C-ABI MACHINE configuration (read-only; its strings must stay valid for the call).
 * @param hooks Progress callback and cooperative cancellation flag (see Kernel::Hooks).
 * @return The native run output.
 */
HSBA_SLICER_LIB_API MachineOutput RunMachine(const HsBaMachinePipelineConfig_t& cfg, const Hooks& hooks);

}  // namespace HsBa::Slicer::Kernel

#endif  // !HSBA_SLICER_MACHINE_PIPELINE_KERNEL_HPP
