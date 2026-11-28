/**
 * @file main.cpp
 * @brief HsBaSlicer COATING (paint / plating / inkjet) pipeline examples
 *
 * Demonstrates the non-material-removing post-processing pipeline: the part is sectioned
 * into coating levels, partitioned into height-bounded zones, followed by a conformal gun
 * path at the configured standoff, and delivered as one robot program plus, optionally,
 * one raster mask image per level for an inkjet head.
 *
 * Nothing here is a physical process model: `coat_thickness` is a geometric budget and the
 * gun only rides `spray_standoff` further out than the surface it lays down on. Motion
 * calibration (film thickness versus flow, dwell, atomisation) stays with the cell.
 *
 * Platforms: Windows / Linux / macOS / Android / iOS
 */

#include <atomic>
#include <chrono>
#include <format>
#include <string>
#include <string_view>
#include <thread>

#include "coating_pipeline.h"

#ifndef HSBA_GAME_CONSOLE
#include "logger/logger.hpp"
using HsBa::Slicer::Log::LoggerSingletone;
#endif

// ---------------------------------------------------------------------------
// Cross-platform logging helper
// ---------------------------------------------------------------------------
namespace
{
void LogMsg(std::string_view msg)
{
#ifndef HSBA_GAME_CONSOLE
    LoggerSingletone::LogInfo(msg);
#else
    (void)msg;
#endif
}

void OnProgress(int percent, const char* stage, void* /*user_data*/)
{
#ifndef HSBA_GAME_CONSOLE
    LoggerSingletone::LogInfo(std::format("[{}%] {}", percent, stage));
#else
    (void)percent;
    (void)stage;
#endif
}

/// @brief Two height bands with different film budgets. The upper bound is left
///        deliberately open so the table works whatever the part height turns out to be.
const char* const kTwoZoneTable = R"json(
[
  {"name": "primer", "offset": 0.05, "z_from": 0.0,  "z_to": 20.0},
  {"name": "gloss",  "offset": 0.02, "z_from": 20.0, "z_to": 100000.0}
]
)json";
}  // namespace

// ---------------------------------------------------------------------------
// Example 1: Basic usage - spray coating with the default settings
// ---------------------------------------------------------------------------
static int RunPaintCoating()
{
    LogMsg("=== Example 1: COATING spray (paint) ===");

    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();

    cfg.model_name = "stanford_bunny";
    cfg.model_path = "models/stanford_bunny.stl";
    cfg.output_path = "output/coating_paint.txt";

    // Defaults: PAINT, thickness 0.02 mm, pitch 4.0 mm, standoff 20.0 mm, Z approach,
    // 64 samples per turn, ABB controller, one zone spanning the part, masks on.
    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, OnProgress, nullptr);

    if (result.success)
    {
        LogMsg(std::format("COATING paint OK! Levels: {}, zones: {}, program: {}, coat ~{:.3f} mm^3, time: {:.2f}s",
                           result.total_layers, result.zone_count, result.output_path ? result.output_path : "N/A",
                           static_cast<double>(result.coat_volume), result.elapsed_seconds));
        // export_mask_images defaults to 1, so the level images are there next to the program.
        LogMsg(std::format("Mask images: {}", result.mask_dir ? result.mask_dir : "not exported"));
    }
    else
    {
        LogMsg(std::format("COATING paint FAILED: {}", result.error_message ? result.error_message : "Unknown error"));
    }

    HsBaFreeCoatingPipelineResult(&result);
    return result.success;
}

// ---------------------------------------------------------------------------
// Example 2: Plating with a zone table
// ---------------------------------------------------------------------------
static int RunPlatingCoating()
{
    LogMsg("=== Example 2: COATING plating, two thickness zones ===");

    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();

    cfg.model_name = "stanford_bunny";
    cfg.model_path = "models/stanford_bunny.stl";
    cfg.mode = HSBA_COAT_PLATING;
    // PLATING grows the envelope by the zone offset, so the preview shows the plated shell
    // rather than the bare part. coat_thickness is only the fallback a zone without
    // "offset" inherits.
    cfg.coat_thickness = 0.05F;
    cfg.zones_json = kTwoZoneTable;
    // A denser pattern for a plated part: pitch is both the pass spacing and the level height.
    cfg.spray_pitch = 2.0F;
    cfg.samples_per_turn = 32;
    cfg.output_path = "output/coating_plating.txt";

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, OnProgress, nullptr);

    if (result.success)
    {
        LogMsg(std::format("COATING plating done! Levels: {}, zones: {}, coat budget: {:.3f} mm^3",
                           result.total_layers, result.zone_count, static_cast<double>(result.coat_volume)));
    }
    else
    {
        // A malformed table (not an array) is rejected outright; an inverted band such as
        // z_to <= z_from is silently dropped, and if every zone misses the part the run fails
        // with "no spray pass could be built" instead of delivering an empty program.
        LogMsg(std::format("COATING plating FAILED: {}",
                           result.error_message ? result.error_message : "Unknown error"));
    }

    HsBaFreeCoatingPipelineResult(&result);
    return result.success;
}

// ---------------------------------------------------------------------------
// Example 3: Inkjet colouring - the masks are the deliverable
// ---------------------------------------------------------------------------
static int RunInkjetCoating()
{
    LogMsg("=== Example 3: COATING inkjet masks ===");

    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();

    cfg.model_name = "stanford_bunny";
    cfg.model_path = "models/stanford_bunny.stl";
    // INKJET_MASK keeps the geometry untouched and forces per-level masks on, so a head
    // driver can consume the PNG stack without asking for export_mask_images explicitly.
    cfg.mode = HSBA_COAT_INKJET_MASK;
    // The gun hugs the coated envelope instead of standing off from it: the mask raster and
    // the printed pattern must stay aligned.
    cfg.spray_standoff = 0.0F;
    cfg.spray_pitch = 1.0F;
    cfg.export_mask_images = 1;
    cfg.output_path = "output/coating_inkjet.txt";

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, OnProgress, nullptr);

    if (result.success)
    {
        // Masks land in `<program name without extension>_masks` as layer_%04d.png, white
        // where the level must be coloured; the index is the level number.
        LogMsg(std::format("COATING inkjet done! Levels: {}, mask stack: {}", result.total_layers,
                           result.mask_dir ? result.mask_dir : std::string("missing")));
    }
    else
    {
        LogMsg(std::format("COATING inkjet FAILED: {}",
                           result.error_message ? result.error_message : "Unknown error"));
    }

    HsBaFreeCoatingPipelineResult(&result);
    return result.success;
}

// ---------------------------------------------------------------------------
// Example 4: Lua export override for another controller dialect
// ---------------------------------------------------------------------------
static int RunLuaExportCoating()
{
    LogMsg("=== Example 4: COATING with a Lua export script ===");

    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();

    cfg.model_name = "stanford_bunny";
    cfg.model_path = "models/stanford_bunny.stl";
    // robot_brand selects the built-in dialect when no script is given; an unrecognized
    // spelling falls back to ABB rather than failing.
    cfg.robot_brand = "KUKA";
    // Unlike MACHINE's inline post-processor, this field is a script FILE path (the SLA /
    // SLS / LOM export convention). The file must return the program text itself.
    cfg.export_lua_script = "scripts/my_coating_export.lua";
    cfg.export_mask_images = 0;
    cfg.output_path = "output/coating_custom.mod";

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, OnProgress, nullptr);

    if (result.success)
    {
        LogMsg(std::format("COATING custom program written: {}",
                           result.output_path ? result.output_path : "N/A"));
    }
    else
    {
        // A missing or unloadable script file surfaces as "failed to write the spray program";
        // a script that returns nothing is NOT rejected and leaves an empty file behind.
        LogMsg(std::format("COATING custom export FAILED: {}",
                           result.error_message ? result.error_message : "Unknown error"));
    }

    HsBaFreeCoatingPipelineResult(&result);
    return result.success;
}

// ---------------------------------------------------------------------------
// Example 5: Async pipeline with a captured geometry snapshot
// ---------------------------------------------------------------------------
static void OnCoatingPipelineComplete(HsBaCoatingPipelineResult_t result, void* user_data)
{
    auto* status = static_cast<std::atomic<int>*>(user_data);

    if (result.success)
    {
        LogMsg(std::format("[Async] COATING done! Levels: {}, program: {}, geometry id: {}, time: {:.2f}s",
                           result.total_layers, result.output_path ? result.output_path : "N/A",
                           result.geometry_id, result.elapsed_seconds));
        status->store(1, std::memory_order_release);
    }
    else
    {
        LogMsg(std::format("[Async] COATING FAILED: {}",
                           result.error_message ? result.error_message : "Unknown error"));
        status->store(-1, std::memory_order_release);
    }

    // No HsBaFreeCoatingPipelineResult here: the job hands this callback a borrowed snapshot and
    // releases it the moment the callback returns. Only the synchronous entry needs a free.
}

static int RunAsyncCoatingPipeline()
{
    LogMsg("=== Example 5: COATING Async Pipeline ===");

    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();
    cfg.model_name = "stanford_bunny";
    cfg.model_path = "models/stanford_bunny.stl";
    cfg.output_path = "output/coating_async.txt";
    cfg.samples_per_turn = 16;  // a coarse pass is enough for a preview overlay
    // capture_geometry fills a snapshot readable through geometry_export.h: outlines hold
    // the coated envelope, fills the zone areas, and the gun polyline is exposed as the
    // continuous path, so has_path is set for this run as well.
    cfg.capture_geometry = 1;

    // 0 while the job runs, 1 once it reported success, -1 on failure. An atomic with a real sleep
    // rather than a spin on a plain int: that race lets the optimiser drop the loop and main()
    // return before the job has written anything.
    std::atomic<int> status{0};
    HsBaRunCoatingPipelineAsync(&cfg, OnProgress, nullptr, OnCoatingPipelineComplete, &status);

    while (status.load(std::memory_order_acquire) == 0)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    LogMsg(std::format("COATING async pipeline finished, status: {}", status.load()));
    return status.load() > 0 ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------
int main()
{
    LogMsg("HsBaSlicer COATING Post-Processing Examples");
    LogMsg("===========================================");
    LogMsg("Deliverable: spray robot program plus per-level zone masks");
    LogMsg("");

    RunPaintCoating();
    RunPlatingCoating();
    RunInkjetCoating();
    RunLuaExportCoating();
    RunAsyncCoatingPipeline();

    LogMsg("All examples finished.");
    return 0;
}
