/** @file coating_pipeline.hpp
 * @brief Pipeline orchestration kernel for non-subtractive post-processing (paint / plating / inkjet).
 *
 * Single source of truth for the COATING stage sequence: load the part, partition it into height-bounded
 * zones, build the coat envelope (an offset solid for plating, the untouched surface otherwise), follow
 * that envelope with conformal gun paths and emit the deliverables - a robot program plus, for inkjet
 * colouring, one raster mask per coating level. Progress percentages, cooperative cancellation and
 * layer-geometry capture follow the same contract as the other kernels.
 *
 * No material is removed and no colour physics is modelled: gun distance, film thickness and the
 * material budget are geometric quantities here, and the kinematic calibration belongs to the cell.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_COATING_PIPELINE_KERNEL_HPP
#define HSBA_SLICER_COATING_PIPELINE_KERNEL_HPP

#include <string>

#include "LibHsBaSlicer/Pipeline/kernel_types.hpp"
#include "LibHsBaSlicer/export.h"
#include "pipelinetypes/pipeline_types.h"

namespace HsBa::Slicer::Kernel
{

/**
 * @brief Result of a synchronous coating run.
 *
 * Never throws for expected pipeline failures; they surface through @p success/@p cancelled/@p error.
 * @p mask_dir is the directory holding the per-level mask images, empty when they were not requested
 * or the part produced no zone geometry. Zones that name a colour of the colour source additionally get
 * one sub-directory per ink channel under @p mask_dir, described by its `channels.json`: a channel takes
 * the area its colour bounds inside the level, or the whole cross-section where the colour only stands
 * there along vertical faces.
 */
struct CoatingOutput
{
    bool success = false;
    int total_layers = 0;
    std::string export_path;      ///< Written robot program (empty on failure)
    std::string error;            ///< Human readable failure/cancellation reason (empty on success)
    double elapsed_seconds = 0.0;
    bool cancelled = false;       ///< True when a cancel request stopped the run
    GeometryCapture geometry;     ///< Populated only when config.capture_geometry was set
    int zone_count = 0;           ///< Zones the part was partitioned into
    float coat_volume = 0.0F;     ///< Geometric coat budget (mm^3)
    std::string mask_dir;         ///< Directory holding layer_%04d.png masks
    int color_channel_count = 0;  ///< Ink channels written under mask_dir (0 = colourless run)
};

/**
 * @brief Run the full coating pipeline synchronously.
 * @param cfg The C-ABI COATING configuration (read-only; its strings must stay valid for the call).
 * @param hooks Progress callback and cooperative cancellation flag (see Kernel::Hooks).
 * @return The native run output.
 */
HSBA_SLICER_LIB_API CoatingOutput RunCoating(const HsBaCoatingPipelineConfig_t& cfg, const Hooks& hooks);

}  // namespace HsBa::Slicer::Kernel

#endif  // !HSBA_SLICER_COATING_PIPELINE_KERNEL_HPP
