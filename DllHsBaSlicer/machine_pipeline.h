/**
 * @brief C ABI for the subtractive post-processing pipeline (grind/mill of a printed part).
 *
 * The stage logic lives in the Lib kernel (LibHsBaSlicer/Pipeline/machine_pipeline.hpp); this
 * header only publishes the C entries that marshal a config in and a malloc-owned result out.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_MACHINE_PIPELINE_H
#define HSBA_SLICER_MACHINE_PIPELINE_H

#include "dllexport.h"
#include "pipelinetypes/pipeline_types.h"

#ifdef __cplusplus
extern "C"
{
#endif  // __cplusplus

    /**
     * @brief Create subtractive post-processing config with default values.
     * @return Default configuration struct.
     */
    HSBA_SLICER_API HsBaMachinePipelineConfig_t HsBaCreateDefaultMachineConfig(void);

    /**
     * @brief Run the subtractive post-processing pipeline synchronously.
     *
     * Pipeline: LoadModel -> Align -> Remesh -> Stock -> Toolpath -> WriteFile
     *
     * The measured point cloud is rebuilt into a mesh, differenced against the target CAD to
     * obtain the material that must be removed, and that band is machined level by level. When
     * no scan is given the nominal allowance around the target is machined instead, so a host can
     * still get a usable program for a known-good print.
     *
     * @param config Pipeline configuration (all string fields may be NULL).
     * @param callback Progress callback (can be NULL).
     * @param user_data Callback user data (can be NULL).
     * @return Pipeline result, call HsBaFreeMachinePipelineResult to release after use.
     */
    HSBA_SLICER_API HsBaMachinePipelineResult_t HsBaRunMachinePipeline(const HsBaMachinePipelineConfig_t* config,
                                                                      HsBaMachineProgressCallback callback,
                                                                      void* user_data);

    /**
     * @brief Run the subtractive post-processing pipeline asynchronously (non-blocking).
     *
     * @param config Pipeline configuration (all string fields may be NULL).
     * @param callback Progress callback (can be NULL).
     * @param user_data Callback user data (can be NULL).
     * @param result_callback Completion callback receiving result (must not be NULL). The result is
     *                        borrowed: the job releases the struct and its strings when the callback
     *                        returns, so the callback must not call HsBaFreeMachinePipelineResult.
     * @param result_user_data Result callback user data (can be NULL).
     */
    HSBA_SLICER_API void HsBaRunMachinePipelineAsync(const HsBaMachinePipelineConfig_t* config,
                                                    HsBaMachineProgressCallback callback, void* user_data,
                                                    HsBaMachineResultCallback result_callback,
                                                    void* result_user_data);

    /**
     * @brief Free memory allocated in subtractive post-processing result.
     *
     * Only for a result returned by HsBaRunMachinePipeline; the async completion callback gets a
     * borrowed copy that the job frees for the caller.
     * @param result Result to free.
     */
    HSBA_SLICER_API void HsBaFreeMachinePipelineResult(HsBaMachinePipelineResult_t* result);

#ifdef __cplusplus
}  // extern "C"
#endif  // __cplusplus

#endif  // !HSBA_SLICER_MACHINE_PIPELINE_H
