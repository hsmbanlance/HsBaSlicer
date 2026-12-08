/** @file config_roundtrip_test.cpp
 * @brief Reflection-bridge round-trip tests (config -> JSON/XML -> config), including the two
 * post-processing kinds and their protobuf channel.
 * @author HsBa
 */
#include <cstring>
#include <string>

#define BOOST_TEST_MODULE RestApiConfigRoundtripTest
#include <boost/test/included/unit_test.hpp>

#include "DllHsBaSlicer/pipeline_convert.h"
#include "fileoperator/param_convert.hpp"
#include "pipelinetypes/pipeline_types.h"

#include "../../restapi/config_bridge.hpp"
#include "../../restapi/content_negotiate.hpp"
#include "../../restapi/pipeline_executor.hpp"

using namespace HsBa::Slicer;
using namespace HsBa::Slicer::RestApi;

BOOST_AUTO_TEST_SUITE(restapi_config_bridge)

BOOST_AUTO_TEST_CASE(fdm_default_roundtrips_through_json)
{
    void* a = CreateDefaultConfig(HSBA_PIPELINE_FDM);
    BOOST_REQUIRE(a != nullptr);
    const std::string json = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), a, DataFormat::Json);

    void* b = CreateDefaultConfig(HSBA_PIPELINE_FDM);
    StringArena arena;
    DeserializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), json, DataFormat::Json, b, arena);
    const std::string json2 = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), b, DataFormat::Json);

    BOOST_CHECK(json == json2);  // serialize -> deserialize -> serialize is stable
    DestroyConfig(HSBA_PIPELINE_FDM, a);
    DestroyConfig(HSBA_PIPELINE_FDM, b);
}

BOOST_AUTO_TEST_CASE(fdm_default_roundtrips_through_xml)
{
    void* a = CreateDefaultConfig(HSBA_PIPELINE_FDM);
    const std::string xml = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), a, DataFormat::Xml);

    void* b = CreateDefaultConfig(HSBA_PIPELINE_FDM);
    StringArena arena;
    DeserializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), xml, DataFormat::Xml, b, arena);
    const std::string xml2 = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), b, DataFormat::Xml);

    BOOST_CHECK(xml == xml2);
    DestroyConfig(HSBA_PIPELINE_FDM, a);
    DestroyConfig(HSBA_PIPELINE_FDM, b);
}

BOOST_AUTO_TEST_CASE(json_body_populates_scalar_and_string_fields)
{
    const std::string body = R"({"model_name":"cube","wall_count":7})";
    void* cfg = CreateDefaultConfig(HSBA_PIPELINE_FDM);
    StringArena arena;
    DeserializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), body, DataFormat::Json, cfg, arena);

    const std::string out = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), cfg, DataFormat::Json);
    BOOST_CHECK(out.find("\"model_name\": \"cube\"") != std::string::npos);
    BOOST_CHECK(out.find("\"wall_count\": 7") != std::string::npos);

    DestroyConfig(HSBA_PIPELINE_FDM, cfg);
}

BOOST_AUTO_TEST_CASE(unknown_field_is_ignored)
{
    const std::string body = R"({"nonexistent_field":123,"wall_count":2})";
    void* cfg = CreateDefaultConfig(HSBA_PIPELINE_FDM);
    StringArena arena;
    BOOST_CHECK_NO_THROW(DeserializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), body, DataFormat::Json, cfg, arena));
    const std::string out = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), cfg, DataFormat::Json);
    BOOST_CHECK(out.find("nonexistent_field") == std::string::npos);
    DestroyConfig(HSBA_PIPELINE_FDM, cfg);
}

BOOST_AUTO_TEST_CASE(invalid_json_throws)
{
    void* cfg = CreateDefaultConfig(HSBA_PIPELINE_FDM);
    StringArena arena;
    BOOST_CHECK_THROW(DeserializeConfig(ConfigTypeInfo(HSBA_PIPELINE_FDM), "{not json", DataFormat::Json, cfg, arena),
                      std::exception);
    DestroyConfig(HSBA_PIPELINE_FDM, cfg);
}

BOOST_AUTO_TEST_CASE(executor_kind_helpers)
{
    BOOST_CHECK(IsValidKind(HSBA_PIPELINE_FDM));
    BOOST_CHECK(!IsValidKind(HSBA_PIPELINE_KIND_COUNT));
    BOOST_CHECK(std::string(KindName(HSBA_PIPELINE_WAAM)) == "waam");
    BOOST_CHECK(ParseKind("sla") == HSBA_PIPELINE_SLA);
    BOOST_CHECK(ParseKind("nope") == HSBA_PIPELINE_KIND_COUNT);
    BOOST_CHECK(ConfigTypeInfo(HSBA_PIPELINE_SLA) != nullptr);

    // The post-processing kinds are table entries like every other one: the executor indexes its
    // operation table positionally, so a name that parses but has no row would dereference a null
    // function pointer at request time instead of failing here.
    BOOST_CHECK(IsValidKind(HSBA_PIPELINE_MACHINE));
    BOOST_CHECK(IsValidKind(HSBA_PIPELINE_COATING));
    BOOST_CHECK_EQUAL(static_cast<int>(HSBA_PIPELINE_MACHINE), 9);
    BOOST_CHECK_EQUAL(static_cast<int>(HSBA_PIPELINE_COATING), 10);
    BOOST_CHECK_EQUAL(HSBA_PIPELINE_KIND_COUNT, 11);
    BOOST_CHECK(std::string(KindName(HSBA_PIPELINE_MACHINE)) == "machine");
    BOOST_CHECK(std::string(KindName(HSBA_PIPELINE_COATING)) == "coating");
    BOOST_CHECK(ParseKind("machine") == HSBA_PIPELINE_MACHINE);
    BOOST_CHECK(ParseKind("coating") == HSBA_PIPELINE_COATING);
    BOOST_CHECK(ConfigTypeInfo(HSBA_PIPELINE_MACHINE) != nullptr);
    BOOST_CHECK(ConfigTypeInfo(HSBA_PIPELINE_COATING) != nullptr);
    BOOST_CHECK(CreateDefaultConfig(HSBA_PIPELINE_MACHINE) != nullptr);
    BOOST_CHECK(CreateDefaultConfig(HSBA_PIPELINE_COATING) != nullptr);
}

// The two kinds carry the field names the REST contract publishes, so a round trip through JSON has
// to preserve both the scalars and the (long, nested) zones table rather than drop them silently.
BOOST_AUTO_TEST_CASE(machine_config_json_roundtrips)
{
    void* a = CreateDefaultConfig(HSBA_PIPELINE_MACHINE);
    BOOST_REQUIRE(a != nullptr);
    auto* src = static_cast<HsBaMachinePipelineConfig_t*>(a);
    src->model_path = const_cast<char*>("/uploads/bunny.stl");
    src->scan_path = const_cast<char*>("/uploads/scan.vdb");
    src->stock_allowance = 0.15F;
    src->layer_height = 0.25F;
    src->cutter_diameter = 8.0F;
    src->stepover = 2.5F;
    src->strategy = HSBA_MACHINE_ZIGZAG;
    src->axis = HSBA_MACHINE_AXIS_X;
    src->outlier_k = 12;

    const std::string json = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_MACHINE), a, DataFormat::Json);
    BOOST_CHECK(json.find("\"model_path\"") != std::string::npos);
    BOOST_CHECK(json.find("\"scan_path\"") != std::string::npos);
    // The strategy/axis members are plain int fields on the C struct, so reflection publishes them
    // as numbers: the wire spelling is the enumerator's value, not its name.
    BOOST_CHECK(json.find("\"strategy\": 1") != std::string::npos);
    BOOST_CHECK(json.find("\"axis\": 1") != std::string::npos);

    void* b = CreateDefaultConfig(HSBA_PIPELINE_MACHINE);
    StringArena arena;
    DeserializeConfig(ConfigTypeInfo(HSBA_PIPELINE_MACHINE), json, DataFormat::Json, b, arena);
    const auto* dst = static_cast<const HsBaMachinePipelineConfig_t*>(b);
    BOOST_REQUIRE(dst->scan_path != nullptr);
    BOOST_CHECK_EQUAL(std::string(dst->scan_path), "/uploads/scan.vdb");
    BOOST_CHECK_EQUAL(dst->stock_allowance, 0.15F);
    BOOST_CHECK_EQUAL(dst->layer_height, 0.25F);
    BOOST_CHECK_EQUAL(dst->cutter_diameter, 8.0F);
    BOOST_CHECK_EQUAL(dst->stepover, 2.5F);
    BOOST_CHECK_EQUAL(static_cast<int>(dst->strategy), static_cast<int>(HSBA_MACHINE_ZIGZAG));
    BOOST_CHECK_EQUAL(static_cast<int>(dst->axis), static_cast<int>(HSBA_MACHINE_AXIS_X));
    BOOST_CHECK_EQUAL(dst->outlier_k, 12);
    // Re-serializing the copy has to answer with the very same text.
    BOOST_CHECK_EQUAL(SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_MACHINE), b, DataFormat::Json), json);

    DestroyConfig(HSBA_PIPELINE_MACHINE, a);
    DestroyConfig(HSBA_PIPELINE_MACHINE, b);
}

BOOST_AUTO_TEST_CASE(coating_config_json_roundtrips)
{
    void* a = CreateDefaultConfig(HSBA_PIPELINE_COATING);
    BOOST_REQUIRE(a != nullptr);
    auto* src = static_cast<HsBaCoatingPipelineConfig_t*>(a);
    static const char* kZones = R"([{"name":"base","offset":0.02,"z_from":0,"z_to":12}])";
    src->zones_json = const_cast<char*>(kZones);
    src->robot_brand = const_cast<char*>("KUKA");
    src->mode = HSBA_COAT_PLATING;
    src->coat_thickness = 0.08F;
    src->spray_axis = HSBA_MACHINE_AXIS_Y;
    src->export_mask_images = 0;

    const std::string json = SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_COATING), a, DataFormat::Json);
    BOOST_CHECK(json.find("\"mode\": 1") != std::string::npos);
    BOOST_CHECK(json.find("\"spray_axis\": 2") != std::string::npos);
    void* b = CreateDefaultConfig(HSBA_PIPELINE_COATING);
    StringArena arena;
    DeserializeConfig(ConfigTypeInfo(HSBA_PIPELINE_COATING), json, DataFormat::Json, b, arena);
    const auto* dst = static_cast<const HsBaCoatingPipelineConfig_t*>(b);
    // The zones table is a single long string field; an escaping bug would truncate it here.
    BOOST_REQUIRE(dst->zones_json != nullptr);
    BOOST_CHECK_EQUAL(std::string(dst->zones_json), kZones);
    BOOST_REQUIRE(dst->robot_brand != nullptr);
    BOOST_CHECK_EQUAL(std::string(dst->robot_brand), "KUKA");
    BOOST_CHECK_EQUAL(static_cast<int>(dst->mode), static_cast<int>(HSBA_COAT_PLATING));
    BOOST_CHECK_EQUAL(dst->coat_thickness, 0.08F);
    BOOST_CHECK_EQUAL(static_cast<int>(dst->spray_axis), static_cast<int>(HSBA_MACHINE_AXIS_Y));
    BOOST_CHECK_EQUAL(dst->export_mask_images, 0);
    BOOST_CHECK_EQUAL(SerializeConfig(ConfigTypeInfo(HSBA_PIPELINE_COATING), b, DataFormat::Json), json);

    DestroyConfig(HSBA_PIPELINE_COATING, a);
    DestroyConfig(HSBA_PIPELINE_COATING, b);
}

// The proto channel is what a non-JSON client submits; the reflection bridge and the generated
// message have to agree field for field, including the enums, which travel as numbers.
BOOST_AUTO_TEST_CASE(post_processing_proto_roundtrips)
{
    HsBaMachinePipelineConfig_t machine = HsBaMachineConfigDefault();
    machine.layer_height = 0.4F;
    machine.strategy = HSBA_MACHINE_ZIGZAG;
    machine.axis = HSBA_MACHINE_AXIS_Y;
    const char* machine_paths[] = {"m.stl", "m-scan.xyz", "m-nc", "m.lua", "m-pool", "m-scan-pool"};
    machine.model_path = machine_paths[0];
    machine.scan_path = machine_paths[1];
    machine.output_path = machine_paths[2];
    machine.post_process_lua_script = machine_paths[3];
    machine.model_name = machine_paths[4];
    machine.scan_name = machine_paths[5];

    void* bytes = nullptr;
    int size = 0;
    BOOST_CHECK_EQUAL(HsBaMachineConfigToProtoBytes(&machine, &bytes, &size), 1);
    BOOST_REQUIRE(bytes != nullptr);
    BOOST_CHECK_GT(size, 0);

    HsBaMachinePipelineConfig_t back = HsBaMachineConfigDefault();
    BOOST_CHECK_EQUAL(HsBaMachineConfigFromProtoBytes(bytes, size, &back), 1);
    BOOST_CHECK_EQUAL(back.struct_size, sizeof(back));
    BOOST_CHECK_EQUAL(back.layer_height, 0.4F);
    BOOST_CHECK_EQUAL(back.stock_allowance, machine.stock_allowance);
    BOOST_CHECK_EQUAL(static_cast<int>(back.strategy), static_cast<int>(HSBA_MACHINE_ZIGZAG));
    BOOST_CHECK_EQUAL(static_cast<int>(back.axis), static_cast<int>(HSBA_MACHINE_AXIS_Y));
    BOOST_CHECK_EQUAL(std::string(back.model_path ? back.model_path : ""), "m.stl");
    BOOST_CHECK_EQUAL(std::string(back.scan_path ? back.scan_path : ""), "m-scan.xyz");
    BOOST_CHECK_EQUAL(std::string(back.output_path ? back.output_path : ""), "m-nc");
    BOOST_CHECK_EQUAL(std::string(back.post_process_lua_script ? back.post_process_lua_script : ""), "m.lua");
    // The guards are transport-local and must never cross the wire.
    BOOST_CHECK(back.cancel_flag == nullptr);
    BOOST_CHECK_EQUAL(back.capture_geometry, 0);
    HsBaFreeMachineConfigStrings(&back);
    std::free(bytes);

    HsBaCoatingPipelineConfig_t coating = HsBaCoatingConfigDefault();
    coating.mode = HSBA_COAT_INKJET_MASK;
    coating.coat_thickness = 0.12F;
    coating.samples_per_turn = 96;
    const char* coating_text[] = {"c.stl", "c-zone", "c-brand", "c-out", "c-script", "c-colors.obj"};
    coating.model_path = coating_text[0];
    coating.zones_json = coating_text[1];
    coating.robot_brand = coating_text[2];
    coating.output_path = coating_text[3];
    coating.export_lua_script = coating_text[4];
    coating.color_source_path = coating_text[5];

    void* cbytes = nullptr;
    int csize = 0;
    BOOST_CHECK_EQUAL(HsBaCoatingConfigToProtoBytes(&coating, &cbytes, &csize), 1);
    BOOST_REQUIRE(cbytes != nullptr);

    HsBaCoatingPipelineConfig_t cback = HsBaCoatingConfigDefault();
    BOOST_CHECK_EQUAL(HsBaCoatingConfigFromProtoBytes(cbytes, csize, &cback), 1);
    BOOST_CHECK_EQUAL(static_cast<int>(cback.mode), static_cast<int>(HSBA_COAT_INKJET_MASK));
    BOOST_CHECK_EQUAL(cback.coat_thickness, 0.12F);
    BOOST_CHECK_EQUAL(cback.spray_pitch, coating.spray_pitch);
    BOOST_CHECK_EQUAL(cback.samples_per_turn, 96);
    BOOST_CHECK_EQUAL(cback.export_mask_images, coating.export_mask_images);
    BOOST_CHECK_EQUAL(std::string(cback.zones_json ? cback.zones_json : ""), "c-zone");
    BOOST_CHECK_EQUAL(std::string(cback.color_source_path ? cback.color_source_path : ""), "c-colors.obj");
    BOOST_CHECK_EQUAL(std::string(cback.robot_brand ? cback.robot_brand : ""), "c-brand");
    BOOST_CHECK_EQUAL(std::string(cback.export_lua_script ? cback.export_lua_script : ""), "c-script");
    BOOST_CHECK(cback.cancel_flag == nullptr);
    HsBaFreeCoatingConfigStrings(&cback);
    std::free(cbytes);
}

BOOST_AUTO_TEST_SUITE_END()
