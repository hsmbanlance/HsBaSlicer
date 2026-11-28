/** @file machine_pipeline_test.cpp
 * @brief Subtractive post-processing through the C ABI: defaults, failure reasons, cancellation,
 * the written program and the preview snapshot it captures.
 *
 * The target is an ASCII STL cube the test writes itself: mesh loading needs neither the CAD kernel
 * nor a sample file on disk, and a cube is the one shape whose machined band can be predicted -
 * every level carries a square outline grown by the allowance, so a run without a scan still has to
 * produce passes at every level.
 * @author HsBa
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#define BOOST_TEST_MODULE GuiApiMachinePipelineTest
#include <boost/test/included/unit_test.hpp>

#include "DllHsBaSlicer/geometry_export.h"
#include "DllHsBaSlicer/machine_pipeline.h"
#include "DllHsBaSlicer/model_preprocess.h"
#include "DllHsBaSlicer/progress_stage.h"
#include "pipelinetypes/pipeline_types.h"

namespace
{
constexpr float kExtent = 6.0F;  // The cube spans [0, kExtent]^3.

/** @brief One closed cube as twelve ASCII STL facets, corners shared between faces. */
std::string MakeBoxStl()
{
    static const float verts[8][3] = {
        {0.0F, 0.0F, 0.0F}, {kExtent, 0.0F, 0.0F}, {kExtent, kExtent, 0.0F}, {0.0F, kExtent, 0.0F},
        {0.0F, 0.0F, kExtent}, {kExtent, 0.0F, kExtent}, {kExtent, kExtent, kExtent}, {0.0F, kExtent, kExtent},
    };
    static const int tris[12][3] = {
        {0, 3, 2}, {0, 2, 1}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
        {2, 3, 7}, {2, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5},
    };
    std::string text = "solid box\n";
    for (const auto& tri : tris)
    {
        text += "  facet normal 0.0 0.0 1.0\n    outer loop\n";
        for (const int index : tri)
        {
            text += "      vertex " + std::to_string(verts[index][0]) + " " + std::to_string(verts[index][1])
                  + " " + std::to_string(verts[index][2]) + "\n";
        }
        text += "    endloop\n  endfacet\n";
    }
    text += "endsolid box\n";
    return text;
}

/** @brief One temp file owned by the case, removed when the case ends. */
class TempFile
{
public:
    TempFile(const char* tag, const char* extension, const std::string& text)
        : path_(std::filesystem::temp_directory_path() / (std::string("hsba_machine_") + tag + extension)),
          text_(path_.string())
    {
        std::ofstream output(path_, std::ios::binary);
        output << text;
    }
    /// @brief A path that is written by the pipeline instead of by the test.
    TempFile(const char* tag, const char* extension)
        : path_(std::filesystem::temp_directory_path() / (std::string("hsba_machine_") + tag + extension)),
          text_(path_.string())
    {
    }
    ~TempFile()
    {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    /// @brief Path text kept alive with the file: a config field points at it across the run.
    const std::string& string() const { return text_; }
    bool exists() const { return std::filesystem::exists(path_); }
    std::size_t size() const { return std::filesystem::file_size(path_); }
    std::string text() const
    {
        std::ifstream input(path_, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    }

private:
    std::filesystem::path path_;
    std::string text_;
};

/** @brief Stage texts and percentages the run reported, in arrival order. */
struct StageLog
{
    std::vector<std::string> stages;
    std::vector<int> percents;
    int classified = 0;  ///< Ticks HsBaStageFromText could place
};

void LogStage(int percent, const char* stage, void* user_data)
{
    auto* log = static_cast<StageLog*>(user_data);
    log->stages.emplace_back(stage ? stage : "");
    log->percents.push_back(percent);
    if (HsBaStageFromText(stage) != HSBA_STAGE_UNKNOWN)
    {
        ++log->classified;
    }
}

/** @brief What the async completion callback managed to read out of the delivered snapshot. */
struct AsyncWatch
{
    std::atomic<int> fired{0};
    int success = 0;
    int layers = 0;
    long long geometry = 0;
    std::string message;
};

/**
 * @brief Completion hook of the async entry: it only reads the snapshot.
 *
 * The job owns the struct and its strings and releases them when this returns, so calling
 * HsBaFreeMachinePipelineResult here would free the same buffers twice.
 */
void NoteMachineResult(HsBaMachinePipelineResult_t result, void* user_data)
{
    auto* watch = static_cast<AsyncWatch*>(user_data);
    watch->success = result.success;
    watch->layers = result.total_layers;
    watch->geometry = result.geometry_id;
    watch->message = result.error_message ? result.error_message : "";
    watch->fired.store(1, std::memory_order_release);
}

/** @brief A machine config pointed at @p target and writing to @p output. */
HsBaMachinePipelineConfig_t BoxConfig(const TempFile& target, const TempFile& output)
{
    HsBaMachinePipelineConfig_t cfg = HsBaCreateDefaultMachineConfig();
    cfg.model_path = target.string().c_str();
    cfg.output_path = output.string().c_str();
    cfg.layer_height = 1.0F;
    // A 2 mm allowance on a 6 mm cube leaves a band wide enough for several concentric passes, which
    // is what separates the ring strategy from the zigzag one further down.
    cfg.stock_allowance = 2.0F;
    cfg.cutter_diameter = 1.0F;
    cfg.stepover = 0.5F;
    return cfg;
}

/** @brief Every distinct stage word a full machine run is expected to report. */
const std::vector<std::string>& ExpectedStages()
{
    static const std::vector<std::string> stages = {
        "Loading model...",       "Model loaded",            "Aligning scan...",
        "Remeshing scan...",      "Scan aligned",            "Computing machining stock...",
        "Machining stock computed", "Generating tool path...", "Tool path generated",
        "Writing G-code file...", "Pipeline complete",
    };
    return stages;
}
}  // namespace

BOOST_AUTO_TEST_SUITE(machine_pipeline)

// The defaults are what a REST "default-config" answer and every host that leaves a field alone
// depend on, so the numbers themselves are pinned rather than merely their positivity.
BOOST_AUTO_TEST_CASE(default_config_carries_the_documented_budget)
{
    const HsBaMachinePipelineConfig_t cfg = HsBaCreateDefaultMachineConfig();
    BOOST_CHECK_EQUAL(cfg.struct_size, static_cast<unsigned>(sizeof(cfg)));
    BOOST_CHECK_EQUAL(cfg.stock_allowance, 0.2F);
    BOOST_CHECK_EQUAL(cfg.layer_height, 0.3F);
    BOOST_CHECK_EQUAL(cfg.cutter_diameter, 6.0F);
    BOOST_CHECK_EQUAL(cfg.stepover, 2.0F);
    BOOST_CHECK_EQUAL(static_cast<int>(cfg.strategy), static_cast<int>(HSBA_MACHINE_RING));
    BOOST_CHECK_EQUAL(static_cast<int>(cfg.axis), static_cast<int>(HSBA_MACHINE_AXIS_Z));
    BOOST_CHECK_EQUAL(cfg.voxel_size, 0.0F);
    BOOST_CHECK_EQUAL(cfg.outlier_k, 0);
    BOOST_CHECK(cfg.model_name == nullptr);
    BOOST_CHECK(cfg.model_path == nullptr);
    BOOST_CHECK(cfg.scan_name == nullptr);
    BOOST_CHECK(cfg.scan_path == nullptr);
    BOOST_CHECK(cfg.output_path == nullptr);
    BOOST_CHECK(cfg.post_process_lua_script == nullptr);
    // Opt-in guards stay off by default: a host that never asked must not pay for capture.
    BOOST_CHECK_EQUAL(cfg.capture_geometry, 0);
    BOOST_CHECK(cfg.cancel_flag == nullptr);
}

// A config with no target at all has to answer with the half that is missing instead of crashing or
// reporting an empty success, which is what a REST client reads back as the 400-worthy reason.
BOOST_AUTO_TEST_CASE(a_run_without_any_input_reports_why)
{
    HsBaMachinePipelineConfig_t cfg = HsBaCreateDefaultMachineConfig();
    HsBaMachinePipelineResult_t result = HsBaRunMachinePipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    BOOST_CHECK_NE(std::string(result.error_message).find("target"), std::string::npos);
    BOOST_CHECK(result.output_path == nullptr);
    BOOST_CHECK_EQUAL(result.total_layers, 0);
    BOOST_CHECK_EQUAL(result.scan_point_count, 0);
    BOOST_CHECK_EQUAL(result.removed_volume, 0.0F);
    BOOST_CHECK_EQUAL(result.geometry_id, 0);
    HsBaFreeMachinePipelineResult(&result);
    // Freeing releases the buffers, so the second call cannot double-delete.
    BOOST_CHECK(result.error_message == nullptr);
    HsBaFreeMachinePipelineResult(&result);

    // The NULL config is a caller bug the ABI absorbs rather than forwards to the kernel.
    HsBaMachinePipelineResult_t null_run = HsBaRunMachinePipeline(nullptr, nullptr, nullptr);
    BOOST_CHECK_EQUAL(null_run.success, 0);
    BOOST_REQUIRE(null_run.error_message != nullptr);
    BOOST_CHECK_NE(std::string(null_run.error_message).find("configuration"), std::string::npos);
    HsBaFreeMachinePipelineResult(&null_run);
}

// The cube is 6 mm tall at 1 mm per level, and with no measurement the plan takes off the nominal
// allowance band, which exists at every level: a silent zero-layer success would be the worst
// possible answer here, because the caller would download an empty program.
BOOST_AUTO_TEST_CASE(plans_the_nominal_band_when_no_scan_is_given)
{
    const TempFile target("target", ".stl", MakeBoxStl());
    const TempFile output("nominal", ".nc");
    HsBaMachinePipelineConfig_t cfg = BoxConfig(target, output);

    StageLog log;
    HsBaMachinePipelineResult_t result = HsBaRunMachinePipeline(&cfg, LogStage, &log);
    BOOST_CHECK_MESSAGE(result.success == 1, "machine run failed: "
                                                 << (result.error_message ? result.error_message : ""));
    // Six millimetres at one per level stack six planes, but the sixth lands on the cap and yields
    // no cross-section, so the program carries the levels that actually had material to take off.
    BOOST_CHECK_GE(result.total_layers, 5);
    BOOST_CHECK_LE(result.total_layers, 6);
    BOOST_CHECK_EQUAL(result.scan_point_count, 0);  // nothing was measured
    BOOST_CHECK(result.removed_volume > 0.0F);
    BOOST_REQUIRE(result.output_path != nullptr);
    BOOST_CHECK_EQUAL(std::string(result.output_path), output.string());
    BOOST_CHECK(result.error_message == nullptr || result.error_message[0] == '\0');
    BOOST_CHECK(output.exists());
    BOOST_CHECK(output.size() > 0u);

    // Plain G-code: the units header and absolute positioning come from the path writer, and the
    // passes themselves are linear moves. No spindle word, because motion is all this emits.
    const std::string program = output.text();
    BOOST_CHECK_NE(program.find("G21"), std::string::npos);
    BOOST_CHECK_NE(program.find("G90"), std::string::npos);
    BOOST_CHECK_NE(program.find("G1 X"), std::string::npos);
    // The band reaches outside the cube, so a negative coordinate has to show up; a plan that only
    // traced the part's own footprint would never leave it and would machine nothing.
    BOOST_CHECK_NE(program.find("X-"), std::string::npos);
    BOOST_CHECK_EQUAL(program.find("M3"), std::string::npos);

    // Every reported stage word is classifiable, and the sequence reaches 100%.
    BOOST_CHECK_EQUAL(log.percents.size(), log.stages.size());
    BOOST_CHECK(!log.stages.empty());
    BOOST_CHECK_EQUAL(log.classified, static_cast<int>(log.stages.size()));
    BOOST_CHECK_EQUAL(log.percents.front(), 0);
    BOOST_CHECK_EQUAL(log.percents.back(), 100);
    for (const std::string& stage : ExpectedStages())
    {
        BOOST_CHECK_MESSAGE(std::find(log.stages.begin(), log.stages.end(), stage) != log.stages.end(),
                            "machine never reported '" << stage << "'");
    }

    HsBaFreeMachinePipelineResult(&result);
}

// A tool wider than the stepover tiles the band into several concentric passes; a zigzag strategy
// tiles it with lines instead. Both must still write a program, and the zigzag one must not be a
// copy of the ring one.
BOOST_AUTO_TEST_CASE(zigzag_strategy_writes_a_different_program)
{
    const TempFile target("target2", ".stl", MakeBoxStl());
    const TempFile ring_out("ring", ".nc");
    const TempFile zig_out("zig", ".nc");

    HsBaMachinePipelineConfig_t ring = BoxConfig(target, ring_out);
    HsBaMachinePipelineResult_t ring_result = HsBaRunMachinePipeline(&ring, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(ring_result.success == 1, "ring run failed: "
                                                      << (ring_result.error_message ? ring_result.error_message : ""));

    HsBaMachinePipelineConfig_t zig = BoxConfig(target, zig_out);
    zig.strategy = HSBA_MACHINE_ZIGZAG;
    HsBaMachinePipelineResult_t zig_result = HsBaRunMachinePipeline(&zig, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(zig_result.success == 1,
                        "zigzag run failed: " << (zig_result.error_message ? zig_result.error_message : ""));

    BOOST_CHECK_EQUAL(ring_result.total_layers, zig_result.total_layers);
    const std::string ring_text = ring_out.text();
    const std::string zig_text = zig_out.text();
    BOOST_CHECK(ring_text != zig_text);
    BOOST_CHECK_NE(zig_text.find("G1 X"), std::string::npos);

    HsBaFreeMachinePipelineResult(&ring_result);
    HsBaFreeMachinePipelineResult(&zig_result);
}

// The CAM semantics are the reason this pipeline does not own an IPath of its own: the post-processor
// script turns motion into a dialect, and a script that returns nothing must fail the run rather than
// leave an empty file where a program was promised.
BOOST_AUTO_TEST_CASE(post_process_script_rewrites_the_program)
{
    const TempFile target("target3", ".stl", MakeBoxStl());
    const TempFile output("post", ".nc");
    HsBaMachinePipelineConfig_t cfg = BoxConfig(target, output);
    static const char* kScript =
        "local lines = {\"; post-processed\", \"M3 S8000\"}\n"
        "for i, p in ipairs(points) do\n"
        "    lines[#lines + 1] = string.format(\"%s X%.4f Y%.4f Z%.4f\", p.type, p.p1.x, p.p1.y, p.p1.z)\n"
        "end\n"
        "lines[#lines + 1] = \"M5\"\n"
        "return table.concat(lines, \"\\n\")\n";
    cfg.post_process_lua_script = kScript;

    HsBaMachinePipelineResult_t result = HsBaRunMachinePipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(result.success == 1,
                        "post-processed run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_CHECK(result.total_layers > 0);
    const std::string program = output.text();
    BOOST_CHECK_NE(program.find("; post-processed"), std::string::npos);
    BOOST_CHECK_NE(program.find("M3 S8000"), std::string::npos);
    BOOST_CHECK_NE(program.find("M5"), std::string::npos);
    // The motion survived the rewrite: the script rebuilt it from `points`, so the band that reaches
    // past the part has to still be there, while the writer's own header is gone.
    BOOST_CHECK_NE(program.find("X-"), std::string::npos);
    BOOST_CHECK_EQUAL(program.find("G21"), std::string::npos);  // the script replaced the header
    HsBaFreeMachinePipelineResult(&result);

    // A script that answers nothing is a failed export, not an empty file.
    const TempFile silent("silent", ".nc");
    HsBaMachinePipelineConfig_t quiet = BoxConfig(target, silent);
    quiet.post_process_lua_script = "local unused = #points\n";
    HsBaMachinePipelineResult_t quiet_result = HsBaRunMachinePipeline(&quiet, nullptr, nullptr);
    BOOST_CHECK_EQUAL(quiet_result.success, 0);
    BOOST_REQUIRE(quiet_result.error_message != nullptr);
    BOOST_CHECK_NE(std::string(quiet_result.error_message).find("post-process"), std::string::npos);
    BOOST_CHECK(quiet_result.output_path == nullptr);
    BOOST_CHECK(!silent.exists());
    HsBaFreeMachinePipelineResult(&quiet_result);
}

// Cooperative cancellation is the only way a host stops a long plan: the flag has to be honoured
// before the file is written, and the error text has to keep the "Cancelled" prefix the ABI uses to
// tell a stop apart from a failure.
BOOST_AUTO_TEST_CASE(cancel_flag_stops_the_plan_before_it_writes)
{
    const TempFile target("target4", ".stl", MakeBoxStl());
    const TempFile output("cancelled", ".nc");
    HsBaMachinePipelineConfig_t cfg = BoxConfig(target, output);
    const std::atomic<bool> cancel{true};
    cfg.cancel_flag = &cancel;

    HsBaMachinePipelineResult_t result = HsBaRunMachinePipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    BOOST_CHECK_EQUAL(std::string(result.error_message).compare(0, 9, "Cancelled"), 0);
    BOOST_CHECK(result.output_path == nullptr);
    BOOST_CHECK_EQUAL(result.geometry_id, 0);
    BOOST_CHECK(!output.exists());
    HsBaFreeMachinePipelineResult(&result);
}

// The preview panels read the snapshot, not the file: outlines carry the target, fills carry the
// band, and the tool centres ride along as a polyline so the console can show what will move.
BOOST_AUTO_TEST_CASE(captured_snapshot_describes_every_level)
{
    const TempFile target("target5", ".stl", MakeBoxStl());
    const TempFile output("capture", ".nc");
    HsBaMachinePipelineConfig_t cfg = BoxConfig(target, output);
    cfg.capture_geometry = 1;

    HsBaMachinePipelineResult_t result = HsBaRunMachinePipeline(&cfg, nullptr, nullptr);
    BOOST_REQUIRE_MESSAGE(result.success == 1,
                          "capture run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_REQUIRE_GT(result.geometry_id, 0);
    // The snapshot describes every planned level, including the ones whose band came out empty and
    // therefore earned no pass, so it can be wider than the program.
    const int captured = HsBaGeometryLayerCount(result.geometry_id);
    BOOST_CHECK_GE(captured, result.total_layers);
    BOOST_CHECK_LE(captured, 6);
    BOOST_REQUIRE_GT(captured, 0);

    HsBaLayerGeometry_t geom{};
    BOOST_REQUIRE_EQUAL(HsBaGetLayerGeometry(result.geometry_id, 0, &geom), 1);
    BOOST_CHECK_EQUAL(geom.layer_index, 0);
    BOOST_CHECK_GT(geom.outline_count, 0);   // the target cross-section
    BOOST_CHECK_GT(geom.fill_count, 0);      // the band to take off
    BOOST_REQUIRE(geom.outlines[0].xy != nullptr);
    BOOST_CHECK_GT(geom.outlines[0].point_count, 2);
    // The grown band cannot be smaller than the part it surrounds.
    BOOST_CHECK_GE(geom.bounds_max[0], geom.bounds_min[0]);
    HsBaFreeLayerGeometry(&geom);
    BOOST_CHECK(geom.outlines == nullptr);

    BOOST_CHECK_GT(HsBaGeometryPathPointCount(result.geometry_id), 0);
    HsBaGeometryPath_t path{};
    BOOST_REQUIRE_EQUAL(HsBaGetGeometryPath(result.geometry_id, &path), 1);
    BOOST_CHECK_GT(path.point_count, 2);
    BOOST_REQUIRE(path.xyz != nullptr);
    BOOST_CHECK_GE(path.z_max, path.z_min);
    HsBaFreeGeometryPath(&path);

    // The capture owns one reference; pin it and hand both back so the id really retires.
    BOOST_CHECK_EQUAL(HsBaRetainGeometrySnapshot(result.geometry_id), result.geometry_id);
    HsBaReleaseGeometrySnapshot(result.geometry_id);
    BOOST_CHECK_GT(HsBaGeometryLayerCount(result.geometry_id), 0);
    HsBaReleaseGeometrySnapshot(result.geometry_id);
    BOOST_CHECK_EQUAL(HsBaGeometryLayerCount(result.geometry_id), 0);

    HsBaFreeMachinePipelineResult(&result);
}

// A layer_height the part cannot be stacked with is a caller mistake, and the honest answer is a
// failure that names it - not a one-level program that silently ignores most of the part.
BOOST_AUTO_TEST_CASE(a_deeper_cut_than_the_part_is_rejected)
{
    const TempFile target("target6", ".stl", MakeBoxStl());
    const TempFile output("oversize", ".nc");
    HsBaMachinePipelineConfig_t cfg = BoxConfig(target, output);
    cfg.layer_height = 0.0F;
    HsBaMachinePipelineResult_t result = HsBaRunMachinePipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    BOOST_CHECK_NE(std::string(result.error_message).find("layer_height"), std::string::npos);
    BOOST_CHECK(!output.exists());
    HsBaFreeMachinePipelineResult(&result);

    // The same for a tool nobody could hold.
    HsBaMachinePipelineConfig_t blunt = BoxConfig(target, output);
    blunt.cutter_diameter = 0.0F;
    HsBaMachinePipelineResult_t blunt_result = HsBaRunMachinePipeline(&blunt, nullptr, nullptr);
    BOOST_CHECK_EQUAL(blunt_result.success, 0);
    BOOST_REQUIRE(blunt_result.error_message != nullptr);
    BOOST_CHECK_NE(std::string(blunt_result.error_message).find("cutter_diameter"), std::string::npos);
    HsBaFreeMachinePipelineResult(&blunt_result);
}

// A scan this build cannot read must fail with the backend named, not quietly plan the nominal band:
// the caller asked for measured machining and would otherwise get an unmeasured program.
BOOST_AUTO_TEST_CASE(a_scan_without_a_backend_says_so)
{
    const TempFile target("target7", ".stl", MakeBoxStl());
    const TempFile output("scan", ".nc");
    HsBaMachinePipelineConfig_t cfg = BoxConfig(target, output);
    cfg.scan_path = "hsba-machine-scan-missing.xyz";
    HsBaMachinePipelineResult_t result = HsBaRunMachinePipeline(&cfg, nullptr, nullptr);
    // Either the loader cannot open the file or the build has no point cloud backend; both are a
    // named failure, and neither may pass as a run that used the target alone.
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    BOOST_TEST_MESSAGE("scan-less run reported: " << result.error_message);
    BOOST_CHECK_EQUAL(result.scan_point_count, 0);
    HsBaFreeMachinePipelineResult(&result);
}

// The levels are tiled across the shared pipeline thread pool, which is what a host gets by default,
// so the order passes reach the file must not depend on which worker finished first. Two runs of one
// input have to answer byte for byte. HSBA_PIPELINE_THREADS is read once per process, so the
// single-thread side of that comparison is a separate ctest entry rather than a second pass here.
BOOST_AUTO_TEST_CASE(repeated_runs_write_the_same_program)
{
    const TempFile target("target8", ".stl", MakeBoxStl());

    for (HsBaMachineStrategy_t strategy : {HSBA_MACHINE_RING, HSBA_MACHINE_ZIGZAG})
    {
        const TempFile first("parity-a", ".nc");
        const TempFile second("parity-b", ".nc");

        HsBaMachinePipelineConfig_t a = BoxConfig(target, first);
        a.strategy = strategy;
        HsBaMachinePipelineResult_t ra = HsBaRunMachinePipeline(&a, nullptr, nullptr);
        HsBaMachinePipelineConfig_t b = BoxConfig(target, second);
        b.strategy = strategy;
        HsBaMachinePipelineResult_t rb = HsBaRunMachinePipeline(&b, nullptr, nullptr);

        BOOST_REQUIRE_MESSAGE(ra.success == 1, "first run failed: " << (ra.error_message ? ra.error_message : ""));
        BOOST_REQUIRE_MESSAGE(rb.success == 1, "second run failed: " << (rb.error_message ? rb.error_message : ""));
        BOOST_CHECK_EQUAL(ra.total_layers, rb.total_layers);
        // Exact rather than close: nothing about a run may depend on which worker finished first.
        BOOST_CHECK_EQUAL(ra.removed_volume, rb.removed_volume);
        BOOST_CHECK_EQUAL(first.text(), second.text());

        HsBaFreeMachinePipelineResult(&ra);
        HsBaFreeMachinePipelineResult(&rb);
    }
}

// The scan half of the pipeline leans on optional backends. Whatever this build has, an entry that
// cannot be served has to say so by name and leave its outputs untouched - never crash, never hand
// back a half-filled block. These are the same calls the Align/Remesh stages make through the Kernel.
BOOST_AUTO_TEST_CASE(entries_that_cannot_be_served_refuse_by_name)
{
    char error[256] = {};
    const float origin[3] = {0.0F, 0.0F, 0.0F};
    const float direction[3] = {0.0F, 0.0F, 1.0F};
    const char* absent = "hsba-machine-absent-model";
    BOOST_TEST_MESSAGE("point cloud backend: " << HsBaPointCloudAvailable()
                                              << ", surface path backend: " << HsBaSurfacePathAvailable());

    float* points = nullptr;
    int count = 0;
    BOOST_CHECK_EQUAL(HsBaSurfaceHelix(absent, origin, direction, 2.0F, 1.0F, 3.0F, 16, &points, &count, error,
                                       static_cast<int>(sizeof(error))), 0);
    BOOST_CHECK(points == nullptr);
    BOOST_CHECK_EQUAL(count, 0);
    BOOST_CHECK_NE(error[0], '\0');

    BOOST_CHECK_EQUAL(HsBaSurfaceSpiral(absent, origin, direction, 2.0F, 16, 1.0F, 3.0F, &points, &count, error,
                                        static_cast<int>(sizeof(error))), 0);
    BOOST_CHECK(points == nullptr);
    BOOST_CHECK_NE(error[0], '\0');

    // A mesh rebuild needs a model that exists; the name lookup has to fail before any kernel runs.
    BOOST_CHECK(HsBaPointCloudToMesh(absent, "hsba-machine-absent-mesh", 0.0F, 0.0F, error,
                                     static_cast<int>(sizeof(error))) == nullptr);
    BOOST_CHECK_NE(error[0], '\0');
    const float centroid[3] = {0.0F, 0.0F, 0.0F};
    BOOST_CHECK_EQUAL(HsBaPointCloudCentroid(absent, const_cast<float*>(centroid)), 0);
    BOOST_CHECK_EQUAL(HsBaPointCloudCount(absent), 0);
    // Releasing nothing is a no-op rather than a fault.
    HsBaFreeSurfacePoints(nullptr);
}

// The async entry has to answer exactly as the synchronous one does, only from a job thread: the
// program is on disk by the time the result callback runs, progress ticks cross the boundary, and the
// delivered snapshot stays readable on its own - the host must not free it, because the job does.
BOOST_AUTO_TEST_CASE(async_entry_delivers_a_borrowed_result)
{
    const TempFile target("target9", ".stl", MakeBoxStl());
    const TempFile output("async", ".nc");
    HsBaMachinePipelineConfig_t cfg = BoxConfig(target, output);
    cfg.capture_geometry = 1;

    StageLog log;
    AsyncWatch watch;
    HsBaRunMachinePipelineAsync(&cfg, &LogStage, &log, &NoteMachineResult, &watch);

    for (int tick = 0; tick < 3000 && watch.fired.load(std::memory_order_acquire) == 0; ++tick)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    BOOST_CHECK_EQUAL(watch.fired.load(), 1);
    BOOST_CHECK_MESSAGE(watch.success == 1, "async run reported: " << watch.message);
    BOOST_CHECK_GT(watch.layers, 0);
    BOOST_CHECK(output.exists());
    BOOST_CHECK_GT(log.stages.size(), 0U);
    BOOST_CHECK_GT(log.classified, 0);
    BOOST_CHECK_NE(watch.geometry, 0LL);
    // The snapshot belongs to the caller of the release, job thread included.
    HsBaReleaseGeometrySnapshot(watch.geometry);
}

BOOST_AUTO_TEST_SUITE_END()
