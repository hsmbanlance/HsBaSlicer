/** @file machine_pipeline.cpp
 * @brief Subtractive post-processing pipeline orchestration kernel implementation.
 *
 * The measured point cloud is rebuilt into a mesh and registered onto the target CAD; the difference
 * between the two (grown by the stock allowance) is the material that must be taken off, and that band
 * is cleared level by level with concentric or zigzag passes. Passes are tool-centre lines: the band is
 * shrunk by the tool radius before it is tiled, so no pass grinds past the surface it aims at.
 *
 * Everything is reported in the target model's frame - the scan is only used to find out where the
 * material actually is, and the axis setting rotates the part instead of the slicing plane, so the
 * emitted program stays tied to the CAD datum the fixture is built up from.
 *
 * Cutter-compensation words, the spindle and the tool change are not emitted here: G-code carries
 * motion only, and the post-process Lua script of the config turns it into whatever dialect and
 * auxiliary functions the control expects.
 * @author HsBa
 */
#include "LibHsBaSlicer/Pipeline/machine_pipeline.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include <Eigen/Geometry>

#include "2D/IntPolygon.hpp"
#include "2D/PolygonFill.hpp"
#include "LibHsBaSlicer/Path/machine_export.hpp"
#include "LibHsBaSlicer/Preprocess/model_preprocess.hpp"
#include "LibHsBaSlicer/Slice/mesh_slice.hpp"
#include "base/error.hpp"
#include "base/parallel.hpp"
#include "meshmodel/IglModel.hpp"

namespace HsBa::Slicer::Kernel
{

using HsBa::Slicer::Pipeline::ParallelForLayers;
namespace
{

/// @brief Pool keys this run owns for its lifetime, so a caller's models are never rewritten.
constexpr const char* kTargetKey = "hsba_machine_target";      ///< target loaded from model_path
constexpr const char* kScanKey = "hsba_machine_scan";          ///< cloud loaded from scan_path
constexpr const char* kScanCleanKey = "hsba_machine_scan_f";   ///< outlier-filtered copy of the above
constexpr const char* kStockKey = "hsba_machine_stock";        ///< mesh rebuilt from the cloud
constexpr const char* kCadKey = "hsba_machine_cad";            ///< rotated and registered target copy

/// @brief Millimetres to integer polygon units (see integerization in 2D/IntPolygon.hpp).
double MmToUnits(double mm)
{
    return mm * integerization;
}

struct Cfg
{
    std::string model_name;
    std::string model_path;
    std::string scan_name;
    std::string scan_path;
    float stock_allowance = 0.2F;
    float layer_height = 0.3F;
    float cutter_diameter = 6.0F;
    float stepover = 2.0F;
    int strategy = HSBA_MACHINE_RING;
    int axis = HSBA_MACHINE_AXIS_Z;
    float voxel_size = 0.0F;
    int outlier_k = 0;
    std::string output_path;
    std::string post_process_lua_script;
    std::function<void(int, std::string_view)> progress;
    bool capture_geometry = false;
    const std::atomic<bool>* cancel_flag = nullptr;

    bool CancelRequested() const
    {
        return cancel_flag && cancel_flag->load(std::memory_order_relaxed);
    }

    void CheckCancel() const
    {
        if (CancelRequested())
        {
            throw CancelledError("pipeline cancelled");
        }
    }
};

/// @brief One level's passes in the planning frame, before the part-frame mapping.
/// Rings stay integer polygons because the offsets that produced them are integer operations; the
/// conversion to millimetre points happens once, when the whole plan is mapped back.
struct PlannedLayer
{
    float z = 0.0F;
    std::vector<Polygon> rings;
};

/// @brief Everything the planning stages found out, in the planning frame.
struct Plan
{
    std::vector<PlannedLayer> layers;
    std::vector<Polygons> cad_geometry;   ///< target cross-section per level (preview outlines)
    std::vector<Polygons> band_geometry;  ///< material to remove per level (preview fills)
    std::vector<float> zs;
    int total_levels = 0;
    double removed_area = 0.0;  ///< mm^2 summed over levels, times the depth of cut
    int scan_point_count = 0;
    Eigen::Quaternionf to_part = Eigen::Quaternionf::Identity();
    Eigen::Vector3f shift = Eigen::Vector3f::Zero();
};

void ReportProgress(const Cfg& cfg, int percent, const std::string& stage)
{
    if (cfg.progress)
    {
        cfg.progress(percent, std::string_view(stage));
    }
}

Cfg BuildCfg(const HsBaMachinePipelineConfig_t& cfg, const Hooks& hooks)
{
    Cfg ic;
    ic.model_name = cfg.model_name ? cfg.model_name : "";
    ic.model_path = cfg.model_path ? cfg.model_path : "";
    ic.scan_name = cfg.scan_name ? cfg.scan_name : "";
    ic.scan_path = cfg.scan_path ? cfg.scan_path : "";
    ic.stock_allowance = cfg.stock_allowance;
    ic.layer_height = cfg.layer_height;
    ic.cutter_diameter = cfg.cutter_diameter;
    ic.stepover = cfg.stepover;
    ic.strategy = static_cast<int>(cfg.strategy);
    ic.axis = static_cast<int>(cfg.axis);
    ic.voxel_size = cfg.voxel_size;
    ic.outlier_k = cfg.outlier_k;
    ic.output_path = cfg.output_path ? cfg.output_path : "";
    ic.post_process_lua_script = cfg.post_process_lua_script ? cfg.post_process_lua_script : "";
    ic.progress = hooks.progress;
    ic.capture_geometry = cfg.capture_geometry != 0;
    ic.cancel_flag = static_cast<const std::atomic<bool>*>(cfg.cancel_flag);
    return ic;
}

/// @brief Unit vector of the requested leveling axis, which the kernel rotates onto +Z.
Eigen::Vector3f AxisVector(int axis)
{
    switch (axis)
    {
    case HSBA_MACHINE_AXIS_X:
        return Eigen::Vector3f::UnitX();
    case HSBA_MACHINE_AXIS_Y:
        return Eigen::Vector3f::UnitY();
    default:
        return Eigen::Vector3f::UnitZ();
    }
}

/// @brief Resolve the target CAD, returning the pool key it is readable under.
/// @param created set when the key belongs to this run and must be dropped afterwards.
std::string ResolveTarget(const Cfg& cfg, bool& created)
{
    created = false;
    if (!cfg.model_name.empty() && GetModel(cfg.model_name))
    {
        return cfg.model_name;
    }
    if (cfg.model_path.empty())
    {
        return {};
    }
    // Loading under a name the caller may already have published would either collide or silently
    // shadow it, so a file-path target goes in under a key this run owns.
    LoadModel(kTargetKey, cfg.model_path);
    created = true;
    return kTargetKey;
}

/// @brief Resolve the measured cloud into a pool key; empty when nothing was supplied.
std::string ResolveScan(const Cfg& cfg, bool& created)
{
    created = false;
    if (!cfg.scan_name.empty() && GetModel(cfg.scan_name))
    {
        return cfg.scan_name;
    }
    if (cfg.scan_path.empty())
    {
        return {};
    }
    LoadModel(kScanKey, cfg.scan_path);
    created = true;
    return kScanKey;
}

/// @brief Replace a pool entry under one of this run's own keys.
std::shared_ptr<IModel> PutModel(const std::string& key, std::shared_ptr<IModel> model)
{
    RemoveModel(key);
    return InsertModel(key, std::move(model));
}

/// @brief Map one planning-frame point into the part frame.
Eigen::Vector3f ToPart(const Point2& pt, float z, const Plan& plan)
{
    const Eigen::Vector3f local(static_cast<float>(static_cast<double>(pt.x) / integerization),
                                static_cast<float>(static_cast<double>(pt.y) / integerization), z);
    return plan.to_part * (local - plan.shift);
}

/// @brief Map planning-frame contours at @p z back into the part frame as tool-centre polylines.
std::vector<std::vector<Eigen::Vector3f>> ToPartPasses(const PlannedLayer& layer, const Plan& plan)
{
    std::vector<std::vector<Eigen::Vector3f>> out;
    out.reserve(layer.rings.size());
    for (const Polygon& ring : layer.rings)
    {
        if (ring.size() < 2)
        {
            continue;
        }
        std::vector<Eigen::Vector3f> line;
        line.reserve(ring.size());
        for (const Point2& pt : ring)
        {
            line.push_back(ToPart(pt, layer.z, plan));
        }
        out.push_back(std::move(line));
    }
    return out;
}

/// @brief The same mapping for the preview capture, which stays two-dimensional.
PolygonsD ToPartOutlines(const Polygons& polys, float z, const Plan& plan)
{
    PolygonsD out;
    out.reserve(polys.size());
    for (const Polygon& poly : polys)
    {
        PolygonD line;
        line.reserve(poly.size());
        for (const Point2& pt : poly)
        {
            const Eigen::Vector3f part = ToPart(pt, z, plan);
            line.push_back(Point2D{static_cast<double>(part.x()), static_cast<double>(part.y())});
        }
        out.push_back(std::move(line));
    }
    return out;
}

/// @brief Stages one to four: load, align, remesh and plan the passes. Throws on a bad setup.
void PlanMachine(const Cfg& cfg, Plan& plan, std::vector<std::string>& owned)
{
    // ========== Stage 1: LoadModel ==========
    ReportProgress(cfg, 0, "Loading model...");
    bool target_created = false;
    const std::string target_key = ResolveTarget(cfg, target_created);
    if (target_key.empty())
    {
        throw InvalidArgumentError("MACHINE needs a target: give model_name (model pool) or model_path (file)");
    }
    if (target_created)
    {
        owned.push_back(kTargetKey);
    }
    ReportProgress(cfg, 5, "Model loaded");

    // ========== Stage 2: Align ==========
    ReportProgress(cfg, 8, "Aligning scan...");
    bool scan_created = false;
    std::string scan_key = ResolveScan(cfg, scan_created);
    if (scan_created)
    {
        owned.push_back(kScanKey);
    }
    if (!scan_key.empty() && cfg.outlier_k > 0 && HasPointCloudSupport())
    {
        // Filtering writes a second cloud, so the caller's measurement stays untouched even when it
        // arrived under a published name.
        auto clean = RemovePointCloudOutliers(scan_key, kScanCleanKey, static_cast<std::size_t>(cfg.outlier_k),
                                              1.0F);
        if (clean)
        {
            owned.push_back(kScanCleanKey);
            scan_key = kScanCleanKey;
        }
    }

    // ========== Stage 3: Remesh ==========
    ReportProgress(cfg, 14, "Remeshing scan...");
    const bool have_cloud = !scan_key.empty();
    if (have_cloud && !HasPointCloudSupport())
    {
        throw NotSupportedError("MACHINE was given a scan but this build has no point cloud backend");
    }
    std::shared_ptr<IModel> stock_model;
    if (have_cloud)
    {
        plan.scan_point_count = static_cast<int>(std::min<std::size_t>(PointCloudCount(scan_key), 0x7FFFFFFF));
        stock_model = PointCloudToMesh(scan_key, kStockKey, cfg.voxel_size, 0.0F);
        if (stock_model)
        {
            owned.push_back(kStockKey);
        }
    }

    // Rotating the part, instead of adding slicing planes, keeps one slicing primitive for all three
    // leveling axes. The copy comes from the triangle soup so the caller's model object never moves.
    const Eigen::Vector3f axis = AxisVector(cfg.axis);
    const Eigen::Quaternionf align = Eigen::Quaternionf::FromTwoVectors(axis, Eigen::Vector3f::UnitZ());
    plan.to_part = align.inverse();

    const auto [cad_vertices, cad_faces] = GetModelTriangles(target_key);
    Eigen::MatrixXf rotated = cad_vertices * align.toRotationMatrix().transpose();
    auto registered = std::make_shared<IglModel>(rotated, cad_faces);
    Eigen::Vector3f cad_min(0.0F, 0.0F, 0.0F);
    Eigen::Vector3f cad_max(0.0F, 0.0F, 0.0F);
    registered->BoundingBox(cad_min, cad_max);
    // The scan is the physical truth, so the CAD is brought to it for planning; the paths are mapped
    // back at the end, which keeps the program on the CAD datum the fixture references.
    if (have_cloud)
    {
        plan.shift = PointCloudCentroid(scan_key) - 0.5F * (cad_min + cad_max);
        registered->Translate(plan.shift);
    }
    const auto cad_model = PutModel(kCadKey, registered);
    owned.push_back(kCadKey);
    const ModelInfo info = GetModelInfo(kCadKey);
    ReportProgress(cfg, 22, "Scan aligned");

    // ========== Stage 4: Stock and Toolpath ==========
    ReportProgress(cfg, 23, "Computing machining stock...");
    // Depth of cut is uniform for a grinding pass, so there is no separate first-layer height.
    const float height = info.bbox_max.z() - info.bbox_min.z();
    if (height <= 0.0F || cfg.layer_height <= 0.0F)
    {
        throw InvalidArgumentError("MACHINE needs a model with height and a positive layer_height");
    }
    const float tool_radius = cfg.cutter_diameter * 0.5F;
    if (tool_radius <= 0.0F)
    {
        throw InvalidArgumentError("MACHINE needs a positive cutter_diameter");
    }
    float step = cfg.stepover > 0.0F ? std::min(cfg.stepover, tool_radius) : tool_radius;
    step = std::max(step, 0.001F);
    const float allowance = cfg.stock_allowance > 0.0F ? cfg.stock_allowance : 0.0F;

    const int total = std::max(1, static_cast<int>(std::ceil(height / cfg.layer_height)));
    plan.total_levels = total;
    plan.layers.resize(static_cast<std::size_t>(total));
    plan.cad_geometry.resize(static_cast<std::size_t>(total));
    plan.band_geometry.resize(static_cast<std::size_t>(total));
    plan.zs.assign(static_cast<std::size_t>(total), 0.0F);
    std::vector<double> band_area(static_cast<std::size_t>(total), 0.0);

    const auto cad_topo = BuildSliceTopology(*cad_model);
    std::shared_ptr<FullTopoModel> stock_topo;
    if (stock_model)
    {
        stock_topo = BuildSliceTopology(*stock_model);
    }
    ReportProgress(cfg, 24, "Machining stock computed");

    ReportProgress(cfg, 25, "Generating tool path...");
    std::atomic<bool> cancelled{false};
    // Levels are independent and the topologies are only read, so levels tile across threads; each
    // level writes its own slot, which is what makes a single-thread run produce the same program.
    ParallelForLayers(
        total,
        [&](int i)
        {
            const std::size_t slot = static_cast<std::size_t>(i);
            if (cfg.CancelRequested())
            {
                cancelled = true;
                return;
            }
            const float z = info.bbox_min.z() + static_cast<float>(i + 1) * cfg.layer_height;
            plan.zs[slot] = z;
            const Polygons cad_int = Integerization(SliceLayer(*cad_topo, z));
            if (cad_int.empty())
            {
                return;
            }
            plan.cad_geometry[slot] = cad_int;

            // The surface to stop at, allowance included: with 0 the CAD profile is the target.
            Polygons keep = allowance > 0.0F ? Offset(cad_int, MmToUnits(allowance)) : cad_int;
            if (keep.empty())
            {
                keep = cad_int;
            }
            Polygons band;
            if (stock_topo)
            {
                band = Difference(Integerization(SliceLayer(*stock_topo, z)), keep);
            }
            if (band.empty())
            {
                // Nothing measured, or the measurement is already inside tolerance: the nominal
                // allowance band is all this plan is entitled to take off.
                band = Difference(keep, cad_int);
            }
            if (band.empty())
            {
                return;
            }
            plan.band_geometry[slot] = band;
            band_area[slot] = std::abs(Area(band));

            // Tool centres stay a radius away from the surface being produced, or a pass would cut
            // into the finished part. A band thinner than the tool keeps its own outline.
            Polygons centres = Offset(band, -MmToUnits(tool_radius));
            if (centres.empty())
            {
                centres = band;
            }

            PlannedLayer layer;
            layer.z = z;
            const double step_units = MmToUnits(step);
            // The whole level is tiled as one set. A band is outer loops plus the part's own loops
            // carried as holes, and tiling an island by itself would fill the interior the band was
            // carved out of - the program would grind into the finished surface.
            Polygons tiled = cfg.strategy == static_cast<int>(HSBA_MACHINE_ZIGZAG)
                                ? ZigzagFill(centres, step_units, 45.0, step_units)
                                : OffsetFill(centres, step_units, Clipper2Lib::JoinType::Round);
            if (tiled.empty())
            {
                tiled = centres;  // too thin to tile: the band outline itself is the pass
            }
            for (const Polygon& line : tiled)
            {
                if (line.size() >= 2)
                {
                    layer.rings.push_back(line);
                }
            }
            plan.layers[slot] = std::move(layer);
        },
        [&](int done)
        {
            ReportProgress(cfg, 25 + (done * 50) / total, "Generating tool path");
        });
    if (cancelled.load())
    {
        throw CancelledError("pipeline cancelled");
    }
    for (const double a : band_area)
    {
        plan.removed_area += a;
    }
    ReportProgress(cfg, 78, "Tool path generated");
}

/// @brief Stage five: hand the plan to the writer, after mapping it back into the part frame.
void WriteMachinePlan(const Cfg& cfg, const Plan& plan, MachineOutput& result)
{
    MachineToolPath tool_path;
    tool_path.rapid_height = std::max(1.0F, 2.0F * cfg.layer_height);
    tool_path.comment = std::format("HsBa MACHINE strategy={} levels={} allowance={:.3f}",
                                    cfg.strategy == static_cast<int>(HSBA_MACHINE_ZIGZAG) ? "zigzag" : "ring",
                                    plan.total_levels, cfg.stock_allowance);

    for (const PlannedLayer& layer : plan.layers)
    {
        if (layer.rings.empty())
        {
            continue;
        }
        MachineLayerPass out;
        out.passes = ToPartPasses(layer, plan);
        if (out.passes.empty())
        {
            continue;
        }
        // The level marker the writer needs is a property of the mapped points, not of the planning
        // height, which lives in a rotated frame.
        for (const std::vector<Eigen::Vector3f>& pass : out.passes)
        {
            for (const Eigen::Vector3f& pt : pass)
            {
                out.z = std::max(out.z, pt.z());
            }
        }
        tool_path.layers.push_back(std::move(out));
    }

    if (cfg.capture_geometry)
    {
        result.geometry.zs.reserve(plan.zs.size());
        for (std::size_t i = 0; i < plan.zs.size(); ++i)
        {
            const float z = plan.zs[i];
            result.geometry.zs.push_back(static_cast<double>((plan.to_part * (Eigen::Vector3f(0.0F, 0.0F, z)
                                                                              - plan.shift)).z()));
            result.geometry.outlines.push_back(ToPartOutlines(plan.cad_geometry[i], z, plan));
            result.geometry.fills.push_back(ToPartOutlines(plan.band_geometry[i], z, plan));
        }
        // The cut centres are the program the host is about to run, so publish them alongside the
        // contours, in the part frame, exactly as a WAAM spiral publishes its weld bead.
        for (const MachineLayerPass& layer : tool_path.layers)
        {
            for (const std::vector<Eigen::Vector3f>& pass : layer.passes)
            {
                for (const Eigen::Vector3f& pt : pass)
                {
                    result.geometry.path_xyz.push_back(static_cast<double>(pt.x()));
                    result.geometry.path_xyz.push_back(static_cast<double>(pt.y()));
                    result.geometry.path_xyz.push_back(static_cast<double>(pt.z()));
                }
            }
        }
        result.geometry.valid = true;
    }

    std::string output_path = cfg.output_path;
    if (output_path.empty())
    {
        output_path = (cfg.model_name.empty() ? std::string("machine") : cfg.model_name) + "_machine.nc";
    }
    ReportProgress(cfg, 85, "Writing G-code file...");
    std::string export_error;
    if (!SaveMachinePath(tool_path, output_path, cfg.post_process_lua_script, &export_error))
    {
        throw IOError("failed to write the tool path: " + export_error);
    }
    result.export_path = output_path;
    result.total_layers = static_cast<int>(tool_path.layers.size());
}

MachineOutput RunPipeline(const Cfg& cfg)
{
    MachineOutput result;
    const auto start_time = std::chrono::steady_clock::now();

    // Every pool key this run created, dropped again on all exit paths including the error ones.
    std::vector<std::string> owned;
    const auto cleanup = [&owned]()
    {
        for (const std::string& key : owned)
        {
            try
            {
                RemoveModel(key);
            }
            catch (const RuntimeError&)
            {
                // A pool entry that is already gone is not worth failing a run over.
            }
        }
    };

    try
    {
        Plan plan;
        PlanMachine(cfg, plan, owned);
        result.scan_point_count = plan.scan_point_count;
        result.removed_volume =
            static_cast<float>(plan.removed_area / (integerization * integerization) * cfg.layer_height);
        cfg.CheckCancel();

        // A part that needs nothing removed is still a finished run: an empty program with zero
        // layers is the honest answer to "the measurement says this print is already good".
        bool any_pass = false;
        for (const PlannedLayer& layer : plan.layers)
        {
            any_pass = any_pass || !layer.rings.empty();
        }
        if (any_pass)
        {
            WriteMachinePlan(cfg, plan, result);
        }
        else
        {
            result.total_layers = 0;
        }
        result.success = true;
        ReportProgress(cfg, 100, "Pipeline complete");
    }
    catch (const CancelledError& e)
    {
        result.success = false;
        result.cancelled = true;
        result.geometry.valid = false;
        // The "Cancelled" prefix is what the C ABI callers use to tell a cancelled run apart from a
        // failed one, since the result structs carry no status field.
        result.error = std::string("Cancelled: ") + e.what();
    }
    catch (const RuntimeError& e)
    {
        result.success = false;
        result.geometry.valid = false;
        result.error = std::string("Pipeline error: ") + e.what();
    }

    cleanup();
    const auto end_time = std::chrono::steady_clock::now();
    result.elapsed_seconds = std::chrono::duration<double>(end_time - start_time).count();
    return result;
}

}  // namespace

MachineOutput RunMachine(const HsBaMachinePipelineConfig_t& cfg, const Hooks& hooks)
{
    return RunPipeline(BuildCfg(cfg, hooks));
}

}  // namespace HsBa::Slicer::Kernel
