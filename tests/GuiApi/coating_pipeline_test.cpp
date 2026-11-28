/** @file coating_pipeline_test.cpp
 * @brief Coating post-processing through the C ABI: defaults, zones, the robot program, the mask
 * images, the colour channels (.obj and, when cgltf is available, .glb), the plating budget and the
 * preview snapshot.
 *
 * The part is an ASCII STL cube the test writes itself, two zones deep: a bottom band and a top band
 * with different thicknesses. That is the minimum input that can tell the zone partitioner's answers
 * apart, because a single whole-part zone and a broken table both collapse into "coat everything".
 * @author HsBa
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#define BOOST_TEST_MODULE GuiApiCoatingPipelineTest
#include <boost/test/included/unit_test.hpp>

#include "DllHsBaSlicer/coating_pipeline.h"
#include "DllHsBaSlicer/geometry_export.h"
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

/// @brief Two materials, one per half of the box; the coating zones name them by material name.
const char* const kBoxMtl =
    "newmtl red\nKd 0.90 0.10 0.10\n"
    "newmtl blue\nKd 0.10 0.10 0.90\n";

/**
 * @brief The same closed box as an authored, coloured .obj: lower shell red, upper shell blue.
 * @param mtlName Name the .mtl is stored under next to the .obj (readOBJ ignores mtllib, so the colour
 *        reader resolves it itself and the test has to keep the two file names in step).
 */
std::string ColorBoxObj(const std::string& mtlName)
{
    return "mtllib " + mtlName + "\n"
           "v 0 0 0\nv 6 0 0\nv 6 6 0\nv 0 6 0\n"
           "v 0 0 3\nv 6 0 3\nv 6 6 3\nv 0 6 3\n"
           "v 0 0 6\nv 6 0 6\nv 6 6 6\nv 0 6 6\n"
           "usemtl red\n"
           "f 1 4 3 2\n"
           "f 1 2 6 5\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n"
           "usemtl blue\n"
           "f 9 10 11 12\n"
           "f 5 6 10 9\nf 6 7 11 10\nf 7 8 12 11\nf 8 5 9 12\n";
}

#ifdef USE_GLTF
// The .glb fixtures below are only reachable through the optional glTF reader, so a build without
// cgltf must not even carry the byte level helpers around.
/// @brief 小端写入一个 float32（glTF 的二进制块固定小端）。
void PutGltfFloat(std::string& out, float value)
{
    char raw[sizeof(value)];
    std::memcpy(raw, &value, sizeof(raw));
    out.append(raw, sizeof(raw));
}

/// @brief 小端写入一个无符号整数（容器头、块长度和索引都是）。
template <typename T>
void PutGltfUint(std::string& out, T value)
{
    for (std::size_t i = 0; i < sizeof(T); ++i)
    {
        out.push_back(static_cast<char>((static_cast<std::uint64_t>(value) >> (8 * i)) & 0xFFU));
    }
}

/**
 * @brief 组装一个 .glb 容器：12 字节头 + JSON 块（空格补齐）+ BIN 块（0 补齐）。
 * @param json 描述文本，长度不必 4 对齐。
 * @param bin 缓冲区 0 的内容（没有 uri 的缓冲区即指向这个块）。
 */
std::string GlbContainer(const std::string& json, const std::string& bin)
{
    const std::string jsonPad((4U - json.size() % 4U) % 4U, ' ');
    const std::string binPad((4U - bin.size() % 4U) % 4U, '\0');
    std::string out;
    PutGltfUint<std::uint32_t>(out, 0x46546C67U);  // "glTF"
    PutGltfUint<std::uint32_t>(out, 2U);           // version
    PutGltfUint<std::uint32_t>(out, static_cast<std::uint32_t>(12U + 8U + json.size() + jsonPad.size() + 8U +
                                                                          bin.size() + binPad.size()));
    PutGltfUint<std::uint32_t>(out, static_cast<std::uint32_t>(json.size() + jsonPad.size()));
    PutGltfUint<std::uint32_t>(out, 0x4E4F534AU);  // "JSON"
    out += json + jsonPad;
    PutGltfUint<std::uint32_t>(out, static_cast<std::uint32_t>(bin.size() + binPad.size()));
    PutGltfUint<std::uint32_t>(out, 0x004E4942U);  // "BIN\0"
    out += bin + binPad;
    return out;
}

/**
 * @brief The ColorBoxObj box again, this time as an authored .glb: lower shell red, upper shell blue.
 *
 * glTF is y-up while the machine coats along +Z, so the box is stood on the glTF x/z plane and grows
 * along +Y, which the colour reader turns back into the machine heights the zones are written in.
 * Both shells share one vertex accessor and differ only in material, the way an exporter writes a two
 * ink part.
 */
std::string ColorBoxGlb()
{
    static const float verts[12][3] = {
        {0.0F, 0.0F, 0.0F}, {6.0F, 0.0F, 0.0F}, {6.0F, 0.0F, -6.0F}, {0.0F, 0.0F, -6.0F},
        {0.0F, 3.0F, 0.0F}, {6.0F, 3.0F, 0.0F}, {6.0F, 3.0F, -6.0F}, {0.0F, 3.0F, -6.0F},
        {0.0F, 6.0F, 0.0F}, {6.0F, 6.0F, 0.0F}, {6.0F, 6.0F, -6.0F}, {0.0F, 6.0F, -6.0F},
    };
    static const std::uint16_t lower[] = {
        0, 3, 2, 0, 2, 1, 0, 1, 5, 0, 5, 4, 1, 2, 6, 1, 6, 5, 2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7,
    };
    static const std::uint16_t upper[] = {
        8, 9, 10, 8, 10, 11, 4, 5, 9, 4, 9, 8, 5, 6, 10, 5, 10, 9, 6, 7, 11, 6, 11, 10, 7, 4, 8, 7, 8, 11,
    };
    const std::size_t lowerCount = sizeof(lower) / sizeof(lower[0]);
    const std::size_t upperCount = sizeof(upper) / sizeof(upper[0]);

    std::string bin;
    for (const std::uint16_t index : lower)
    {
        PutGltfUint(bin, index);
    }
    const std::size_t lowerBytes = bin.size();
    for (const std::uint16_t index : upper)
    {
        PutGltfUint(bin, index);
    }
    const std::size_t indexBytes = bin.size();
    for (const auto& v : verts)
    {
        PutGltfFloat(bin, v[0]);
        PutGltfFloat(bin, v[1]);
        PutGltfFloat(bin, v[2]);
    }

    const std::string json = std::format(
        R"({{
  "asset": {{"version": "2.0"}},
  "scene": 0,
  "scenes": [{{"nodes": [0]}}],
  "nodes": [{{"mesh": 0}}],
  "meshes": [{{"primitives": [{{"attributes": {{"POSITION": 2}}, "indices": 0, "material": 0, "mode": 4}},
                             {{"attributes": {{"POSITION": 2}}, "indices": 1, "material": 1, "mode": 4}}]}}],
  "materials": [{{"name": "red", "pbrMetallicRoughness": {{"baseColorFactor": [0.9, 0.1, 0.1, 1.0]}}}},
                {{"name": "blue", "pbrMetallicRoughness": {{"baseColorFactor": [0.1, 0.1, 0.9, 1.0]}}}}],
  "buffers": [{{"byteLength": {}}}],
  "bufferViews": [{{"buffer": 0, "byteOffset": 0, "byteLength": {}}},
                  {{"buffer": 0, "byteOffset": {}, "byteLength": {}}},
                  {{"buffer": 0, "byteOffset": {}, "byteLength": {}}}],
  "accessors": [{{"bufferView": 0, "componentType": 5123, "count": {}, "type": "SCALAR"}},
                {{"bufferView": 1, "componentType": 5123, "count": {}, "type": "SCALAR"}},
                {{"bufferView": 2, "componentType": 5126, "count": 12, "type": "VEC3",
                 "min": [0.0, 0.0, -6.0], "max": [6.0, 6.0, 0.0]}}]
}})",
        bin.size(), lowerBytes, lowerBytes, lowerBytes, indexBytes, bin.size() - indexBytes, lowerCount,
        upperCount);
    return GlbContainer(json, bin);
}
#endif  // USE_GLTF

/** @brief Whole text of a small file; empty when it is not there. */
std::string ReadTextFile(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

/** @brief PNG count of one directory, missing input included (0). */
int ImageCountIn(const std::filesystem::path& dir)
{
    std::error_code ignored;
    int images = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ignored))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".png")
        {
            ++images;
        }
    }
    return images;
}

/** @brief Names of the per-channel sub-directories of a mask set. */
std::vector<std::string> ChannelDirNames(const std::string& mask_dir)
{
    std::vector<std::string> names;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(mask_dir, ignored))
    {
        if (!entry.is_directory())
        {
            continue;
        }
        const std::string name = entry.path().filename().string();
        if (name.starts_with("ch"))
        {
            names.push_back(name);
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

/** @brief One temp file owned by the case; a missing extension means the pipeline writes it. */
class TempFile
{
public:
    TempFile(const char* tag, const char* extension, const std::string& text)
        : path_(std::filesystem::temp_directory_path() / (std::string("hsba_coating_") + tag + extension)),
          text_(path_.string())
    {
        std::ofstream output(path_, std::ios::binary);
        output << text;
    }
    TempFile(const char* tag, const char* extension)
        : path_(std::filesystem::temp_directory_path() / (std::string("hsba_coating_") + tag + extension)),
          text_(path_.string())
    {
    }
    ~TempFile()
    {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
        std::filesystem::remove_all(path_.parent_path() / (path_.stem().string() + "_masks"), ignored);
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    /// @brief Path text kept alive with the file: a config field points at it across the run.
    const std::string& string() const { return text_; }
    std::string mask_dir() const { return (path_.parent_path() / (path_.stem().string() + "_masks")).string(); }
    bool exists() const { return std::filesystem::exists(path_); }
    std::size_t size() const { return std::filesystem::file_size(path_); }
    std::string text() const
    {
        std::ifstream input(path_, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    }
    int mask_count() const
    {
        const std::filesystem::path dir = path_.parent_path() / (path_.stem().string() + "_masks");
        std::error_code ignored;
        int images = 0;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ignored))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".png")
            {
                ++images;
            }
        }
        return images;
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
    int classified = 0;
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
    int zones = 0;
    long long geometry = 0;
    std::string message;
};

/**
 * @brief Completion hook of the async entry: it only reads the snapshot.
 *
 * The job owns the struct and its strings and releases them when this returns, so calling
 * HsBaFreeCoatingPipelineResult here would free the same buffers twice.
 */
void NoteCoatingResult(HsBaCoatingPipelineResult_t result, void* user_data)
{
    auto* watch = static_cast<AsyncWatch*>(user_data);
    watch->success = result.success;
    watch->layers = result.total_layers;
    watch->zones = result.zone_count;
    watch->geometry = result.geometry_id;
    watch->message = result.error_message ? result.error_message : "";
    watch->fired.store(1, std::memory_order_release);
}

/** @brief A coating config pointed at @p part and writing to @p output, with two zones. */
HsBaCoatingPipelineConfig_t BoxConfig(const TempFile& part, const TempFile& output)
{
    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();
    cfg.model_path = part.string().c_str();
    cfg.output_path = output.string().c_str();
    cfg.spray_pitch = 1.0F;
    cfg.spray_standoff = 2.0F;
    cfg.samples_per_turn = 16;
    static const char* kZones =
        "[{\"name\":\"lower\",\"offset\":0.10,\"z_from\":0,\"z_to\":3},"
        "{\"name\":\"upper\",\"offset\":0.30,\"z_from\":3,\"z_to\":6}]";
    cfg.zones_json = kZones;
    return cfg;
}
}  // namespace

BOOST_AUTO_TEST_SUITE(coating_pipeline)

// The defaults double as the REST "default-config" answer, so every documented number is checked and
// not merely the fact that the struct came back filled.
BOOST_AUTO_TEST_CASE(default_config_carries_the_documented_budget)
{
    const HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();
    BOOST_CHECK_EQUAL(cfg.struct_size, static_cast<unsigned>(sizeof(cfg)));
    BOOST_CHECK_EQUAL(static_cast<int>(cfg.mode), static_cast<int>(HSBA_COAT_PAINT));
    BOOST_CHECK_EQUAL(cfg.coat_thickness, 0.02F);
    BOOST_CHECK_EQUAL(cfg.spray_pitch, 4.0F);
    BOOST_CHECK_EQUAL(cfg.spray_standoff, 20.0F);
    BOOST_CHECK_EQUAL(static_cast<int>(cfg.spray_axis), static_cast<int>(HSBA_MACHINE_AXIS_Z));
    BOOST_CHECK_EQUAL(cfg.samples_per_turn, 64);
    BOOST_CHECK_EQUAL(cfg.export_mask_images, 1);
    BOOST_CHECK(cfg.model_name == nullptr);
    BOOST_CHECK(cfg.model_path == nullptr);
    BOOST_CHECK(cfg.zones_json == nullptr);
    BOOST_CHECK(cfg.color_source_path == nullptr);
    BOOST_CHECK(cfg.robot_brand == nullptr);
    BOOST_CHECK(cfg.output_path == nullptr);
    BOOST_CHECK(cfg.export_lua_script == nullptr);
    BOOST_CHECK_EQUAL(cfg.capture_geometry, 0);
    BOOST_CHECK(cfg.cancel_flag == nullptr);
}

// No part and no path is the caller's mistake and has to be reported as one, naming the missing half.
BOOST_AUTO_TEST_CASE(a_run_without_any_input_reports_why)
{
    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();
    cfg.export_mask_images = 0;
    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    BOOST_CHECK_NE(std::string(result.error_message).find("part"), std::string::npos);
    BOOST_CHECK(result.output_path == nullptr);
    BOOST_CHECK(result.mask_dir == nullptr);
    BOOST_CHECK_EQUAL(result.zone_count, 0);
    BOOST_CHECK_EQUAL(result.geometry_id, 0);
    HsBaFreeCoatingPipelineResult(&result);
    BOOST_CHECK(result.error_message == nullptr);
    HsBaFreeCoatingPipelineResult(&result);

    HsBaCoatingPipelineResult_t null_run = HsBaRunCoatingPipeline(nullptr, nullptr, nullptr);
    BOOST_CHECK_EQUAL(null_run.success, 0);
    BOOST_REQUIRE(null_run.error_message != nullptr);
    BOOST_CHECK_NE(std::string(null_run.error_message).find("configuration"), std::string::npos);
    HsBaFreeCoatingPipelineResult(&null_run);
}

// Two zones that both cross the part must both survive, and the deliverables are the program plus
// one mask image per coated level: the head driver consumes the images, not the text.
BOOST_AUTO_TEST_CASE(paint_mode_writes_a_program_and_one_mask_per_level)
{
    const TempFile part("part", ".stl", MakeBoxStl());
    TempFile output("paint", ".txt");
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.mode = HSBA_COAT_PAINT;
    cfg.export_mask_images = 1;
    cfg.capture_geometry = 1;

    StageLog log;
    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, LogStage, &log);
    BOOST_CHECK_MESSAGE(result.success == 1,
                        "coating run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_CHECK_EQUAL(result.zone_count, 2);
    BOOST_CHECK_GT(result.total_layers, 0);
    BOOST_CHECK(result.coat_volume > 0.0F);
    BOOST_REQUIRE(result.output_path != nullptr);
    BOOST_CHECK_EQUAL(std::string(result.output_path), output.string());
    BOOST_CHECK(output.exists());
    BOOST_CHECK(output.size() > 0u);

    // The default brand is ABB, which is what the WAAM export falls back to as well.
    const std::string program = output.text();
    BOOST_CHECK_NE(program.find("MODULE mainModule"), std::string::npos);
    BOOST_CHECK_NE(program.find("PROC main()"), std::string::npos);
    BOOST_CHECK_NE(program.find("MOVEL"), std::string::npos);

    // Masks land in a sibling directory named after the program. The level count includes the plane
    // that lands on the part's cap and therefore has nothing to coat, so the image set can be one
    // short of it - but a level that is coated has to have exactly one file.
    BOOST_REQUIRE(result.mask_dir != nullptr);
    BOOST_CHECK_EQUAL(std::string(result.mask_dir), output.mask_dir());
    BOOST_CHECK(std::filesystem::exists(result.mask_dir));
    const int images = output.mask_count();
    BOOST_CHECK_GT(images, 0);
    BOOST_CHECK_LE(images, result.total_layers);
    BOOST_CHECK_GE(images, result.total_layers - 1);

    // Every stage word the run used is one a GUI can classify, and the sweep reaches 100%.
    BOOST_CHECK_EQUAL(log.classified, static_cast<int>(log.stages.size()));
    BOOST_CHECK_EQUAL(log.percents.front(), 0);
    BOOST_CHECK_EQUAL(log.percents.back(), 100);
    for (const char* stage : {"Partitioning zones...", "Zones partitioned", "Slicing coating levels...",
                              "Slicing complete", "Generating spray path...", "Spray path generated",
                              "Exporting robot program...", "Exporting mask images...", "Masks exported",
                              "Pipeline complete"})
    {
        BOOST_CHECK_MESSAGE(std::find(log.stages.begin(), log.stages.end(), stage) != log.stages.end(),
                            "coating never reported '" << stage << "'");
    }

    // Outlines carry the part silhouette, fills the coated area, and the gun track rides along.
    BOOST_REQUIRE_GT(result.geometry_id, 0);
    BOOST_CHECK_EQUAL(HsBaGeometryLayerCount(result.geometry_id), result.total_layers);
    HsBaLayerGeometry_t geom{};
    BOOST_REQUIRE_EQUAL(HsBaGetLayerGeometry(result.geometry_id, 0, &geom), 1);
    BOOST_CHECK_GT(geom.outline_count, 0);
    BOOST_CHECK_GT(geom.fill_count, 0);
    HsBaFreeLayerGeometry(&geom);
    BOOST_CHECK_GT(HsBaGeometryPathPointCount(result.geometry_id), 0);
    HsBaReleaseGeometrySnapshot(result.geometry_id);

    HsBaFreeCoatingPipelineResult(&result);
}

// Turning masks off has to turn the directory off too: a host that asked for one file must not find
// an unrequested image set beside it.
BOOST_AUTO_TEST_CASE(masks_are_opt_out)
{
    const TempFile part("part2", ".stl", MakeBoxStl());
    TempFile output("nomasks", ".txt");
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.export_mask_images = 0;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_REQUIRE_MESSAGE(result.success == 1,
                          "mask-less run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_CHECK(result.mask_dir == nullptr);
    BOOST_CHECK(!std::filesystem::exists(output.mask_dir()));
    BOOST_CHECK(result.output_path != nullptr);
    HsBaFreeCoatingPipelineResult(&result);
}

// A different controller language is a different program: the brand only selects the post-processor,
// so the geometry must stay while the text does not.
BOOST_AUTO_TEST_CASE(robot_brand_selects_the_language)
{
    const TempFile part("part3", ".stl", MakeBoxStl());
    TempFile abb_out("abb", ".txt");
    TempFile kuka_out("kuka", ".txt");

    HsBaCoatingPipelineConfig_t abb = BoxConfig(part, abb_out);
    abb.robot_brand = "ABB";
    abb.export_mask_images = 0;
    HsBaCoatingPipelineResult_t abb_result = HsBaRunCoatingPipeline(&abb, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(abb_result.success == 1,
                        "ABB run failed: " << (abb_result.error_message ? abb_result.error_message : ""));

    HsBaCoatingPipelineConfig_t kuka = BoxConfig(part, kuka_out);
    kuka.robot_brand = "kuka";  // the brand is matched case-insensitively
    kuka.export_mask_images = 0;
    HsBaCoatingPipelineResult_t kuka_result = HsBaRunCoatingPipeline(&kuka, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(kuka_result.success == 1,
                        "KUKA run failed: " << (kuka_result.error_message ? kuka_result.error_message : ""));

    BOOST_CHECK_EQUAL(abb_result.total_layers, kuka_result.total_layers);
    const std::string abb_text = abb_out.text();
    const std::string kuka_text = kuka_out.text();
    BOOST_CHECK(abb_text != kuka_text);
    BOOST_CHECK_NE(abb_text.find("MODULE mainModule"), std::string::npos);
    BOOST_CHECK_NE(kuka_text.find("DEF main()"), std::string::npos);
    BOOST_CHECK_EQUAL(kuka_text.find("MODULE mainModule"), std::string::npos);
    HsBaFreeCoatingPipelineResult(&abb_result);
    HsBaFreeCoatingPipelineResult(&kuka_result);
}

// Plating is a grown shell rather than a spray pass, so its budget is the added material: a thicker
// declared coat has to cost more, which is the only number the caller can check against a bath.
BOOST_AUTO_TEST_CASE(plating_mode_budgets_more_for_a_thicker_coat)
{
    const TempFile part("part4", ".stl", MakeBoxStl());
    TempFile thin("plate-thin", ".txt");
    TempFile thick("plate-thick", ".txt");

    HsBaCoatingPipelineConfig_t thin_cfg = BoxConfig(part, thin);
    thin_cfg.mode = HSBA_COAT_PLATING;
    // The shared table pins an offset per zone, which would shadow the declared film; dropping it
    // leaves coat_thickness as the single budget the whole part is plated with.
    thin_cfg.zones_json = nullptr;
    thin_cfg.coat_thickness = 0.05F;
    thin_cfg.export_mask_images = 0;
    HsBaCoatingPipelineResult_t thin_result = HsBaRunCoatingPipeline(&thin_cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(thin_result.success == 1,
                        "thin plating failed: " << (thin_result.error_message ? thin_result.error_message : ""));

    HsBaCoatingPipelineConfig_t thick_cfg = BoxConfig(part, thick);
    thick_cfg.mode = HSBA_COAT_PLATING;
    thick_cfg.zones_json = nullptr;
    thick_cfg.coat_thickness = 0.50F;  // ten times the film
    thick_cfg.export_mask_images = 0;
    HsBaCoatingPipelineResult_t thick_result = HsBaRunCoatingPipeline(&thick_cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(thick_result.success == 1,
                        "thick plating failed: " << (thick_result.error_message ? thick_result.error_message : ""));

    BOOST_CHECK(thin_result.coat_volume > 0.0F);
    BOOST_CHECK(thick_result.coat_volume > thin_result.coat_volume);
    // The float budget is a geometric estimate, so a ratio is asserted rather than a value: ten times
    // the film over the same silhouette cannot come out thinner, and 1.5x already proves monotonicity.
    BOOST_CHECK(thick_result.coat_volume > 1.5F * thin_result.coat_volume);

    HsBaFreeCoatingPipelineResult(&thin_result);
    HsBaFreeCoatingPipelineResult(&thick_result);
}

// A hand-edited table is the normal case, not the exceptional one: an entry with an inverted band or
// a negative film coats nothing and must drop out silently, while a document that is not an array at
// all is a caller bug and must be named.
BOOST_AUTO_TEST_CASE(zone_table_entries_are_filtered_or_rejected)
{
    const TempFile part("part5", ".stl", MakeBoxStl());

    // One usable zone plus one inverted and one negative: the partitioner keeps the first.
    TempFile kept("zones-kept", ".txt");
    HsBaCoatingPipelineConfig_t kept_cfg = BoxConfig(part, kept);
    static const char* kMixed =
        "[{\"name\":\"ok\",\"offset\":0.10,\"z_from\":0,\"z_to\":6},"
        "{\"name\":\"inverted\",\"offset\":0.10,\"z_from\":5,\"z_to\":1},"
        "{\"name\":\"negative\",\"offset\":-0.5,\"z_from\":0,\"z_to\":6}]";
    kept_cfg.zones_json = kMixed;
    kept_cfg.export_mask_images = 0;
    HsBaCoatingPipelineResult_t kept_result = HsBaRunCoatingPipeline(&kept_cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(kept_result.success == 1,
                        "mixed-zone run failed: " << (kept_result.error_message ? kept_result.error_message : ""));
    BOOST_CHECK_EQUAL(kept_result.zone_count, 1);
    HsBaFreeCoatingPipelineResult(&kept_result);

    // Zones that miss the part entirely produce no pass at all, which is a failure with a reason and
    // not a success that quietly writes an empty program.
    TempFile miss("zones-miss", ".txt");
    HsBaCoatingPipelineConfig_t miss_cfg = BoxConfig(part, miss);
    miss_cfg.zones_json = "[{\"name\":\"above\",\"offset\":0.10,\"z_from\":50,\"z_to\":60}]";
    miss_cfg.export_mask_images = 0;
    HsBaCoatingPipelineResult_t miss_result = HsBaRunCoatingPipeline(&miss_cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(miss_result.success, 0);
    BOOST_REQUIRE(miss_result.error_message != nullptr);
    BOOST_TEST_MESSAGE("off-part zones reported: " << miss_result.error_message);
    BOOST_CHECK(miss_result.output_path == nullptr);
    BOOST_CHECK(!miss.exists());
    HsBaFreeCoatingPipelineResult(&miss_result);

    // Not an array: rejected before any geometry is touched.
    TempFile bad("zones-bad", ".txt");
    HsBaCoatingPipelineConfig_t bad_cfg = BoxConfig(part, bad);
    bad_cfg.zones_json = "{\"name\":\"not an array\"}";
    HsBaCoatingPipelineResult_t bad_result = HsBaRunCoatingPipeline(&bad_cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(bad_result.success, 0);
    BOOST_REQUIRE(bad_result.error_message != nullptr);
    BOOST_CHECK_NE(std::string(bad_result.error_message).find("zones_json"), std::string::npos);
    HsBaFreeCoatingPipelineResult(&bad_result);
}

// The export override follows the SLA/SLS convention: a script file that defines export_coating() and
// returns the program text. A run that points at a script cannot write the built-in dialect instead.
BOOST_AUTO_TEST_CASE(export_script_overrides_the_program_text)
{
    const TempFile part("part6", ".stl", MakeBoxStl());
    static const char* kScript =
        "function export_coating()\n"
        "    local buf = {\"' custom coating program from export_coating()\\n\"}\n"
        "    for i, pt in ipairs(points) do\n"
        "        local p = pt[\"end\"]\n"
        "        buf[#buf + 1] = string.format(\"PT %.3f %.3f %.3f V%.1f %s\\n\", p.x, p.y, p.z, pt.velocity, pt.type)\n"
        "    end\n"
        "    return table.concat(buf)\n"
        "end\n"
        "return export_coating()\n";
    const TempFile script("export", ".lua", kScript);
    TempFile output("scripted", ".txt");
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.export_lua_script = script.string().c_str();
    cfg.export_mask_images = 0;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(result.success == 1,
                        "scripted run failed: " << (result.error_message ? result.error_message : ""));
    if (result.success == 1)
    {
        const std::string program = output.text();
        BOOST_CHECK_NE(program.find("custom coating program"), std::string::npos);
        BOOST_CHECK_NE(program.find("PT "), std::string::npos);
        BOOST_CHECK_EQUAL(program.find("MODULE mainModule"), std::string::npos);
    }
    HsBaFreeCoatingPipelineResult(&result);
}

// Cooperative cancellation: the flag is honoured inside the level sweep, the error keeps the
// "Cancelled" prefix the ABI relies on, and nothing is left on disk.
BOOST_AUTO_TEST_CASE(cancel_flag_stops_the_run_before_it_writes)
{
    const TempFile part("part7", ".stl", MakeBoxStl());
    TempFile output("cancelled", ".txt");
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    const std::atomic<bool> cancel{true};
    cfg.cancel_flag = &cancel;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    BOOST_CHECK_EQUAL(std::string(result.error_message).compare(0, 9, "Cancelled"), 0);
    BOOST_CHECK(result.output_path == nullptr);
    BOOST_CHECK(result.mask_dir == nullptr);
    BOOST_CHECK_EQUAL(result.geometry_id, 0);
    BOOST_CHECK(!output.exists());
    HsBaFreeCoatingPipelineResult(&result);
}

// An approach axis other than Z rotates a private copy instead of adding slicing planes, so the part
// still comes out coated on every level - and the budget has to stay in the same ballpark.
BOOST_AUTO_TEST_CASE(a_side_axis_still_coats_the_whole_part)
{
    const TempFile part("part8", ".stl", MakeBoxStl());
    TempFile z_out("axis-z", ".txt");
    TempFile x_out("axis-x", ".txt");

    HsBaCoatingPipelineConfig_t z_cfg = BoxConfig(part, z_out);
    z_cfg.export_mask_images = 0;
    HsBaCoatingPipelineResult_t z_result = HsBaRunCoatingPipeline(&z_cfg, nullptr, nullptr);
    BOOST_REQUIRE_MESSAGE(z_result.success == 1, "Z-axis run failed");

    HsBaCoatingPipelineConfig_t x_cfg = BoxConfig(part, x_out);
    x_cfg.spray_axis = HSBA_MACHINE_AXIS_X;
    x_cfg.export_mask_images = 0;
    HsBaCoatingPipelineResult_t x_result = HsBaRunCoatingPipeline(&x_cfg, nullptr, nullptr);
    BOOST_REQUIRE_MESSAGE(x_result.success == 1,
                          "X-axis run failed: " << (x_result.error_message ? x_result.error_message : ""));

    // The cube is symmetric, so rotating the approach cannot change how much film it takes.
    BOOST_CHECK_EQUAL(x_result.total_layers, z_result.total_layers);
    BOOST_CHECK_CLOSE(x_result.coat_volume, z_result.coat_volume, 5.0);
    BOOST_CHECK(x_out.text() != z_out.text());  // the gun stands off along a different axis

    HsBaFreeCoatingPipelineResult(&z_result);
    HsBaFreeCoatingPipelineResult(&x_result);
}

// Coating levels stack through the shared pipeline thread pool, so a run must not read the scheduling
// of the workers back into the program. Two runs of one part have to agree byte for byte, and the
// zone masks have to land in the same place both times.
BOOST_AUTO_TEST_CASE(repeated_runs_write_the_same_package)
{
    const TempFile part("part9", ".stl", MakeBoxStl());
    const TempFile first("parity-a", ".txt");
    const TempFile second("parity-b", ".txt");

    HsBaCoatingPipelineConfig_t a = BoxConfig(part, first);
    HsBaCoatingPipelineResult_t ra = HsBaRunCoatingPipeline(&a, nullptr, nullptr);
    HsBaCoatingPipelineConfig_t b = BoxConfig(part, second);
    HsBaCoatingPipelineResult_t rb = HsBaRunCoatingPipeline(&b, nullptr, nullptr);

    BOOST_REQUIRE_MESSAGE(ra.success == 1, "first run failed: " << (ra.error_message ? ra.error_message : ""));
    BOOST_REQUIRE_MESSAGE(rb.success == 1, "second run failed: " << (rb.error_message ? rb.error_message : ""));
    BOOST_CHECK_EQUAL(ra.total_layers, rb.total_layers);
    BOOST_CHECK_EQUAL(ra.zone_count, rb.zone_count);
    // Exact rather than close: nothing about a run may depend on which worker finished first.
    BOOST_CHECK_EQUAL(ra.coat_volume, rb.coat_volume);
    BOOST_CHECK_EQUAL(first.text(), second.text());
    BOOST_CHECK_EQUAL(first.mask_count(), second.mask_count());

    HsBaFreeCoatingPipelineResult(&ra);
    HsBaFreeCoatingPipelineResult(&rb);
}

// The async entry has to answer exactly as the synchronous one does, only from a job thread: the
// program and its mask directory are there by the time the result callback runs, progress ticks cross
// the boundary, and the delivered snapshot is borrowed - the host reads it, the job frees it.
BOOST_AUTO_TEST_CASE(async_entry_delivers_a_borrowed_result)
{
    const TempFile part("part10", ".stl", MakeBoxStl());
    const TempFile output("async", ".txt");
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.capture_geometry = 1;

    StageLog log;
    AsyncWatch watch;
    HsBaRunCoatingPipelineAsync(&cfg, &LogStage, &log, &NoteCoatingResult, &watch);

    for (int tick = 0; tick < 3000 && watch.fired.load(std::memory_order_acquire) == 0; ++tick)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    BOOST_CHECK_EQUAL(watch.fired.load(), 1);
    BOOST_CHECK_MESSAGE(watch.success == 1, "async run reported: " << watch.message);
    BOOST_CHECK_GT(watch.layers, 0);
    BOOST_CHECK_EQUAL(watch.zones, 2);
    BOOST_CHECK(output.exists());
    BOOST_CHECK_GT(log.stages.size(), 0U);
    BOOST_CHECK_GT(log.classified, 0);
    BOOST_CHECK_NE(watch.geometry, 0LL);
    // The snapshot belongs to the caller of the release, job thread included.
    HsBaReleaseGeometrySnapshot(watch.geometry);
}

// Colours only activate the extra reader, and the deliverable is the same package plus one mask stack
// per ink channel. The parent stack must not shift by a single image, because that is what a
// single-head driver reads.
BOOST_AUTO_TEST_CASE(coloured_zones_write_a_mask_stack_per_channel)
{
    const TempFile mtl("colorbox", ".mtl", kBoxMtl);
    // No color_source_path: an authored .obj carries geometry and colours together, so the model itself
    // doubles as the colour source.
    const TempFile obj("colorbox", ".obj", ColorBoxObj("hsba_coating_colorbox.mtl"));
    TempFile output("colors", ".txt");

    static const char* const kColourZones =
        "[{\"name\":\"lower\",\"offset\":0.10,\"z_from\":0,\"z_to\":3,\"color\":\"red\"},"
        "{\"name\":\"upper\",\"offset\":0.30,\"z_from\":3,\"z_to\":6,\"color\":[0.1,0.1,0.9],"
        "\"tolerance\":0.2}]";
    // The same bands spelled without colours, for the no-regression half of the case.
    static const char* const kPlainZones =
        "[{\"name\":\"lower\",\"offset\":0.10,\"z_from\":0,\"z_to\":3},"
        "{\"name\":\"upper\",\"offset\":0.30,\"z_from\":3,\"z_to\":6}]";

    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();
    cfg.model_path = obj.string().c_str();
    cfg.output_path = output.string().c_str();
    cfg.spray_pitch = 1.0F;
    cfg.spray_standoff = 2.0F;
    cfg.samples_per_turn = 16;
    cfg.export_mask_images = 1;
    cfg.zones_json = kColourZones;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(result.success == 1,
                        "colour run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_REQUIRE(result.mask_dir != nullptr);
    const std::string mask_dir = result.mask_dir;
    BOOST_CHECK_EQUAL(result.zone_count, 2);
    BOOST_CHECK_EQUAL(result.color_channel_count, 2);
    // pitch 1 over a 6 mm box: the lower band owns levels 0-2, the upper band levels 3-5.
    BOOST_CHECK_EQUAL(result.total_layers, 6);

    const std::vector<std::string> dirs = ChannelDirNames(mask_dir);
    BOOST_REQUIRE_EQUAL(dirs.size(), 2u);
    BOOST_CHECK_EQUAL(dirs[0], "ch00-red");
    BOOST_CHECK_EQUAL(dirs[1], "ch01-blue");
    // The red band's top wall sits at z=3, inside no slab of its own band, so each channel still gets
    // one image per level it covers.
    BOOST_CHECK_EQUAL(ImageCountIn(std::filesystem::path(mask_dir) / dirs[0]), 3);
    BOOST_CHECK_EQUAL(ImageCountIn(std::filesystem::path(mask_dir) / dirs[1]), 3);

    const std::string manifest = ReadTextFile(std::filesystem::path(mask_dir) / "channels.json");
    BOOST_CHECK_NE(manifest.find("\"name\": \"red\""), std::string::npos);
    BOOST_CHECK_NE(manifest.find("\"name\": \"blue\""), std::string::npos);
    BOOST_CHECK_NE(manifest.find("\"dir\": \"ch00-red\""), std::string::npos);
    BOOST_CHECK_NE(manifest.find("\"images\": 3"), std::string::npos);
    HsBaFreeCoatingPipelineResult(&result);

    TempFile plain("colorplain", ".txt");
    HsBaCoatingPipelineConfig_t plain_cfg = HsBaCreateDefaultCoatingConfig();
    plain_cfg.model_path = obj.string().c_str();
    plain_cfg.output_path = plain.string().c_str();
    plain_cfg.spray_pitch = 1.0F;
    plain_cfg.spray_standoff = 2.0F;
    plain_cfg.samples_per_turn = 16;
    plain_cfg.zones_json = kPlainZones;
    HsBaCoatingPipelineResult_t plain_result = HsBaRunCoatingPipeline(&plain_cfg, nullptr, nullptr);
    BOOST_REQUIRE_MESSAGE(plain_result.success == 1,
                          "colourless run failed: " << (plain_result.error_message ? plain_result.error_message : ""));
    BOOST_CHECK_EQUAL(plain_result.color_channel_count, 0);
    BOOST_CHECK(ChannelDirNames(plain_result.mask_dir ? plain_result.mask_dir : "").empty());
    BOOST_CHECK_EQUAL(std::string(plain_result.mask_dir ? plain_result.mask_dir : ""), plain.mask_dir());
    // Same silhouette, same film: colours are additive, so the parent stack and the program stay put.
    BOOST_CHECK_EQUAL(output.mask_count(), plain.mask_count());
    BOOST_CHECK_EQUAL(output.text(), plain.text());
    HsBaFreeCoatingPipelineResult(&plain_result);
}

// A colour the authored model does not have is a caller mistake: the run names it instead of quietly
// inking a channel no gun carries.
BOOST_AUTO_TEST_CASE(a_colour_the_source_lacks_is_reported)
{
    const TempFile mtl("missingmtl", ".mtl", kBoxMtl);
    const TempFile obj("missingobj", ".obj", ColorBoxObj("hsba_coating_missingmtl.mtl"));
    TempFile output("colour-missing", ".txt");

    static const char* const kGreenZone = "[{\"name\":\"band\",\"offset\":0.10,\"color\":\"green\"}]";
    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();
    cfg.model_path = obj.string().c_str();
    cfg.output_path = output.string().c_str();
    cfg.spray_pitch = 1.0F;
    cfg.zones_json = kGreenZone;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    const std::string message = result.error_message;
    BOOST_TEST_MESSAGE("missing colour reported: " << message);
    BOOST_CHECK_NE(message.find("colour"), std::string::npos);
    BOOST_CHECK_NE(message.find("green"), std::string::npos);
    BOOST_CHECK_NE(message.find("band"), std::string::npos);
    BOOST_CHECK_EQUAL(result.color_channel_count, 0);
    BOOST_CHECK(result.output_path == nullptr);
    BOOST_CHECK(result.mask_dir == nullptr);
    BOOST_CHECK(!output.exists());
    BOOST_CHECK(!std::filesystem::exists(output.mask_dir()));
    HsBaFreeCoatingPipelineResult(&result);
}

// A colour zone has to resolve against something, and a format that cannot carry colour is refused
// before any slicing happens - the fallback source is the model, which here is an STL.
BOOST_AUTO_TEST_CASE(a_colour_zone_needs_a_colour_carrying_source)
{
    const TempFile part("colourstl", ".stl", MakeBoxStl());
    TempFile output("colour-nosource", ".txt");

    static const char* const kRedZone = "[{\"name\":\"band\",\"offset\":0.10,\"color\":\"red\"}]";
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.zones_json = kRedZone;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    const std::string message = result.error_message;
    BOOST_TEST_MESSAGE("unusable colour source reported: " << message);
    BOOST_CHECK_NE(message.find("colour source"), std::string::npos);
    BOOST_CHECK_NE(message.find(".obj"), std::string::npos);
    BOOST_CHECK_EQUAL(result.color_channel_count, 0);
    BOOST_CHECK(!output.exists());
    HsBaFreeCoatingPipelineResult(&result);
}

// The colour source is its own field precisely so a plain mesh can be painted from an authored copy of
// the same part: geometry from one file, colours from the other.
BOOST_AUTO_TEST_CASE(colour_source_path_overrides_the_model_path)
{
    const TempFile mtl("altmtl", ".mtl", kBoxMtl);
    const TempFile obj("altobj", ".obj", ColorBoxObj("hsba_coating_altmtl.mtl"));
    const TempFile part("colourmodel", ".stl", MakeBoxStl());
    TempFile output("colour-alt-source", ".txt");

    static const char* const kLowerRed =
        "[{\"name\":\"lower\",\"offset\":0.10,\"z_from\":0,\"z_to\":3,\"color\":\"red\"}]";
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.color_source_path = obj.string().c_str();
    cfg.zones_json = kLowerRed;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(result.success == 1,
                        "split-source run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_REQUIRE(result.mask_dir != nullptr);
    BOOST_CHECK_EQUAL(result.color_channel_count, 1);
    const std::vector<std::string> dirs = ChannelDirNames(result.mask_dir);
    BOOST_REQUIRE_EQUAL(dirs.size(), 1u);
    BOOST_CHECK_EQUAL(dirs[0], "ch00-red");
    BOOST_CHECK_EQUAL(ImageCountIn(std::filesystem::path(result.mask_dir) / dirs[0]), 3);
    HsBaFreeCoatingPipelineResult(&result);

    // A source nobody asked for is never opened: pointing the field at an unreadable format while no
    // zone names a colour has to leave the run exactly as colourless as it was.
    TempFile unused("colour-unused", ".txt");
    static const char* const kLowerPlain = "[{\"name\":\"lower\",\"offset\":0.10,\"z_from\":0,\"z_to\":3}]";
    HsBaCoatingPipelineConfig_t unused_cfg = BoxConfig(part, unused);
    unused_cfg.color_source_path = part.string().c_str();
    unused_cfg.zones_json = kLowerPlain;
    HsBaCoatingPipelineResult_t unused_result = HsBaRunCoatingPipeline(&unused_cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(unused_result.success == 1,
                        "ignored-source run failed: " << (unused_result.error_message ? unused_result.error_message : ""));
    BOOST_CHECK_EQUAL(unused_result.color_channel_count, 0);
    BOOST_CHECK(ChannelDirNames(unused_result.mask_dir ? unused_result.mask_dir : "").empty());
    HsBaFreeCoatingPipelineResult(&unused_result);
}

#ifdef USE_GLTF
// A .glb off an authoring tool is the coloured model most callers actually have. The reader has to undo
// the y-up convention and name the inks after the materials, so the delivered package is the one the same
// box spelled as an .obj produces.
BOOST_AUTO_TEST_CASE(a_glb_colour_source_drives_the_same_channels)
{
    const TempFile part("glbmodel", ".stl", MakeBoxStl());
    const TempFile glb("glbcolors", ".glb", ColorBoxGlb());
    TempFile output("glb-colours", ".txt");

    static const char* const kGlbZones =
        "[{\"name\":\"lower\",\"offset\":0.10,\"z_from\":0,\"z_to\":3,\"color\":\"red\"},"
        "{\"name\":\"upper\",\"offset\":0.30,\"z_from\":3,\"z_to\":6,\"color\":\"blue\"}]";
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.color_source_path = glb.string().c_str();
    cfg.zones_json = kGlbZones;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(result.success == 1,
                        "glb colour run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_REQUIRE(result.mask_dir != nullptr);
    BOOST_CHECK_EQUAL(result.zone_count, 2);
    BOOST_CHECK_EQUAL(result.color_channel_count, 2);
    BOOST_CHECK_EQUAL(result.total_layers, 6);

    const std::vector<std::string> dirs = ChannelDirNames(result.mask_dir);
    BOOST_REQUIRE_EQUAL(dirs.size(), 2u);
    BOOST_CHECK_EQUAL(dirs[0], "ch00-red");
    BOOST_CHECK_EQUAL(dirs[1], "ch01-blue");
    BOOST_CHECK_EQUAL(ImageCountIn(std::filesystem::path(result.mask_dir) / dirs[0]), 3);
    BOOST_CHECK_EQUAL(ImageCountIn(std::filesystem::path(result.mask_dir) / dirs[1]), 3);

    const std::string manifest = ReadTextFile(std::filesystem::path(result.mask_dir) / "channels.json");
    BOOST_CHECK_NE(manifest.find("\"name\": \"red\""), std::string::npos);
    BOOST_CHECK_NE(manifest.find("\"name\": \"blue\""), std::string::npos);
    BOOST_CHECK_NE(manifest.find("\"dir\": \"ch01-blue\""), std::string::npos);
    HsBaFreeCoatingPipelineResult(&result);
}
#else
// The glTF reader is the optional half of the colour source: without cgltf the gate stays shut and the
// run says so by naming the formats it can read rather than failing inside a mesh loader.
BOOST_AUTO_TEST_CASE(a_glb_colour_source_needs_the_optional_reader)
{
    const TempFile part("glbmodel", ".stl", MakeBoxStl());
    const TempFile glb("glbcolors", ".glb", "glTF\0\0\0\0\0\0\0\0");
    TempFile output("glb-noreader", ".txt");

    static const char* const kRedZone = "[{\"name\":\"band\",\"offset\":0.10,\"color\":\"red\"}]";
    HsBaCoatingPipelineConfig_t cfg = BoxConfig(part, output);
    cfg.color_source_path = glb.string().c_str();
    cfg.zones_json = kRedZone;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_EQUAL(result.success, 0);
    BOOST_REQUIRE(result.error_message != nullptr);
    const std::string message = result.error_message;
    BOOST_TEST_MESSAGE("glb source without a reader reported: " << message);
    BOOST_CHECK_NE(message.find("colour source"), std::string::npos);
    BOOST_CHECK_NE(message.find(".ply"), std::string::npos);
    BOOST_CHECK_EQUAL(result.color_channel_count, 0);
    BOOST_CHECK(!output.exists());
    HsBaFreeCoatingPipelineResult(&result);
}
#endif

// With no images asked for there is nowhere for a channel stack to live: the deliverable stays the
// program alone, and the reported channel count says so.
BOOST_AUTO_TEST_CASE(colour_without_masks_writes_no_channel_dirs)
{
    const TempFile mtl("silentmtl", ".mtl", kBoxMtl);
    const TempFile obj("silentobj", ".obj", ColorBoxObj("hsba_coating_silentmtl.mtl"));
    TempFile output("colour-nomasks", ".txt");

    static const char* const kColourZones =
        "[{\"name\":\"lower\",\"offset\":0.10,\"z_from\":0,\"z_to\":3,\"color\":\"red\"},"
        "{\"name\":\"upper\",\"offset\":0.30,\"z_from\":3,\"z_to\":6,\"color\":\"blue\"}]";
    HsBaCoatingPipelineConfig_t cfg = HsBaCreateDefaultCoatingConfig();
    cfg.model_path = obj.string().c_str();
    cfg.output_path = output.string().c_str();
    cfg.spray_pitch = 1.0F;
    cfg.samples_per_turn = 16;
    cfg.export_mask_images = 0;
    cfg.zones_json = kColourZones;

    HsBaCoatingPipelineResult_t result = HsBaRunCoatingPipeline(&cfg, nullptr, nullptr);
    BOOST_CHECK_MESSAGE(result.success == 1,
                        "mask-less colour run failed: " << (result.error_message ? result.error_message : ""));
    BOOST_CHECK_EQUAL(result.color_channel_count, 0);
    BOOST_CHECK(result.mask_dir == nullptr);
    BOOST_CHECK(!std::filesystem::exists(output.mask_dir()));
    BOOST_CHECK(output.exists());
    HsBaFreeCoatingPipelineResult(&result);
}

BOOST_AUTO_TEST_SUITE_END()
