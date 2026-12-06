/** @file lua_policy.h
 * @brief C ABI for the Lua security policy: what a restricted process takes away from request-supplied
 *        scripts, and which directories hold host preset scripts that keep full access.
 * @author HsBa
 *
 * The pipeline configs are filled in by whoever submits the job, so the policy is deliberately not a
 * config field: it is set by the host once, before any job runs. A single-machine consumer of this DLL
 * that never calls these functions keeps the behaviour of every previous build - the policy defaults to
 * HSBA_LUA_R_NONE, which opens every standard library and registers every binding as before.
 */
#pragma once
#ifndef HSBA_SLICER_LUA_POLICY_H
#define HSBA_SLICER_LUA_POLICY_H

#include "dllexport.h"

/// @brief No restriction: the pre-policy behaviour (the default of every build).
#define HSBA_LUA_POLICY_NONE 0
/// @brief Do not open os/io/debug/package, so no os.execute, no io library, no require, no loadlib.
#define HSBA_LUA_POLICY_STD (1 << 0)
/// @brief Confine HsBa.readFile/writeFile to the working directories of the run.
#define HSBA_LUA_POLICY_FS (1 << 1)
/// @brief Confine Zipper/Bit7z AddFile/Save to the working directories of the run.
#define HSBA_LUA_POLICY_PACK (1 << 2)
/// @brief Do not register the SQLite/MySQL/PostgreSQL adapters or ParamStore into the environment.
#define HSBA_LUA_POLICY_DB (1 << 3)
/// @brief Do not register the runtime DLL loader (complements the compile time HSBA_NO_DLL_LOADER).
#define HSBA_LUA_POLICY_DLL (1 << 4)
/// @brief What HsBaSlicerRestServer uses by default: STD | FS | PACK.
#define HSBA_LUA_POLICY_STANDARD (HSBA_LUA_POLICY_STD | HSBA_LUA_POLICY_FS | HSBA_LUA_POLICY_PACK)
/// @brief Standard plus the database and plugin-loading surfaces.
#define HSBA_LUA_POLICY_STRICT (HSBA_LUA_POLICY_STANDARD | HSBA_LUA_POLICY_DB | HSBA_LUA_POLICY_DLL)

#if __cplusplus
extern "C"
{
#endif  // __cplusplus

    /**
     * @brief Set the process-wide Lua policy.
     *
     * Call this once at startup, before the first pipeline run: a state built afterwards picks the new
     * value up, one already running does not. Host preset scripts - paths inside preset_dirs - keep every
     * library even while the process is restricted, which is what lets a deployment run its own pipeline
     * scripts at full power while request bodies stay confined. Inline Lua text is never a preset script:
     * a run that carries both a preset path and inline text is confined as a whole, because both execute
     * in one interpreter.
     * @param policy "open", "standard", "strict", or the decimal value of the flag bits above; NULL or ""
     *               means "leave the flags as they are".
     * @param preset_dirs Semicolon separated host script directories replacing the current list; NULL or ""
     *                    leaves the list untouched. Use HsBaAddLuaPresetDir to append instead.
     * @return 0 when accepted, -1 when the policy name is not recognised (nothing changes then).
     */
    HSBA_SLICER_API int HsBaSetLuaPolicy(const char* policy, const char* preset_dirs);

    /**
     * @brief Append one host preset directory, so scripts under it are treated as trusted code.
     * @param dir Directory path; NULL or "" is ignored.
     */
    HSBA_SLICER_API void HsBaAddLuaPresetDir(const char* dir);

    /**
     * @brief Mark a directory as never trusted, whatever the preset list says.
     *
     * The REST upload pool needs this: a caller can upload a .lua file and then name its absolute path as
     * pipeline_lua_script, so uploaded bytes must not be promotable to a preset script.
     * @param dir Directory path; NULL or "" is ignored.
     */
    HSBA_SLICER_API void HsBaAddLuaDeniedDir(const char* dir);

    /**
     * @brief The flag bits currently in force for non-preset scripts.
     * @return The policy flags, HSBA_LUA_POLICY_NONE when nothing is restricted.
     */
    HSBA_SLICER_API int HsBaGetLuaPolicyFlags(void);

    /**
     * @brief The name of the current policy, for a capability field in a status document.
     * @return Static text: "open", "standard", "strict" or "custom". Never NULL.
     */
    HSBA_SLICER_API const char* HsBaGetLuaPolicyName(void);

    /**
     * @brief How many host preset directories are registered.
     * @return The count, 0 when every script a caller can name is confined.
     */
    HSBA_SLICER_API int HsBaGetLuaPresetDirCount(void);

#if __cplusplus
}
#endif  // __cplusplus

#endif  // !HSBA_SLICER_LUA_POLICY_H
