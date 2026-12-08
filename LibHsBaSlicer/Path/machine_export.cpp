/** @file machine_export.cpp
 * @brief Implementation of the subtractive tool-path writer (G-code/NC) with Lua post-processing.
 * @author HsBa
 */
#include "machine_export.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "base/encoding_convert.hpp"
#include "base/error.hpp"
#include "paths/pointspath.hpp"

namespace HsBa::Slicer
{

namespace
{

/// @brief Emit one point of a pass: rapid while still above the level, cutting feed once on it.
void AppendMove(PointsPath& path, const Eigen::Vector3f& from, const Eigen::Vector3f& to, bool cutting,
                float travel_feed, float cut_feed, float plunge_feed)
{
    GPoint gp;
    gp.type = cutting ? GcodeType::G1 : GcodeType::G0;
    gp.p1 = {to.x(), to.y(), to.z()};
    gp.center = {};
    // The first move of a pass drops onto the level: that is a plunge, not a traverse.
    const bool plunging = cutting && std::abs(to.z() - from.z()) > 1e-4F;
    gp.velocity = cutting ? (plunging ? plunge_feed : cut_feed) : travel_feed;
    // Extrusion has no meaning for a subtractive tool; the post-processor may drop the word.
    gp.extrusion = 0.0;
    path.push_back(gp);
}

}  // namespace

HSBA_SLICER_LIB_API bool SaveMachinePath(const MachineToolPath& plan, const std::string& output_path,
                                         const std::string& post_process_lua, std::string* error_out)
{
    try
    {
        if (plan.layers.empty())
        {
            if (error_out)
            {
                *error_out = "machine tool path has no levels";
            }
            return false;
        }

        // Retract above the highest level so travel moves never drag across the part.
        float top = plan.layers.front().z;
        for (const MachineLayerPass& layer : plan.layers)
        {
            top = std::max(top, layer.z);
        }
        const float clearance = top + (plan.rapid_height > 0.0F ? plan.rapid_height : 5.0F);

        PointsPath path(GCodeUnits::mm, {0.0F, 0.0F, clearance});
        for (const MachineLayerPass& layer : plan.layers)
        {
            Eigen::Vector3f cursor{0.0F, 0.0F, clearance};
            for (const std::vector<Eigen::Vector3f>& pass : layer.passes)
            {
                if (pass.size() < 2)
                {
                    continue;
                }
                // Travel in the clearance plane, then plunge at the pass start.
                AppendMove(path, cursor, {pass.front().x(), pass.front().y(), clearance}, false, plan.travel_feed,
                           plan.cut_feed, plan.plunge_feed);
                cursor = {pass.front().x(), pass.front().y(), clearance};
                for (const Eigen::Vector3f& pt : pass)
                {
                    AppendMove(path, cursor, pt, true, plan.travel_feed, plan.cut_feed, plan.plunge_feed);
                    cursor = pt;
                }
            }
            // Lift between levels so the next plunge is unambiguous.
            AppendMove(path, cursor, {cursor.x(), cursor.y(), clearance}, false, plan.travel_feed, plan.cut_feed,
                       plan.plunge_feed);
        }

        const std::filesystem::path out = utf8_to_path(output_path);
        if (post_process_lua.empty())
        {
            path.Save(out);
            return true;
        }

        // The inline-script contract hands the whole program back as text; an empty answer means the
        // script neither returned a string nor set `result`, and writing that out would silently
        // produce an empty machine file.
        const std::string text = path.ToString(std::string_view(post_process_lua));
        if (text.empty())
        {
            if (error_out)
            {
                *error_out =
                    "the post-process Lua script returned no program text "
                    "(read the global `points`, then return the G-code string or set `result`)";
            }
            return false;
        }
        std::ofstream ofs(out, std::ios::binary);
        if (!ofs)
        {
            if (error_out)
            {
                *error_out = "failed to write tool path file: " + output_path;
            }
            return false;
        }
        ofs << text;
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

}  // namespace HsBa::Slicer
