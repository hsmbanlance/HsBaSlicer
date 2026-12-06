/** @file lua_policy.cpp
 * @brief Implementation of the Lua security policy C ABI.
 * @author HsBa
 *
 * The state this ABI configures is not owned by this image. utils/LuaSandbox.hpp keeps the policy in an
 * inline function-local object - one copy per binary image - and every lua_State of a run is created inside
 * LibHsBaSlicer, the image that has the static modules (2D, meshmodel, paths, support, Extends) linked in.
 * DllHsBaSlicer is a separate image, so writing the store here would configure a copy nothing ever reads:
 * each function therefore forwards to the exported bridge in LibHsBaSlicer/Extends/lua_pipeline.hpp.
 * With BUILD_SHARED_LIBS=OFF both live in one image and the bridge is a plain call.
 *
 * A host that links the header into its own executable and calls SetLuaPolicy() directly configures its own
 * copy, which is exactly why the C ABI is the supported way to set the policy for a pipeline library.
 */
#include "lua_policy.h"

#include "LibHsBaSlicer/Extends/lua_pipeline.hpp"

extern "C"
{
    HSBA_SLICER_API int HsBaSetLuaPolicy(const char* policy, const char* preset_dirs)
    {
        return HsBa::Slicer::SetLuaPipelinePolicy(policy, preset_dirs);
    }

    HSBA_SLICER_API void HsBaAddLuaPresetDir(const char* dir)
    {
        HsBa::Slicer::AddLuaPipelinePresetDir(dir);
    }

    HSBA_SLICER_API void HsBaAddLuaDeniedDir(const char* dir)
    {
        HsBa::Slicer::AddLuaPipelineDeniedDir(dir);
    }

    HSBA_SLICER_API int HsBaGetLuaPolicyFlags(void)
    {
        return HsBa::Slicer::GetLuaPipelinePolicyFlags();
    }

    HSBA_SLICER_API const char* HsBaGetLuaPolicyName(void)
    {
        // The bridge answers with a literal, so the pointer stays alive for the caller.
        return HsBa::Slicer::GetLuaPipelinePolicyName();
    }

    HSBA_SLICER_API int HsBaGetLuaPresetDirCount(void)
    {
        return HsBa::Slicer::GetLuaPipelinePresetDirCount();
    }
}
