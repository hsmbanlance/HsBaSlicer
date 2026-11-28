/** @file colored_mesh_test.cpp
 * @brief ColoredMesh 独立颜色载体的行为：OBJ+MTL、PLY 与 glTF 颜色解析、通道查找、水平带覆盖区。
 *
 * 颜色只被上色流水线需要，因此该类刻意不进 IModel 接口、也不进几何池；这里只验证它确实能把
 * 一个带颜色的文件读成“面 -> 通道”，以及两条覆盖区规则：水平上色面给出真实面积，竖直上色墙
 * 只给出“这一层有这种颜色”（ChannelSlabFootprint 为空而 ChannelCrossesSlab 为真）。
 * @author HsBa
 */
#define BOOST_TEST_MODULE ColoredMeshTests
#include <boost/test/included/unit_test.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

#include "meshmodel/ColoredMesh.hpp"

using namespace HsBa::Slicer;

namespace
{

/// @brief 由用例拥有的临时文本文件；固定前缀名，析构时删除。
class TempText
{
public:
    TempText(const std::string& name, const std::string& text)
        : path_(std::filesystem::temp_directory_path() / ("hsba_colored_" + name))
    {
        std::ofstream output(path_, std::ios::binary);
        output << text;
    }
    TempText(const TempText&) = delete;
    TempText& operator=(const TempText&) = delete;
    ~TempText()
    {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }

    const std::string& string() const { return text_; }

private:
    std::filesystem::path path_;
    std::string text_ = path_.string();
};

/**
 * @brief 一个 6x6x6 立方体的 OBJ：下半（底面 + 4 个下侧墙）用 red，上半用 blue。
 * @param mtlName 需要与 TempText 生成的 .mtl 文件名一致，readOBJ 会忽略 mtllib。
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

const char* const kBoxMtl =
    "newmtl red\nKd 0.90 0.10 0.10\n"
    "newmtl blue\nKd 0.10 0.10 0.90\n";

/// @brief 两个三角形拼成的平面四边形，面颜色逐条给出（PLY 的 red/green/blue 属性）。
std::string FaceColorPly()
{
    return "ply\nformat ascii 1.0\n"
           "element vertex 4\nproperty float x\nproperty float y\nproperty float z\n"
           "element face 2\nproperty list uchar int vertex_indices\n"
           "property uchar red\nproperty uchar green\nproperty uchar blue\n"
           "end_header\n"
           "0 0 0\n6 0 0\n6 6 0\n0 6 0\n"
           "3 0 1 2 255 0 0\n"
           "3 0 2 3 0 255 0\n";
}

/// @brief 只有顶点颜色的 PLY：一个三角形取三个顶点的均值。
std::string VertexColorPly()
{
    return "ply\nformat ascii 1.0\n"
           "element vertex 4\nproperty float x\nproperty float y\nproperty float z\n"
           "property uchar red\nproperty uchar green\nproperty uchar blue\n"
           "element face 2\nproperty list uchar int vertex_indices\n"
           "end_header\n"
           "0 0 0 255 0 0\n6 0 0 255 0 0\n6 6 0 255 0 0\n0 6 0 0 0 255\n"
           "3 0 1 2\n"
           "3 0 2 3\n";
}

/// @brief 小端写入一个 float32 分量（glTF 二进制块固定小端）。
void PutFloat(std::string& out, float value)
{
    char raw[sizeof(value)];
    std::memcpy(raw, &value, sizeof(raw));
    out.append(raw, sizeof(raw));
}

/// @brief 把一组 float 写成一个二进制块。
template <std::size_t N>
std::string FloatBlock(const float (&values)[N])
{
    std::string out;
    for (const float value : values)
    {
        PutFloat(out, value);
    }
    return out;
}

/// @brief 小端写入一个 uint32。
void PutUint(std::string& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
    {
        out.push_back(static_cast<char>((value >> (8 * i)) & 0xFFU));
    }
}

/**
 * @brief 组装一个 .glb 容器：12 字节头 + JSON 块（空格补齐）+ BIN 块（0 补齐）。
 * @param json 描述文本，长度不必 4 对齐。
 * @param bin 缓冲区 0 的内容（无 uri 的缓冲区即指向这个块）。
 */
std::string GlbContainer(const std::string& json, const std::string& bin)
{
    const std::string jsonPad((4U - json.size() % 4U) % 4U, ' ');
    const std::string binPad((4U - bin.size() % 4U) % 4U, '\0');
    std::string out;
    PutUint(out, 0x46546C67U);                                        // "glTF"
    PutUint(out, 2U);                                                 // version
    PutUint(out, static_cast<std::uint32_t>(12U + 8U + json.size() + jsonPad.size() + 8U + bin.size() +
                                                          binPad.size()));
    PutUint(out, static_cast<std::uint32_t>(json.size() + jsonPad.size()));
    PutUint(out, 0x4E4F534AU);                                        // "JSON"
    out += json + jsonPad;
    PutUint(out, static_cast<std::uint32_t>(bin.size() + binPad.size()));
    PutUint(out, 0x004E4942U);                                        // "BIN\0"
    out += bin + binPad;
    return out;
}

/// @brief 一个贴图材质的 glTF 描述：一个节点带 y=2 的平面，节点再沿 y 抬 3。
const char* const kGlbMaterialJson = R"({
  "asset": {"version": "2.0"},
  "scene": 0,
  "scenes": [{"nodes": [0]}],
  "nodes": [{"mesh": 0, "translation": [0.0, 3.0, 0.0]}],
  "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "material": 0, "mode": 4}]}],
  "materials": [{"name": "red", "pbrMetallicRoughness": {"baseColorFactor": [0.9, 0.1, 0.1, 1.0]}}],
  "buffers": [{"byteLength": 72}],
  "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 72}],
  "accessors": [{"bufferView": 0, "componentType": 5126, "count": 6, "type": "VEC3",
                 "min": [-1.0, 2.0, -1.0], "max": [1.0, 2.0, 1.0]}]
})";

/// @brief 只有顶点颜色的 .gltf：没有节点、没有材质，缓冲区是同名目录下的外部 .bin。
std::string GltfColorJson(const std::string& binName)
{
    std::string text = R"({
  "asset": {"version": "2.0"},
  "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "COLOR_0": 1}, "mode": 4}]}],
  "buffers": [{"uri": "__BIN__", "byteLength": 96}],
  "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 72},
                  {"buffer": 0, "byteOffset": 72, "byteLength": 24}],
  "accessors": [{"bufferView": 0, "componentType": 5126, "count": 6, "type": "VEC3",
                 "min": [0.0, 0.0, 0.0], "max": [6.0, 0.0, 6.0]},
                {"bufferView": 1, "componentType": 5121, "normalized": true, "count": 6, "type": "VEC4"}]
})";
    const std::size_t at = text.find("__BIN__");
    if (at == std::string::npos)
    {
        return text;
    }
    text.replace(at, std::strlen("__BIN__"), binName);
    return text;
}

/// @brief 多边形集合的 XY 面积之和（鞋带公式，忽略绕向）。
double TotalArea(const PolygonsD& polys)
{
    double total = 0.0;
    for (const PolygonD& poly : polys)
    {
        double twice = 0.0;
        const std::size_t n = poly.size();
        for (std::size_t i = 0; i < n; ++i)
        {
            const Point2D& a = poly[i];
            const Point2D& b = poly[(i + 1) % n];
            twice += a.x * b.y - b.x * a.y;
        }
        total += std::abs(twice) * 0.5;
    }
    return total;
}

}  // namespace

BOOST_AUTO_TEST_SUITE(colored_mesh)

// 只有能携色的格式被接受；其余格式必须在读文件之前就被拒绝，且不留下任何状态。
BOOST_AUTO_TEST_CASE(only_colour_carrying_formats_are_accepted)
{
    BOOST_CHECK(ColoredMesh::Supports("part.obj"));
    BOOST_CHECK(ColoredMesh::Supports("PART.OBJ"));
    BOOST_CHECK(ColoredMesh::Supports("scan.ply"));
    BOOST_CHECK(!ColoredMesh::Supports("part.stl"));
    BOOST_CHECK(!ColoredMesh::Supports("part.3mf"));
#ifdef USE_GLTF
    BOOST_CHECK(ColoredMesh::Supports("model.glb"));
    BOOST_CHECK(ColoredMesh::Supports("MODEL.GLTf"));
#else
    // 没有 cgltf 的构建里 glTF 必须被拒，而不是读到一个半截的颜色源
    BOOST_CHECK(!ColoredMesh::Supports("model.glb"));
#endif

    ColoredMesh colors;
    BOOST_CHECK(!colors.Load("hsba_colored_does_not_exist.obj"));
    BOOST_CHECK(!colors.HasColors());
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 0);
    BOOST_CHECK_EQUAL(colors.Vertices().rows(), 0);
    BOOST_CHECK(!colors.Load("hsba_colored_does_not_exist.stl"));  // unsupported extension
    BOOST_CHECK(colors.SourcePath().empty());
}

// 材质名成为通道名，Kd 成为通道颜色；一个 usemtl 段里的每个四边形都要展开成三角形并挂上同一通道。
BOOST_AUTO_TEST_CASE(obj_materials_become_palette_channels)
{
    const TempText mtl("box.mtl", kBoxMtl);
    const TempText obj("box.obj", ColorBoxObj("hsba_colored_box.mtl"));

    ColoredMesh colors;
    BOOST_REQUIRE_MESSAGE(colors.Load(obj.string()), "the .obj/.mtl pair did not load");
    BOOST_CHECK_EQUAL(colors.SourcePath(), obj.string());
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 2);
    BOOST_CHECK(colors.HasColors());
    // 10 个四边形 -> 20 个三角形，逐个都有归属
    BOOST_CHECK_EQUAL(colors.Faces().rows(), 20);
    BOOST_CHECK_EQUAL(colors.FaceChannel().size(), 20u);

    const int red = colors.FindChannel("RED");  // 材质名匹配不区分大小写
    const int blue = colors.FindChannel("blue");
    BOOST_REQUIRE_EQUAL(red, 0);
    BOOST_REQUIRE_EQUAL(blue, 1);
    BOOST_CHECK_EQUAL(colors.Channels()[red].name, "red");
    BOOST_CHECK(colors.FindChannel("green") == ColoredMesh::kNoChannel);

    BOOST_CHECK_EQUAL(colors.ChannelFaces(red).size(), 10u);  // 底面 + 4 个下侧墙
    BOOST_CHECK_EQUAL(colors.ChannelFaces(blue).size(), 10u);
    int covered = 0;
    for (const int channel : colors.FaceChannel())
    {
        covered += channel == ColoredMesh::kNoChannel ? 0 : 1;
    }
    BOOST_CHECK_EQUAL(covered, 20);

    const Eigen::Vector3f rgb = colors.ChannelColor(red);
    BOOST_CHECK_CLOSE(rgb.x(), 0.90F, 1.0);
    BOOST_CHECK_CLOSE(rgb.y(), 0.10F, 1.0);
    BOOST_CHECK_CLOSE(rgb.z(), 0.10F, 1.0);
    // 越界通道不崩，按黑色处理
    BOOST_CHECK(colors.ChannelColor(ColoredMesh::kNoChannel).isZero());
    BOOST_CHECK(colors.ChannelFaces(99).empty());
}

// 通道解析既接受材质名，也接受颜色字面量；容差决定“接近到什么程度才算同一种颜色”。
BOOST_AUTO_TEST_CASE(colour_specs_resolve_by_name_and_by_value)
{
    const TempText mtl("spec.mtl", kBoxMtl);
    const TempText obj("spec.obj", ColorBoxObj("hsba_colored_spec.mtl"));
    ColoredMesh colors;
    BOOST_REQUIRE(colors.Load(obj.string()));

    BOOST_CHECK_EQUAL(colors.ResolveChannel("blue", 0.05F), 1);
    // #e61919 是 Kd 0.90 0.10 0.10 的 8 位十六进制写法，必须落回 red
    BOOST_CHECK_EQUAL(colors.ResolveChannel("#e61919", 0.01F), 0);
    // 0-255 写法同样可用
    BOOST_CHECK_EQUAL(colors.ResolveChannel("23,23,230", 0.05F), 1);
    // 差得太远就不是同一种颜色
    BOOST_CHECK(colors.ResolveChannel("#e61919", 0.001F) == ColoredMesh::kNoChannel);
    BOOST_CHECK(colors.ResolveChannel("#00ff00", 0.2F) == ColoredMesh::kNoChannel);
    BOOST_CHECK(colors.ResolveChannel("", 1.0F) == ColoredMesh::kNoChannel);
    BOOST_CHECK(colors.ResolveChannel("not a colour", 1.0F) == ColoredMesh::kNoChannel);
}

// 颜色字面量的三种写法：#rgb 缩写、#rrggbb、以及一到三个数值（大于 1 视为 0-255）。
BOOST_AUTO_TEST_CASE(colour_literals_cover_the_documented_forms)
{
    Eigen::Vector3f rgb;
    BOOST_CHECK(ColoredMesh::ParseColor("#f80", rgb));
    BOOST_CHECK_CLOSE(rgb.x(), 1.0F, 1.0);
    BOOST_CHECK_CLOSE(rgb.y(), 136.0F / 255.0F, 1.0);
    BOOST_CHECK_CLOSE(rgb.z(), 0.0F, 1.0);

    BOOST_CHECK(ColoredMesh::ParseColor("1a2b3c", rgb));
    BOOST_CHECK_CLOSE(rgb.x(), 26.0F / 255.0F, 1.0);
    BOOST_CHECK_CLOSE(rgb.y(), 43.0F / 255.0F, 1.0);
    BOOST_CHECK_CLOSE(rgb.z(), 60.0F / 255.0F, 1.0);

    BOOST_CHECK(ColoredMesh::ParseColor("0.25, 0.5, 0.75", rgb));
    BOOST_CHECK_CLOSE(rgb.x(), 0.25F, 1.0);
    BOOST_CHECK_CLOSE(rgb.z(), 0.75F, 1.0);

    // 单个数值是灰度，超出 [0,1] 的分量按 0-255 读
    BOOST_CHECK(ColoredMesh::ParseColor("0.4", rgb));
    BOOST_CHECK_CLOSE(rgb.x(), 0.4F, 1.0);
    BOOST_CHECK_CLOSE(rgb.y(), 0.4F, 1.0);
    BOOST_CHECK(ColoredMesh::ParseColor("255, 128, 0", rgb));
    BOOST_CHECK_CLOSE(rgb.y(), 128.0F / 255.0F, 1.0);
    // 只要最大分量大于 1，整串都按 0-255 解释；负分量夹回 0
    BOOST_CHECK(ColoredMesh::ParseColor("1.5, -0.2, 0.5", rgb));
    BOOST_CHECK_CLOSE(rgb.x(), 1.5F / 255.0F, 1.0);
    BOOST_CHECK_CLOSE(rgb.y(), 0.0F, 1.0);
    // 全在 [0,1] 内时按浮点分量读
    BOOST_CHECK(ColoredMesh::ParseColor("-0.2, 0.5, 1.0", rgb));
    BOOST_CHECK_CLOSE(rgb.x(), 0.0F, 1.0);
    BOOST_CHECK_CLOSE(rgb.y(), 0.5F, 1.0);
    BOOST_CHECK_CLOSE(rgb.z(), 1.0F, 1.0);

    BOOST_CHECK(!ColoredMesh::ParseColor("", rgb));
    BOOST_CHECK(!ColoredMesh::ParseColor("red", rgb));
    BOOST_CHECK(!ColoredMesh::ParseColor("1, 2, 3, 4", rgb));
    BOOST_CHECK(!ColoredMesh::ParseColor("#12g456", rgb));
}

// 水平上色面给出真实覆盖面积；竖直上色墙只给出“这一层有这种颜色”。
BOOST_AUTO_TEST_CASE(slab_coverage_sees_areas_and_vertical_walls)
{
    const TempText mtl("slab.mtl", kBoxMtl);
    const TempText obj("slab.obj", ColorBoxObj("hsba_colored_slab.mtl"));
    ColoredMesh colors;
    BOOST_REQUIRE(colors.Load(obj.string()));
    const int red = colors.FindChannel("red");
    const int blue = colors.FindChannel("blue");

    Eigen::Vector3f lo, hi;
    colors.BoundingBox(lo, hi);
    BOOST_CHECK_CLOSE(lo.z(), 0.0F, 1e-3);
    BOOST_CHECK_CLOSE(hi.z(), 6.0F, 1e-3);

    // 底面落在 [0,1) 带内：整个 6x6 截面都是 red
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(red, 0.0, 1.0)), 36.0, 1e-3);
    BOOST_CHECK(colors.ChannelSlabFootprint(blue, 0.0, 1.0).empty());
    BOOST_CHECK(!colors.ChannelCrossesSlab(blue, 0.0, 1.0));

    // [1,2) 带里 red 只剩竖直墙：覆盖区为空，但这一层确实“站着”这种颜色
    BOOST_CHECK(colors.ChannelSlabFootprint(red, 1.0, 2.0).empty());
    BOOST_CHECK(colors.ChannelCrossesSlab(red, 1.0, 2.0));

    // 顶面在 [5,6) 带内，blue 的墙也延伸到那里；red 完全够不着
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(blue, 5.0, 6.5)), 36.0, 1e-3);
    BOOST_CHECK(colors.ChannelCrossesSlab(blue, 5.0, 5.5));
    BOOST_CHECK(!colors.ChannelCrossesSlab(red, 5.0, 5.5));

    // 完全在模型之外的带既不覆盖也不穿过；退化输入一律拒绝
    BOOST_CHECK(!colors.ChannelCrossesSlab(red, 20.0, 21.0));
    BOOST_CHECK(colors.ChannelSlabFootprint(red, 20.0, 21.0).empty());
    BOOST_CHECK(colors.ChannelSlabFootprint(red, 1.0, 1.0).empty());
    BOOST_CHECK(!colors.ChannelCrossesSlab(ColoredMesh::kNoChannel, 0.0, 1.0));
}

// 几何变换后通道必须跟着走：放大改变覆盖面积，平移把颜色带进别的层。
BOOST_AUTO_TEST_CASE(transforms_move_the_colours_with_the_geometry)
{
    const TempText mtl("xform.mtl", kBoxMtl);
    const TempText obj("xform.obj", ColorBoxObj("hsba_colored_xform.mtl"));
    ColoredMesh colors;
    BOOST_REQUIRE(colors.Load(obj.string()));
    const int red = colors.FindChannel("red");
    BOOST_REQUIRE_EQUAL(colors.ChannelFaces(red).size(), 10u);

    colors.Scale(2.0F);
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 2);
    BOOST_CHECK_EQUAL(colors.ChannelFaces(red).size(), 10u);  // 缓存跟着面数走，不受缩放影响
    // 底面仍是 red 唯一有面积的部分：边长翻倍，面积四倍
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(red, 0.0, 1.0)), 144.0, 1e-2);

    colors.Translate(Eigen::Vector3f(0.0F, 0.0F, 3.0F));
    Eigen::Vector3f lo, hi;
    colors.BoundingBox(lo, hi);
    BOOST_CHECK_CLOSE(lo.z(), 3.0F, 1e-3);
    BOOST_CHECK_CLOSE(hi.z(), 15.0F, 1e-2);
    BOOST_CHECK(colors.ChannelSlabFootprint(red, 0.0, 1.0).empty());
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(red, 3.0, 4.0)), 144.0, 1e-2);
    // 绕 X 轴转 180 度后顶面翻到底下，通道数量与归属不变
    colors.Rotate(Eigen::Quaternionf(Eigen::AngleAxisf(3.14159265F, Eigen::Vector3f::UnitX())));
    BOOST_CHECK_EQUAL(colors.FaceChannel().size(), static_cast<std::size_t>(colors.Faces().rows()));
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(colors.FindChannel("blue"), -15.5, -14.5)), 144.0, 1.0);
}

// PLY 的面颜色被量化成 #rrggbb 通道名；同色的多个面共用一个通道。
BOOST_AUTO_TEST_CASE(ply_face_colours_merge_into_channels)
{
    const TempText ply("faces.ply", FaceColorPly());
    ColoredMesh colors;
    BOOST_REQUIRE_MESSAGE(colors.Load(ply.string()), "the coloured .ply did not load");
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 2);
    BOOST_CHECK_EQUAL(colors.Channels()[0].name, "#ff0000");
    BOOST_CHECK_EQUAL(colors.Channels()[1].name, "#00ff00");
    BOOST_CHECK_EQUAL(colors.Faces().rows(), 2);
    BOOST_CHECK_EQUAL(colors.ChannelFaces(0).size(), 1u);
    BOOST_CHECK_EQUAL(colors.ChannelFaces(1).size(), 1u);

    // 名字与色值两条路都走得通
    BOOST_CHECK_EQUAL(colors.ResolveChannel("#ff0000", 0.01F), 0);
    BOOST_CHECK_EQUAL(colors.ResolveChannel("0,255,0", 0.01F), 1);
    BOOST_CHECK(colors.FindChannel(Eigen::Vector3f(1.0F, 0.0F, 0.0F), 0.001F) == 0);
    BOOST_CHECK(colors.FindChannel(Eigen::Vector3f(0.0F, 0.0F, 1.0F), 0.3F) == ColoredMesh::kNoChannel);

    // 两个三角形合起来铺满 6x6 的正方形，red 只占一半
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(0, 0.0, 1.0)), 18.0, 1e-2);
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(1, 0.0, 1.0)), 18.0, 1e-2);
    BOOST_CHECK(!colors.ChannelCrossesSlab(0, 1.0, 2.0));
}

// 没有面颜色时退回顶点颜色：一个面的颜色取其三个顶点的均值。
BOOST_AUTO_TEST_CASE(ply_vertex_colours_are_averaged_per_face)
{
    const TempText ply("vertices.ply", VertexColorPly());
    ColoredMesh colors;
    BOOST_REQUIRE_MESSAGE(colors.Load(ply.string()), "the vertex-coloured .ply did not load");
    BOOST_CHECK(colors.HasColors());
    // 第一个三角形三个顶点全红，第二个混入一个蓝顶点 -> 两种颜色
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 2);
    BOOST_CHECK_EQUAL(colors.ChannelFaces(0).size(), 1u);
    BOOST_CHECK_EQUAL(colors.ChannelFaces(1).size(), 1u);
    const Eigen::Vector3f red = colors.ChannelColor(0);
    BOOST_CHECK_CLOSE(red.x(), 1.0F, 1.0);
    BOOST_CHECK_CLOSE(red.y(), 0.0F, 1.0);
    const Eigen::Vector3f mixed = colors.ChannelColor(1);
    BOOST_CHECK(mixed.x() > 0.5F);
    BOOST_CHECK(mixed.z() > 0.0F);
}

// 没有任何颜色的 .obj/.ply 仍是一次成功读取，只是通道表为空 —— 上色流水线据此保持原几何行为。
BOOST_AUTO_TEST_CASE(a_colourless_mesh_is_still_a_valid_mesh)
{
    const TempText obj("plain.obj",
                       "v 0 0 0\nv 6 0 0\nv 6 6 0\nv 0 6 0\nf 1 2 3 4\n");
    ColoredMesh colors;
    BOOST_REQUIRE(colors.Load(obj.string()));
    BOOST_CHECK_EQUAL(colors.Faces().rows(), 2);
    BOOST_CHECK(!colors.HasColors());
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 0);
    BOOST_CHECK(colors.FaceChannel().empty() ||
                colors.FaceChannel()[0] == ColoredMesh::kNoChannel);
    BOOST_CHECK(colors.ResolveChannel("red", 0.5F) == ColoredMesh::kNoChannel);
}

#ifdef USE_GLTF
// .glb：材质名成为通道名，baseColorFactor 成为通道颜色；节点变换与 y-up -> z-up 一起决定颜色所在的高度。
BOOST_AUTO_TEST_CASE(glb_materials_become_palette_channels)
{
    const float plane[18] = {-1.0F, 2.0F, -1.0F, 1.0F, 2.0F, -1.0F, 1.0F, 2.0F, 1.0F,
                             -1.0F, 2.0F, -1.0F, 1.0F, 2.0F, 1.0F, -1.0F, 2.0F, 1.0F};
    const TempText glb("box.glb", GlbContainer(kGlbMaterialJson, FloatBlock(plane)));

    ColoredMesh colors;
    BOOST_REQUIRE_MESSAGE(colors.Load(glb.string()), "the coloured .glb did not load");
    BOOST_CHECK_EQUAL(colors.SourcePath(), glb.string());
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 1);
    BOOST_CHECK_EQUAL(colors.FindChannel("RED"), 0);  // 材质名匹配不区分大小写
    const Eigen::Vector3f rgb = colors.ChannelColor(0);
    BOOST_CHECK_CLOSE(rgb.x(), 0.90F, 1.0);
    BOOST_CHECK_CLOSE(rgb.y(), 0.10F, 1.0);
    BOOST_CHECK_CLOSE(rgb.z(), 0.10F, 1.0);
    BOOST_CHECK_EQUAL(colors.Faces().rows(), 2);
    BOOST_CHECK_EQUAL(colors.FaceChannel().size(), 2u);
    BOOST_CHECK_EQUAL(colors.ChannelFaces(0).size(), 2u);

    // 平面在 glTF 里躺于 y=2，节点再沿 y 抬 3：换成 z-up 后必须整体停在 z=5，XY 仍是 2x2
    Eigen::Vector3f lo, hi;
    colors.BoundingBox(lo, hi);
    BOOST_CHECK_CLOSE(lo.z(), 5.0F, 1e-3);
    BOOST_CHECK_CLOSE(hi.z(), 5.0F, 1e-3);
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(0, 4.9, 5.1)), 4.0, 1e-2);
    BOOST_CHECK(colors.ChannelSlabFootprint(0, 0.0, 1.0).empty());
    BOOST_CHECK(!colors.ChannelCrossesSlab(0, 0.0, 1.0));
}

// .gltf：外部 .bin + COLOR_0 顶点色，无材质时面颜色取三顶点均值并量化成 #rrggbb 通道（与 .ply 同一规则）。
BOOST_AUTO_TEST_CASE(gltf_vertex_colours_are_quantized)
{
    const float plane[18] = {0.0F, 0.0F, 0.0F, 6.0F, 0.0F, 0.0F, 6.0F, 0.0F, 6.0F,
                             0.0F, 0.0F, 0.0F, 6.0F, 0.0F, 6.0F, 0.0F, 0.0F, 6.0F};
    std::string bin = FloatBlock(plane);
    const unsigned char faceColors[24] = {255, 0,   0,   255,  255, 0,   0,   255,
                                          255, 0,   0,   255,  255, 0,   0,   255,
                                          255, 0,   0,   255,  0,   0,   255, 255};
    bin.append(reinterpret_cast<const char*>(faceColors), sizeof(faceColors));

    const TempText data("vertex.bin", bin);
    const TempText gltf("vertex.gltf", GltfColorJson("hsba_colored_vertex.bin"));

    ColoredMesh colors;
    BOOST_REQUIRE_MESSAGE(colors.Load(gltf.string()), "the coloured .gltf did not load");
    BOOST_CHECK_EQUAL(colors.Faces().rows(), 2);
    BOOST_CHECK_EQUAL(colors.ChannelCount(), 2);
    BOOST_CHECK_EQUAL(colors.Channels()[0].name, "#ff0000");
    // 第二个面混进一个蓝顶点：(2/3, 0, 1/3) -> 0xaa/0x00/0x55
    BOOST_CHECK_EQUAL(colors.Channels()[1].name, "#aa0055");
    BOOST_CHECK_EQUAL(colors.ChannelFaces(0).size(), 1u);
    BOOST_CHECK_EQUAL(colors.ChannelFaces(1).size(), 1u);
    BOOST_CHECK_EQUAL(colors.ResolveChannel("#ff0000", 0.01F), 0);
    // 没有节点也要能读：几何直接取自 meshes
    BOOST_CHECK_CLOSE(TotalArea(colors.ChannelSlabFootprint(0, -0.1, 0.1)), 18.0, 1e-2);
}

// 既无材质也无 COLOR_0 的 glTF 仍是一次成功读取，只是通道表为空。
BOOST_AUTO_TEST_CASE(glb_without_colours_stays_a_colourless_mesh)
{
    const float plane[18] = {0.0F, 0.0F, 0.0F, 6.0F, 0.0F, 0.0F, 6.0F, 0.0F, 6.0F,
                             0.0F, 0.0F, 0.0F, 6.0F, 0.0F, 6.0F, 0.0F, 0.0F, 6.0F};
    const char* const json = R"({
  "asset": {"version": "2.0"},
  "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
  "buffers": [{"byteLength": 72}],
  "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 72}],
  "accessors": [{"bufferView": 0, "componentType": 5126, "count": 6, "type": "VEC3"}]
})";
    const TempText glb("plain.glb", GlbContainer(json, FloatBlock(plane)));

    ColoredMesh colors;
    BOOST_REQUIRE(colors.Load(glb.string()));
    BOOST_CHECK_EQUAL(colors.Faces().rows(), 2);
    BOOST_CHECK(!colors.HasColors());
    BOOST_CHECK(colors.ResolveChannel("red", 0.5F) == ColoredMesh::kNoChannel);
}
#endif

BOOST_AUTO_TEST_SUITE_END()
