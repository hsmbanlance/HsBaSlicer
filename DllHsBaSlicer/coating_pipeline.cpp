/**
 * @brief C ABI adapter for the coating post-processing pipeline.
 *
 * The COATING stage logic lives in the Lib kernel (LibHsBaSlicer/Pipeline/coating_pipeline.cpp),
 * which both the C ABI and the C++20 module call. This file only validates C arguments, wraps the C
 * progress callback into the kernel's native hooks, converts the native output into the malloc-owned
 * C result and stores the captured level geometry into the Dll snapshot pool to obtain a geometry_id.
 * @author HsBa
 */
#include "coating_pipeline.h"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "LibHsBaSlicer/Pipeline/coating_pipeline.hpp"
#include "geometry_store.hpp"
#include "job_control.h"

namespace HsBa::Slicer::Pipeline
{
namespace
{

// RAII guard: ensures malloc-allocated C strings are freed on exception/early return.
struct OwnedCString
{
    char* data = nullptr;

    OwnedCString() = default;
    explicit OwnedCString(const std::string& str)
    {
        if (!str.empty())
        {
            data = static_cast<char*>(std::malloc(str.size() + 1));
            if (data)
            {
                std::memcpy(data, str.c_str(), str.size() + 1);
            }
        }
    }

    OwnedCString(const OwnedCString&) = delete;
    OwnedCString& operator=(const OwnedCString&) = delete;

    OwnedCString(OwnedCString&& other) noexcept : data(std::exchange(other.data, nullptr)) {}
    OwnedCString& operator=(OwnedCString&& other) noexcept
    {
        if (this != &other)
        {
            std::free(data);
            data = std::exchange(other.data, nullptr);
        }
        return *this;
    }

    ~OwnedCString() { std::free(data); }

    char* release() { return std::exchange(data, nullptr); }
};

HsBaCoatingPipelineResult_t ToCResult(const HsBa::Slicer::Kernel::CoatingOutput& out)
{
    OwnedCString output_path(out.export_path);
    OwnedCString error(out.error);
    OwnedCString mask_dir(out.mask_dir);

    long long geometry_id = 0;
    if (out.geometry.valid)
    {
        geometry_id = CaptureLayerGeometry(HSBA_PIPELINE_COATING, out.geometry.outlines, out.geometry.fills,
                                           out.geometry.supports, out.geometry.zs, out.geometry.path_xyz);
    }

    HsBaCoatingPipelineResult_t cr{};
    cr.success = out.success ? 1 : 0;
    cr.total_layers = out.total_layers;
    cr.output_path = output_path.release();
    cr.error_message = error.release();
    cr.elapsed_seconds = out.elapsed_seconds;
    cr.zone_count = out.zone_count;
    cr.coat_volume = out.coat_volume;
    cr.mask_dir = mask_dir.release();
    cr.geometry_id = geometry_id;
    cr.color_channel_count = out.color_channel_count;
    return cr;
}

/// @brief Result of a run that never reached the kernel, used for argument and foreign-exception failures.
HsBaCoatingPipelineResult_t ToCError(const std::string& message)
{
    OwnedCString error(message);

    HsBaCoatingPipelineResult_t cr{};
    cr.success = 0;
    cr.error_message = error.release();
    return cr;
}

// Bridges the C progress callback into the kernel's native std::function hook.
HsBa::Slicer::Kernel::Hooks MakeHooks(HsBaCoatingProgressCallback callback, void* user_data)
{
    HsBa::Slicer::Kernel::Hooks hooks;
    if (callback)
    {
        hooks.progress = [callback, user_data](int percent, std::string_view stage)
        {
            std::string text(stage);
            callback(percent, text.c_str(), user_data);
        };
    }
    return hooks;
}

// Carries the caller's result callback across the job thread boundary.
struct CoatingAsyncThunk
{
    HsBaCoatingResultCallback callback = nullptr;
    void* user_data = nullptr;
};

/**
 * @brief Job completion hook of HsBaRunCoatingPipelineAsync.
 *
 * The job owns the result struct and its strings and releases both as soon as this callback
 * returns, so the snapshot the callback receives is borrowed: reading it is fine, passing it to
 * HsBaFreeCoatingPipelineResult is a double free. HsBaFreeCoatingPipelineResult belongs to the
 * synchronous entry, which hands the caller a struct nobody else will release.
 */
void DeliverCoatingResult(void* typed_result, void* thunk)
{
    const std::unique_ptr<CoatingAsyncThunk> owned(static_cast<CoatingAsyncThunk*>(thunk));
    if (owned->callback && typed_result)
    {
        owned->callback(*static_cast<HsBaCoatingPipelineResult_t*>(typed_result), owned->user_data);
    }
}

}  // namespace

}  // namespace HsBa::Slicer::Pipeline

// ========== C API ==========

HSBA_SLICER_API HsBaCoatingPipelineConfig_t HsBaCreateDefaultCoatingConfig(void)
{
    return HsBaCoatingConfigDefault();
}

HSBA_SLICER_API HsBaCoatingPipelineResult_t HsBaRunCoatingPipeline(const HsBaCoatingPipelineConfig_t* config,
                                                                  HsBaCoatingProgressCallback callback,
                                                                  void* user_data)
{
    if (!config)
    {
        return HsBa::Slicer::Pipeline::ToCError("null configuration");
    }
    try
    {
        auto hooks = HsBa::Slicer::Pipeline::MakeHooks(callback, user_data);
        auto out = HsBa::Slicer::Kernel::RunCoating(*config, hooks);
        return HsBa::Slicer::Pipeline::ToCResult(out);
    }
    catch (const std::exception& e)
    {
        // The kernel turns its own failure taxonomy into a result; anything reaching here is a
        // foreign exception escaping a backend, which must not cross the C boundary.
        return HsBa::Slicer::Pipeline::ToCError(std::string("Pipeline error: ") + e.what());
    }
}

HSBA_SLICER_API void HsBaRunCoatingPipelineAsync(const HsBaCoatingPipelineConfig_t* config,
                                                HsBaCoatingProgressCallback callback, void* user_data,
                                                HsBaCoatingResultCallback result_callback, void* result_user_data)
{
    // Delegate to the job machinery: the configuration is deep-copied, so neither config nor
    // its strings have to outlive this call, and the caller is not blocked any more.
    auto* thunk = new HsBa::Slicer::Pipeline::CoatingAsyncThunk();
    thunk->callback = result_callback;
    thunk->user_data = result_user_data;
    HsBa::Slicer::Pipeline::SubmitLegacyJob(HSBA_PIPELINE_COATING, config, callback, user_data,
                                           &HsBa::Slicer::Pipeline::DeliverCoatingResult, thunk);
}

HSBA_SLICER_API void HsBaFreeCoatingPipelineResult(HsBaCoatingPipelineResult_t* result)
{
    if (!result)
    {
        return;
    }
    std::free(std::exchange(result->output_path, nullptr));
    std::free(std::exchange(result->error_message, nullptr));
    std::free(std::exchange(result->mask_dir, nullptr));
}
