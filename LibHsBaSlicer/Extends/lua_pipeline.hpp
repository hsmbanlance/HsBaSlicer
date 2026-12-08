/** @file lua_pipeline.hpp
 * @brief Fully Lua-driven custom pipeline C++ API: context/output types and run entry points.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_LIB_LUA_PIPELINE_HPP
#define HSBA_SLICER_LIB_LUA_PIPELINE_HPP

#include <functional>
#include <string>
#include <string_view>

#include "LibHsBaSlicer/export.h"

struct lua_State;

namespace HsBa::Slicer
{
/**
 * @brief Context for a fully Lua-driven custom pipeline run.
 *
 * Unlike the FDM/SLA/SLS pipelines (whose stage order is fixed in C++ with
 * optional per-stage Lua customization), the custom pipeline delegates the
 * *entire* workflow to a Lua entry function. The C++ side only builds a Lua
 * environment that exposes every pipeline building block through the global
 * `HsBa` table (model loading, slicing, support, fill, floor, path output,
 * packaging), and the Lua script decides which blocks to run and in which order.
 */
struct LuaPipelineContext
{
    std::string script;                       ///< Inline Lua source, executed first as a prelude (may be empty)
    std::string script_file;                  ///< Path to the Lua script file (may be empty)
    std::string entry_func = "run_pipeline";  ///< Name of the Lua entry function to call
    std::string config_json;                  ///< Free-form JSON string exposed as `pipeline_config`
    std::string output_path;                  ///< Default output path exposed as `output_path`
    std::string model_name;                   ///< Model name exposed as `model_name`
    std::string model_path;                   ///< Model file path exposed as `model_path`
    std::function<void(int, std::string_view)> progress_cb;  ///< Progress reporting hook
};

/**
 * @brief Output collected from a custom pipeline run.
 */
struct LuaPipelineOutput
{
    bool success = false;
    int total_layers = 0;       ///< Value set by the script via `HsBa.setLayers()`
    std::string output_path;    ///< Value set by the script via `HsBa.setOutputPath()`
    std::string result_string;  ///< String returned by the Lua entry function
    std::string error_message;  ///< Lua error / exception message on failure
};

/**
 * @brief Register the custom-pipeline Lua environment into an existing Lua state.
 *
 * Opens the standard libraries, installs the common AnyObject types and the
 * pooled 2D/3D/File registration functions (PolygonOperations, Support,
 * PolygonFill, PathOptimize, Zipper, Cipher, SQLite/MySQL/PostgreSQL adapters),
 * and creates the global `HsBa` operations table bound to @p ctx.
 *
 * @param L   Lua state (freshly created, not yet initialized).
 * @param ctx Pipeline context; must outlive the Lua state.
 * @param out Optional output object the script's progress writes are mirrored
 *            into (`setLayers` / `setOutputPath`).
 * @param run_state Optional caller-owned storage for the internal run state;
 *            it must outlive the Lua state. When null, a static fallback is
 *            used (convenient for single-threaded standalone embedding).
 */
HSBA_SLICER_LIB_API void SetupLuaPipelineEnvironment(lua_State* L, LuaPipelineContext& ctx, LuaPipelineOutput* out,
                                                     void* run_state = nullptr);

/**
 * @brief Run a fully Lua-driven pipeline.
 *
 * Creates a Lua state, sets up the environment (see
 * `SetupLuaPipelineEnvironment`), executes `ctx.script` / `ctx.script_file`,
 * then calls the entry function `ctx.entry_func`. The entry function may return
 * a string, which is reported back through `LuaPipelineOutput::result_string`.
 *
 * @param ctx Pipeline context.
 * @return Run result; on failure `error_message` carries the Lua error.
 */
HSBA_SLICER_LIB_API LuaPipelineOutput RunLuaPipeline(const LuaPipelineContext& ctx);

/**
 * @brief Bridge to the process Lua policy store, exported by the image that creates the Lua states.
 *
 * utils/LuaSandbox.hpp keeps the policy in an inline function-local object, which means one copy per
 * binary image. Every `lua_State` of a pipeline run is created inside this library (2D, paths, meshmodel,
 * support and Extends are static libraries linked into it), so the copy the pipeline consults lives here,
 * and a host in another image - the DllHsBaSlicer C ABI, the REST server executable - has to reach it
 * through these functions instead of configuring a copy nothing reads. A build with
 * BUILD_SHARED_LIBS=OFF collapses the images into one and the indirection costs nothing.
 *
 * @{
 */

/**
 * @brief Set the policy of this process, as the C ABI of DllHsBaSlicer forwards to it.
 * @param policy Name ("open"/"standard"/"strict") or the decimal flag value; NULL/"" leaves the flags alone.
 * @param preset_dirs ';' separated host directories replacing the preset list; NULL/"" leaves it alone.
 * @return 0 when accepted, -1 when the policy names nothing recognised (nothing changes then).
 */
HSBA_SLICER_LIB_API int SetLuaPipelinePolicy(const char* policy, const char* preset_dirs);

/** @brief The flag bits in force for scripts that are not host presets. */
HSBA_SLICER_LIB_API int GetLuaPipelinePolicyFlags();

/** @brief The policy as a name: static literal ("open"/"standard"/"strict"/"custom"), never NULL. */
HSBA_SLICER_LIB_API const char* GetLuaPipelinePolicyName();

/** @brief How many host preset directories are registered. */
HSBA_SLICER_LIB_API int GetLuaPipelinePresetDirCount();

/** @brief Append one host preset directory (NULL/"" ignored). */
HSBA_SLICER_LIB_API void AddLuaPipelinePresetDir(const char* dir);

/** @brief Mark a directory as never trusted, whatever the preset list says (NULL/"" ignored). */
HSBA_SLICER_LIB_API void AddLuaPipelineDeniedDir(const char* dir);
/** @}
 */

}  // namespace HsBa::Slicer

#endif  // !HSBA_SLICER_LIB_LUA_PIPELINE_HPP
