/** @file coating_export.cpp
 * @brief Implementation of the coating robot-program writer and the per-level mask renderer.
 * @author HsBa
 */
#include "coating_export.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "2D/ImageToPolygons.hpp"
#include "base/encoding_convert.hpp"
#include "base/error.hpp"
#include "paths/robotpath.hpp"

namespace HsBa::Slicer
{

namespace
{

constexpr double kDefaultMaskPixel = 0.2;  ///< mm per mask pixel when the caller asks for 0
constexpr int kMaxMaskDimension = 8192;    ///< guard so a stray unit cannot allocate gigabytes
constexpr std::size_t kMaxChannelDirBytes = 48;  ///< palette names are author-supplied, keep dirs short

/// @brief Directory-safe form of a palette name; material names are free text from a .mtl file.
std::string ChannelDirName(std::string_view name, std::size_t index)
{
    std::string safe;
    safe.reserve(name.size());
    for (const char ch : name)
    {
        const unsigned char c = static_cast<unsigned char>(ch);
        // Bytes above 0x7f are kept: a valid UTF-8 sequence can never contain a path separator.
        if (std::isalnum(c) != 0 || ch == '_' || ch == '-' || c >= 0x80)
        {
            safe.push_back(ch);
        }
    }
    if (safe.size() > kMaxChannelDirBytes)
    {
        safe.resize(kMaxChannelDirBytes);
    }
    return safe.empty() ? std::format("ch{:02d}", index) : std::format("ch{:02d}-{}", index, safe);
}

/// @brief Escape a free-form palette name for the manifest JSON.
std::string JsonEscape(std::string_view text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (const char ch : text)
    {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c)
        {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out += (c < 0x20) ? std::format("\\u{:04x}", c) : std::string(1, ch); break;
        }
    }
    return out;
}

/// @brief Map the free-form brand text of the config onto the robot language enum.
/// Unknown spellings fall back to ABB, the default the WAAM export uses too.
RLType BrandToRLType(std::string_view brand)
{
    std::string lowered;
    lowered.reserve(brand.size());
    for (const char c : brand)
    {
        lowered.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lowered == "kuka")
    {
        return RLType::Kuka;
    }
    if (lowered == "fanuc")
    {
        return RLType::Fanuc;
    }
    return RLType::Abb;
}

/// @brief Axis-aligned bounds of one level's contours; false when it holds no point.
bool ContourBounds(const PolygonsD& polys, double& min_x, double& min_y, double& max_x, double& max_y)
{
    bool found = false;
    for (const PolygonD& poly : polys)
    {
        for (const Point2D& pt : poly)
        {
            if (!found)
            {
                min_x = max_x = pt.x;
                min_y = max_y = pt.y;
                found = true;
            }
            else
            {
                min_x = std::min(min_x, pt.x);
                min_y = std::min(min_y, pt.y);
                max_x = std::max(max_x, pt.x);
                max_y = std::max(max_y, pt.y);
            }
        }
    }
    return found;
}

}  // namespace

HSBA_SLICER_LIB_API bool SaveCoatingProgram(const CoatingProgram& program, const std::string& output_path,
                                            const std::string& lua_script, std::string* error_out)
{
    try
    {
        if (program.paths.empty())
        {
            if (error_out)
            {
                *error_out = "coating program has no gun passes";
            }
            return false;
        }

        RobotPath path(BrandToRLType(program.brand));
        bool any = false;
        for (const std::vector<Eigen::Vector3f>& pass : program.paths)
        {
            if (pass.size() < 2)
            {
                continue;  // a single point is a dwell, not a pass; skip rather than emit a jump
            }
            any = true;
            RLPoint approach;
            approach.end = {pass.front().x(), pass.front().y(), pass.front().z()};
            approach.middle = {};
            approach.velocity = program.travel_velocity;
            approach.type = RLPointType::MoveJ;
            approach.programIndex = 0;
            path.push_back(approach);

            for (const Eigen::Vector3f& pt : pass)
            {
                RLPoint spray;
                spray.end = {pt.x(), pt.y(), pt.z()};
                spray.middle = {};
                spray.velocity = program.spray_velocity;
                spray.type = RLPointType::MoveL;
                spray.programIndex = 0;
                path.push_back(spray);
            }
        }
        if (!any)
        {
            if (error_out)
            {
                *error_out = "no coating pass is long enough to spray";
            }
            return false;
        }

        const std::filesystem::path out = utf8_to_path(output_path);
        if (lua_script.empty())
        {
            path.Save(out);
        }
        else
        {
            path.Save(out, utf8_to_path(lua_script), std::string_view("export_coating"));
        }
        return true;
    }
    catch (const RuntimeError& e)
    {
        if (error_out)
        {
            *error_out = e.what();
        }
        return false;
    }
}

HSBA_SLICER_LIB_API bool WriteCoatingMasks(const std::vector<PolygonsD>& masks, const std::vector<float>& zs,
                                           const std::string& mask_dir, double pixel_size, int* written,
                                           std::string* error_out)
{
    try
    {
        if (mask_dir.empty())
        {
            if (error_out)
            {
                *error_out = "no mask directory given";
            }
            return false;
        }
        const double pixel = pixel_size > 0.0 ? pixel_size : kDefaultMaskPixel;

        const std::filesystem::path dir = utf8_to_path(mask_dir);
        std::filesystem::create_directories(dir);

        int count = 0;
        for (std::size_t i = 0; i < masks.size(); ++i)
        {
            double min_x = 0.0;
            double min_y = 0.0;
            double max_x = 0.0;
            double max_y = 0.0;
            // A level with nothing coated yields no image. The file name carries the level index
            // rather than a running count, so the consumer can still line masks up with heights.
            if (!ContourBounds(masks[i], min_x, min_y, max_x, max_y))
            {
                continue;
            }
            const int width = std::clamp(static_cast<int>(std::ceil((max_x - min_x) / pixel)) + 1, 1,
                                         kMaxMaskDimension);
            const int height = std::clamp(static_cast<int>(std::ceil((max_y - min_y) / pixel)) + 1, 1,
                                          kMaxMaskDimension);
            const std::string name = std::format("layer_{:04d}.png", i);
            // Encoded in memory and written through the wide path: ToImage takes a narrow string,
            // which on Windows would round-trip the caller's UTF-8 directory through the ANSI code
            // page and mangle a non-ASCII output path.
            std::string buffer;
            if (!ToImageBuffer(masks[i], width, height, pixel, ".png", buffer) || buffer.empty())
            {
                if (error_out)
                {
                    *error_out = "failed to render the mask of level " + std::to_string(i) + " at z="
                                 + (i < zs.size() ? std::to_string(zs[i]) : std::string("unknown"));
                }
                if (written)
                {
                    *written = count;
                }
                return false;
            }
            std::ofstream ofs(dir / name, std::ios::binary);
            if (!ofs)
            {
                if (error_out)
                {
                    *error_out = "failed to write the mask file " + (dir / name).string();
                }
                if (written)
                {
                    *written = count;
                }
                return false;
            }
            ofs.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            ++count;
        }
        if (written)
        {
            *written = count;
        }
        return true;
    }
    catch (const std::exception& e)
    {
        // std::filesystem failures are outside the project hierarchy, and this entry point is
        // reached from the pipeline kernel, which only ever catches the RuntimeError family.
        if (error_out)
        {
            *error_out = std::string("mask export failed: ") + e.what();
        }
        if (written)
        {
            *written = 0;
        }
        return false;
    }
}

HSBA_SLICER_LIB_API bool WriteCoatingChannelMasks(const std::vector<CoatingMaskChannel>& channels,
                                                  const std::vector<float>& zs, const std::string& mask_dir,
                                                  double pixel_size, int* written, std::string* error_out)
{
    if (written)
    {
        *written = 0;
    }
    if (mask_dir.empty())
    {
        if (error_out)
        {
            *error_out = "no mask directory given";
        }
        return false;
    }
    if (channels.empty())
    {
        return true;  // nothing colour-separated to deliver
    }

    const std::filesystem::path parent = utf8_to_path(mask_dir);
    std::string manifest;
    manifest += "{\n  \"channels\": [\n";
    int total = 0;
    for (std::size_t i = 0; i < channels.size(); ++i)
    {
        const CoatingMaskChannel& channel = channels[i];
        const std::string dir_name = ChannelDirName(channel.name, i);
        int channel_written = 0;
        std::string channel_error;
        if (!WriteCoatingMasks(channel.levels, zs, path_to_utf8(parent / dir_name), pixel_size, &channel_written,
                               &channel_error))
        {
            if (error_out)
            {
                *error_out = "channel '" + channel.name + "': " + channel_error;
            }
            if (written)
            {
                *written = total;
            }
            return false;
        }
        total += channel_written;
        if (i > 0)
        {
            manifest += ",\n";
        }
        manifest += std::format("    {{\"name\": \"{}\", \"dir\": \"{}\", \"rgb\": [{}, {}, {}], \"levels\": {}, "
                                "\"images\": {}}}",
                                JsonEscape(channel.name), JsonEscape(dir_name), channel.r, channel.g, channel.b,
                                channel.levels.size(), channel_written);
    }
    manifest += "\n  ]\n}\n";

    const std::filesystem::path manifest_path = parent / "channels.json";
    std::ofstream ofs(manifest_path, std::ios::binary);
    if (!ofs)
    {
        if (error_out)
        {
            *error_out = "failed to write the channel manifest " + path_to_utf8(manifest_path);
        }
        if (written)
        {
            *written = total;
        }
        return false;
    }
    ofs.write(manifest.data(), static_cast<std::streamsize>(manifest.size()));
    ofs.close();
    if (!ofs)
    {
        if (error_out)
        {
            *error_out = "failed to write the channel manifest " + path_to_utf8(manifest_path);
        }
        if (written)
        {
            *written = total;
        }
        return false;
    }
    if (written)
    {
        *written = total;
    }
    return true;
}

}  // namespace HsBa::Slicer
