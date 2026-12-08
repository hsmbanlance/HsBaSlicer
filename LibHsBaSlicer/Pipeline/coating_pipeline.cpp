/** @file coating_pipeline.cpp
 * @brief Coating post-processing pipeline orchestration kernel implementation.
 *
 * The part is sliced at the gun pitch, partitioned into height-bounded zones and each zone is followed
 * at standoff distance by one continuous rising pass: the silhouette of a level is resampled to a fixed
 * number of points per revolution and its height is ramped into the next level, so the gun sweeps around
 * the part without retracting - the same construction the WAAM spiral mode uses for its weld bead.
 * Inkjet colouring additionally renders one raster mask per level, which is what a head driver consumes.
 * A zone may also name a colour of an authored model (.obj with .mtl, .ply, or .glb/.gltf when the build
 * has cgltf): the coloured faces are clipped into each level's slab and exported as an extra per-channel
 * mask stack under the same directory.
 * Where a colour bounds an area inside a level only that area is inked; a colour that reaches the level
 * purely along vertical walls bounds nothing, and there the level's whole cross-section counts as its,
 * because the surface the gun follows is exactly what was painted.
 *
 * The coat is a geometric quantity here: the deposit budget is the area of the ring the thickness adds,
 * which is what a plating bath and a spray gun both have to supply. Gun calibration (film thickness versus
 * distance, speed and duty cycle) belongs to the cell, not to this library.
 * @author HsBa
 */
#include "LibHsBaSlicer/Pipeline/coating_pipeline.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include <Eigen/Geometry>
#include <rapidjson/document.h>

#include "2D/IntPolygon.hpp"
#include "LibHsBaSlicer/Path/coating_export.hpp"
#include "LibHsBaSlicer/Preprocess/model_preprocess.hpp"
#include "LibHsBaSlicer/Slice/mesh_slice.hpp"
#include "base/encoding_convert.hpp"
#include "base/error.hpp"
#include "base/parallel.hpp"
#include "meshmodel/ColoredMesh.hpp"
#include "meshmodel/IglModel.hpp"

namespace HsBa::Slicer::Kernel
{

using HsBa::Slicer::Pipeline::ParallelForLayers;
namespace
{

/// @brief Pool keys this run owns: a part loaded from a path, and the rotated working copy.
constexpr const char* kPartKey = "hsba_coating_part";
constexpr const char* kWorkKey = "hsba_coating_work";

/// @brief One coating zone: a height band with its own coat thickness.
struct Zone
{
    std::string name = "all";
    float offset = 0.02F;
    double z_from = 0.0;
    double z_to = 0.0;
    std::string color;   ///< colour of the colour source this zone inks, empty = geometric zone
    float tolerance = 0.05F;  ///< how far a zone colour may drift from the palette entry it matched
    int channel = ColoredMesh::kNoChannel;  ///< resolved palette index, filled by BindColorSources
};

struct Cfg
{
    std::string model_name;
    std::string model_path;
    int mode = HSBA_COAT_PAINT;
    float coat_thickness = 0.02F;
    std::string zones_json;
    std::string color_source_path;
    float spray_pitch = 4.0F;
    float spray_standoff = 20.0F;
    int spray_axis = HSBA_MACHINE_AXIS_Z;
    int samples_per_turn = 64;
    std::string robot_brand;
    std::string output_path;
    int export_mask_images = 1;
    std::string export_lua_script;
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

void ReportProgress(const Cfg& cfg, int percent, const std::string& stage)
{
    if (cfg.progress)
    {
        cfg.progress(percent, std::string_view(stage));
    }
}

Cfg BuildCfg(const HsBaCoatingPipelineConfig_t& cfg, const Hooks& hooks)
{
    Cfg ic;
    ic.model_name = cfg.model_name ? cfg.model_name : "";
    ic.model_path = cfg.model_path ? cfg.model_path : "";
    ic.mode = static_cast<int>(cfg.mode);
    ic.coat_thickness = cfg.coat_thickness;
    ic.zones_json = cfg.zones_json ? cfg.zones_json : "";
    ic.color_source_path = cfg.color_source_path ? cfg.color_source_path : "";
    ic.spray_pitch = cfg.spray_pitch;
    ic.spray_standoff = cfg.spray_standoff;
    ic.spray_axis = static_cast<int>(cfg.spray_axis);
    ic.samples_per_turn = cfg.samples_per_turn;
    ic.robot_brand = cfg.robot_brand ? cfg.robot_brand : "";
    ic.output_path = cfg.output_path ? cfg.output_path : "";
    ic.export_mask_images = cfg.export_mask_images;
    ic.export_lua_script = cfg.export_lua_script ? cfg.export_lua_script : "";
    ic.progress = hooks.progress;
    ic.capture_geometry = cfg.capture_geometry != 0;
    ic.cancel_flag = static_cast<const std::atomic<bool>*>(cfg.cancel_flag);
    return ic;
}

double MmToUnits(double mm)
{
    return mm * integerization;
}

/// @brief Unit vector of the requested gun approach axis, rotated onto +Z for planning.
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

/**
 * @brief Parse the zone table, falling back to one zone over the whole part.
 *
 * A malformed entry is skipped rather than aborting the run, because a hand-edited table with a typo
 * should still coat the part; only a document that is not an object array at all is an error.
 */
std::vector<Zone> ParseZones(const Cfg& cfg, double z_min, double z_max)
{
    std::vector<Zone> zones;
    if (!cfg.zones_json.empty())
    {
        rapidjson::Document doc;
        doc.Parse(cfg.zones_json.c_str());
        if (doc.HasParseError() || !doc.IsArray())
        {
            throw InvalidArgumentError("zones_json must be a JSON array of zone objects");
        }
        for (const auto& item : doc.GetArray())
        {
            if (!item.IsObject())
            {
                continue;
            }
            Zone zone;
            zone.offset = cfg.coat_thickness;
            zone.z_from = z_min;
            zone.z_to = z_max;
            if (item.HasMember("name") && item["name"].IsString())
            {
                zone.name = item["name"].GetString();
            }
            if (item.HasMember("offset") && item["offset"].IsNumber())
            {
                zone.offset = static_cast<float>(item["offset"].GetDouble());
            }
            if (item.HasMember("z_from") && item["z_from"].IsNumber())
            {
                zone.z_from = item["z_from"].GetDouble();
            }
            if (item.HasMember("z_to") && item["z_to"].IsNumber())
            {
                zone.z_to = item["z_to"].GetDouble();
            }
            if (item.HasMember("color"))
            {
                const rapidjson::Value& color = item["color"];
                if (color.IsString())
                {
                    zone.color = color.GetString();
                }
                else if (color.IsArray() && color.Size() == 3U && color[0].IsNumber() && color[1].IsNumber() &&
                         color[2].IsNumber())
                {
                    // A numeric [r, g, b] array is folded into the literal spelling so both forms resolve
                    // through the same ColoredMesh lookup instead of needing a second code path.
                    zone.color = std::format("{}, {}, {}", color[0].GetDouble(), color[1].GetDouble(),
                                             color[2].GetDouble());
                }
            }
            if (item.HasMember("tolerance") && item["tolerance"].IsNumber())
            {
                zone.tolerance = static_cast<float>(item["tolerance"].GetDouble());
            }
            if (zone.z_to <= zone.z_from || zone.offset < 0.0F)
            {
                continue;  // an inverted band or a negative coat coats nothing
            }
            zones.push_back(std::move(zone));
        }
    }
    if (zones.empty())
    {
        zones.push_back(Zone{std::string("all"), cfg.coat_thickness, z_min, z_max});
    }
    return zones;
}

/**
 * @brief Read the colour source and resolve every coloured zone onto a palette channel.
 *
 * Only a zone that names a colour makes the run load the extra reader, so a colourless run never pays
 * for it. The path falls back to the model itself because an authored .obj/.ply/.glb normally carries both
 * geometry and colours, which is also why the source has to follow the same rotation the slicing model
 * was given - otherwise the slabs would be cut at heights the colours never occupied.
 * @param cfg Run configuration providing color_source_path/model_path.
 * @param zones Parsed zones; their channel fields are filled in.
 * @param align Rotation that put the gun axis onto +Z.
 * @param leveled Whether that rotation was actually applied to the working copy.
 * @param colors Receives the loaded palette; must outlive the zone loop that consumes it.
 */
void BindColorSources(const Cfg& cfg, std::vector<Zone>& zones, const Eigen::Quaternionf& align, bool leveled,
                      ColoredMesh& colors)
{
    const std::string source = !cfg.color_source_path.empty() ? cfg.color_source_path : cfg.model_path;
    if (source.empty())
    {
        throw InvalidArgumentError(
            "COATING zones name a colour but no colour source is set: give color_source_path (or model_path)");
    }
    if (!ColoredMesh::Supports(source))
    {
        throw InvalidArgumentError("the colour source must be " + std::string{ColoredMesh::SupportedFormats()} +
                                   ": " + source);
    }
    if (!colors.Load(source))
    {
        throw IOError("failed to read the colour source: " + source);
    }
    if (!colors.HasColors())
    {
        throw InvalidArgumentError("the colour source carries no colours: " + source);
    }
    if (leveled)
    {
        colors.Rotate(align);
    }
    for (Zone& zone : zones)
    {
        if (zone.color.empty())
        {
            continue;  // a geometric zone inks every channel of its band, exactly as before colours
        }
        zone.channel = colors.ResolveChannel(zone.color, zone.tolerance);
        if (zone.channel == ColoredMesh::kNoChannel)
        {
            throw InvalidArgumentError("zone \"" + zone.name + "\" asks for colour \"" + zone.color +
                                       "\" which the colour source does not contain");
        }
    }
}

/// @brief The largest contour of a cross-section: the silhouette the gun follows.
PolygonD OuterContour(const PolygonsD& polys)
{
    PolygonD best;
    double best_area = -1.0;
    for (const PolygonD& poly : polys)
    {
        const double area = std::abs(Area(Integerization(PolygonsD{poly})));
        if (area > best_area)
        {
            best_area = area;
            best = poly;
        }
    }
    return best;
}

/**
 * @brief Resample one level's silhouette into a rising turn of the gun path.
 *
 * The slicer emits a vertex wherever the mesh happened to have one, so a turn would otherwise carry an
 * arbitrary sample count; the config asks for a per-revolution density instead, and an even spray needs
 * even spacing. Height is ramped across the turn so consecutive levels join into one continuous helix
 * rather than a stack of rings; the topmost level stays flat because there is nothing above to rise to.
 */
void AppendTurn(std::vector<Eigen::Vector3f>& path, const PolygonD& ring, double z_from, double z_to, int samples)
{
    const std::size_t n = ring.size();
    if (n < 3)
    {
        return;
    }
    std::vector<double> cum(n + 1, 0.0);
    for (std::size_t i = 0; i < n; ++i)
    {
        const Point2D& a = ring[i];
        const Point2D& b = ring[(i + 1) % n];
        cum[i + 1] = cum[i] + std::hypot(b.x - a.x, b.y - a.y);
    }
    const double total = cum[n];
    if (total <= 0.0)
    {
        return;
    }
    std::size_t seg = 0;
    for (int s = 0; s < samples; ++s)
    {
        const double travelled = total * static_cast<double>(s) / static_cast<double>(samples);
        while (seg + 1 < n && cum[seg + 1] < travelled)
        {
            ++seg;
        }
        const double seg_len = cum[seg + 1] - cum[seg];
        const double t = seg_len > 0.0 ? (travelled - cum[seg]) / seg_len : 0.0;
        const Point2D& a = ring[seg];
        const Point2D& b = ring[(seg + 1) % n];
        const double along = static_cast<double>(s) / static_cast<double>(samples);
        path.push_back(Eigen::Vector3f(
            static_cast<float>(a.x + (b.x - a.x) * t), static_cast<float>(a.y + (b.y - a.y) * t),
            static_cast<float>(z_from + (z_to - z_from) * along)));
    }
}

CoatingOutput RunPipeline(const Cfg& cfg)
{
    CoatingOutput result;
    const auto start_time = std::chrono::steady_clock::now();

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
                // An already-dropped pool entry is not worth failing a run over.
            }
        }
    };

    try
    {
        // ========== Stage 1: LoadModel ==========
        ReportProgress(cfg, 0, "Loading model...");
        std::shared_ptr<IModel> part;
        std::string part_key;
        if (!cfg.model_name.empty())
        {
            part = GetModel(cfg.model_name);
            part_key = cfg.model_name;
        }
        if (!part && !cfg.model_path.empty())
        {
            // A file-path part goes under a key this run owns: loading it under a published name would
            // either collide or silently shadow whoever published it.
            part = LoadModel(kPartKey, cfg.model_path);
            part_key = kPartKey;
            owned.push_back(kPartKey);
        }
        if (!part)
        {
            throw InvalidArgumentError("COATING needs a part: give model_name (model pool) or model_path (file)");
        }
        ModelInfo info = GetModelInfo(part_key);

        // Planning always stacks levels along Z; an approach axis other than Z rotates a private copy of
        // the mesh instead of adding slicing planes, and the gun path is mapped back afterwards.
        const Eigen::Vector3f axis = AxisVector(cfg.spray_axis);
        const Eigen::Quaternionf align = Eigen::Quaternionf::FromTwoVectors(axis, Eigen::Vector3f::UnitZ());
        const Eigen::Quaternionf inverse = align.inverse();
        std::shared_ptr<IModel> work = part;
        const bool leveled = axis.z() < 0.999F;
        if (leveled)
        {
            const auto [vertices, faces] = GetModelTriangles(part_key);
            auto rotated = std::make_shared<IglModel>(vertices * align.toRotationMatrix().transpose(), faces);
            RemoveModel(kWorkKey);
            work = InsertModel(kWorkKey, std::move(rotated));
            owned.push_back(kWorkKey);
            info = GetModelInfo(kWorkKey);
        }

        const double height = static_cast<double>(info.bbox_max.z()) - static_cast<double>(info.bbox_min.z());
        if (height <= 0.0)
        {
            throw InvalidArgumentError("COATING needs a model with height");
        }
        ReportProgress(cfg, 6, "Model loaded");

        // ========== Stage 2: Zone ==========
        ReportProgress(cfg, 10, "Partitioning zones...");
        std::vector<Zone> zones = ParseZones(cfg, info.bbox_min.z(), info.bbox_max.z());
        result.zone_count = static_cast<int>(zones.size());
        ReportProgress(cfg, 14, "Zones partitioned");

        const bool want_colors =
            std::any_of(zones.begin(), zones.end(), [](const Zone& zone) { return !zone.color.empty(); });
        ColoredMesh colors;
        if (want_colors)
        {
            BindColorSources(cfg, zones, align, leveled, colors);
        }

        const float pitch = cfg.spray_pitch > 0.0F ? cfg.spray_pitch : 4.0F;
        const float standoff = cfg.spray_standoff > 0.0F ? cfg.spray_standoff : 0.0F;
        const int samples = std::max(3, cfg.samples_per_turn);
        const int total = std::max(1, static_cast<int>(std::ceil(height / pitch)));
        const bool want_masks = cfg.export_mask_images != 0 || cfg.mode == static_cast<int>(HSBA_COAT_INKJET_MASK);

        const auto topo = BuildSliceTopology(*work);
        std::vector<PolygonsD> level_contours(static_cast<std::size_t>(total));
        std::vector<double> level_z(static_cast<std::size_t>(total), 0.0);
        std::atomic<bool> cancelled{false};

        ReportProgress(cfg, 18, "Slicing coating levels...");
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
                const double z = static_cast<double>(info.bbox_min.z()) + static_cast<double>(i) * pitch + 0.5 * pitch;
                level_z[slot] = std::min(z, static_cast<double>(info.bbox_max.z()));
                level_contours[slot] = SliceLayer(*topo, static_cast<float>(level_z[slot]));
            },
            [&](int done)
            {
                ReportProgress(cfg, 18 + (done * 12) / total, "Slicing coating levels");
            });
        if (cancelled.load())
        {
            throw CancelledError("pipeline cancelled");
        }
        cfg.CheckCancel();
        ReportProgress(cfg, 30, "Slicing complete");

        // ========== Stage 3: Spray ==========
        ReportProgress(cfg, 32, "Generating spray path...");
        CoatingProgram program;
        program.brand = cfg.robot_brand.empty() ? "ABB" : cfg.robot_brand;
        std::vector<PolygonsD> masks(static_cast<std::size_t>(total));
        std::vector<PolygonsD> plated(static_cast<std::size_t>(total));
        // One extra mask stack per colour channel, in palette order. The parent stack keeps holding the
        // whole inked area of every zone, so a single-head driver reads exactly what it read before
        // colours existed and the per-channel directories are a purely additive deliverable.
        std::vector<CoatingMaskChannel> channel_masks;
        std::vector<int> channel_palette;
        const auto channelSlot =
            [&](int palette) -> std::size_t
            {
                const auto it = std::find(channel_palette.begin(), channel_palette.end(), palette);
                if (it != channel_palette.end())
                {
                    return static_cast<std::size_t>(std::distance(channel_palette.begin(), it));
                }
                const ColorChannel& entry = colors.Channels()[static_cast<std::size_t>(palette)];
                CoatingMaskChannel channel;
                channel.name = entry.name;
                channel.r = entry.rgb.x();
                channel.g = entry.rgb.y();
                channel.b = entry.rgb.z();
                channel.levels.resize(static_cast<std::size_t>(total));
                channel_palette.push_back(palette);
                channel_masks.push_back(std::move(channel));
                return channel_masks.size() - 1;
            };
        double coat_volume = 0.0;
        for (const Zone& zone : zones)
        {
            const double thickness = zone.offset > 0.0F ? zone.offset : cfg.coat_thickness;
            std::vector<PolygonD> turns;
            std::vector<double> zs;
            for (int i = 0; i < total; ++i)
            {
                const std::size_t slot = static_cast<std::size_t>(i);
                const double z = level_z[slot];
                if (z < zone.z_from || z > zone.z_to || level_contours[slot].empty())
                {
                    continue;
                }
                const Polygons part_int = Integerization(level_contours[slot]);
                const Polygons coat = thickness > 0.0 ? Offset(part_int, MmToUnits(thickness)) : part_int;
                if (coat.empty())
                {
                    continue;
                }
                coat_volume += (std::abs(Area(coat)) - std::abs(Area(part_int))) /
                               (integerization * integerization) * pitch;
                plated[slot] = Union(plated[slot], UnIntegerization(coat));

                // The nozzle rides standoff further out than the surface it lays down on; a standoff of 0
                // sprays along the coated envelope itself.
                Polygons gun = standoff > 0.0 ? Offset(coat, MmToUnits(standoff)) : coat;
                if (gun.empty())
                {
                    gun = coat;
                }
                turns.push_back(OuterContour(UnIntegerization(gun)));
                zs.push_back(z);
                masks[slot] = Union(masks[slot], UnIntegerization(part_int));

                if (want_masks && zone.channel != ColoredMesh::kNoChannel)
                {
                    // The authored colour covers part of the level's cross-section; intersecting the slab
                    // footprint with the zone's own contour keeps an ink channel inside its zone band.
                    const double slab_lo = z - 0.5 * pitch;
                    const double slab_hi = z + 0.5 * pitch;
                    const PolygonsD footprint = colors.ChannelSlabFootprint(zone.channel, slab_lo, slab_hi);
                    const bool vertical_only =
                        footprint.empty() && colors.ChannelCrossesSlab(zone.channel, slab_lo, slab_hi);
                    if (!footprint.empty() || vertical_only)
                    {
                        const Polygons ink =
                            vertical_only ? part_int : Intersection(part_int, Integerization(footprint));
                        if (!ink.empty())
                        {
                            const std::size_t c = channelSlot(zone.channel);
                            channel_masks[c].levels[slot] =
                                Union(channel_masks[c].levels[slot], UnIntegerization(ink));
                        }
                    }
                }
            }

            std::vector<Eigen::Vector3f> pass;
            pass.reserve(turns.size() * static_cast<std::size_t>(samples));
            for (std::size_t i = 0; i < turns.size(); ++i)
            {
                const double z_next = i + 1 < zs.size() ? zs[i + 1] : zs[i];
                AppendTurn(pass, turns[i], zs[i], z_next, samples);
            }
            if (pass.size() >= 2)
            {
                if (leveled)
                {
                    for (Eigen::Vector3f& pt : pass)
                    {
                        pt = inverse * pt;
                    }
                }
                program.paths.push_back(std::move(pass));
            }
            cfg.CheckCancel();
        }
        result.coat_volume = static_cast<float>(coat_volume);
        ReportProgress(cfg, 60, "Spray path generated");

        if (program.paths.empty())
        {
            throw IOError("no spray pass could be built: the zones cover no cross-section of the part");
        }

        // ========== Stage 4: Preview capture ==========
        if (cfg.capture_geometry)
        {
            result.geometry.zs = level_z;
            for (int i = 0; i < total; ++i)
            {
                const std::size_t slot = static_cast<std::size_t>(i);
                // Plating grows the part, so its preview shows the envelope; the other modes show the
                // part and put the coated area into the fill slot.
                result.geometry.outlines.push_back(cfg.mode == static_cast<int>(HSBA_COAT_PLATING)
                                                       ? plated[slot]
                                                       : level_contours[slot]);
                result.geometry.fills.push_back(masks[slot]);
            }
            // The gun tracks one continuous rise per zone, which is what a cell operator wants to see
            // over the contours; the contours alone would read as a stack of disconnected rings.
            for (const std::vector<Eigen::Vector3f>& pass : program.paths)
            {
                for (const Eigen::Vector3f& pt : pass)
                {
                    result.geometry.path_xyz.push_back(static_cast<double>(pt.x()));
                    result.geometry.path_xyz.push_back(static_cast<double>(pt.y()));
                    result.geometry.path_xyz.push_back(static_cast<double>(pt.z()));
                }
            }
            result.geometry.valid = true;
        }
        cfg.CheckCancel();

        // ========== Stage 5: Export ==========
        std::string output_path = cfg.output_path;
        if (output_path.empty())
        {
            output_path = (cfg.model_name.empty() ? std::string("coating") : cfg.model_name) + "_coating.txt";
        }
        ReportProgress(cfg, 70, "Exporting robot program...");
        std::string export_error;
        if (!SaveCoatingProgram(program, output_path, cfg.export_lua_script, &export_error))
        {
            throw IOError("failed to write the spray program: " + export_error);
        }
        result.export_path = output_path;
        result.total_layers = total;

        if (want_masks)
        {
            ReportProgress(cfg, 82, "Exporting mask images...");
            const std::filesystem::path out = utf8_to_path(output_path);
            const std::string mask_dir = (out.parent_path() / (out.stem().string() + "_masks")).string();
            std::vector<float> zs;
            zs.reserve(level_z.size());
            for (const double z : level_z)
            {
                zs.push_back(static_cast<float>(z));
            }
            int written = 0;
            if (!WriteCoatingMasks(masks, zs, mask_dir, 0.0, &written, &export_error))
            {
                // The program is already on disk, so its path stays in the output; a requested mask set
                // that could not be written is still a failed run rather than a silent half-delivery.
                throw IOError("failed to write the zone masks: " + export_error);
            }
            result.mask_dir = mask_dir;
            if (!channel_masks.empty())
            {
                int channel_written = 0;
                if (!WriteCoatingChannelMasks(channel_masks, zs, mask_dir, 0.0, &channel_written, &export_error))
                {
                    throw IOError("failed to write the colour channel masks: " + export_error);
                }
                result.color_channel_count = static_cast<int>(channel_masks.size());
            }
            ReportProgress(cfg, 95, "Masks exported");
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

CoatingOutput RunCoating(const HsBaCoatingPipelineConfig_t& cfg, const Hooks& hooks)
{
    return RunPipeline(BuildCfg(cfg, hooks));
}

}  // namespace HsBa::Slicer::Kernel
