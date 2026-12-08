/**
 * @brief C ABI for the coating post-processing pipeline (paint / plating / inkjet).
 *
 * The stage logic lives in the Lib kernel (LibHsBaSlicer/Pipeline/coating_pipeline.hpp); this
 * header only publishes the C entries that marshal a config in and a malloc-owned result out.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_COATING_PIPELINE_H
#define HSBA_SLICER_COATING_PIPELINE_H

#include "dllexport.h"
#include "pipelinetypes/pipeline_types.h"

#ifdef __cplusplus
extern "C"
{
#endif  // __cplusplus

    /**
     * @brief Create coating post-processing config with default values.
     * @return Default configuration struct.
     */
    HSBA_SLICER_API HsBaCoatingPipelineConfig_t HsBaCreateDefaultCoatingConfig(void);

    /**
     * @brief Run the coating post-processing pipeline synchronously.
     *
     * Pipeline: LoadModel -> Zone -> (plating shell offset) -> Spray -> Export
     *
     * The part is partitioned into height-bounded zones and followed by conformal gun paths at the
     * configured standoff. The deliverables are one robot program plus, when requested, one raster
     * mask image per coating level written next to it.
     *
     * @param config Pipeline configuration (all string fields may be NULL).
     * @param callback Progress callback (can be NULL).
     * @param user_data Callback user data (can be NULL).
     * @return Pipeline result, call HsBaFreeCoatingPipelineResult to release after use.
     */
    HSBA_SLICER_API HsBaCoatingPipelineResult_t HsBaRunCoatingPipeline(const HsBaCoatingPipelineConfig_t* config,
                                                                      HsBaCoatingProgressCallback callback,
                                                                      void* user_data);

    /**
     * @brief Run the coating post-processing pipeline asynchronously (non-blocking).
     *
     * @param config Pipeline configuration (all string fields may be NULL).
     * @param callback Progress callback (can be NULL).
     * @param user_data Callback user data (can be NULL).
     * @param result_callback Completion callback receiving result (must not be NULL). The result is
     *                        borrowed: the job releases the struct and its strings when the callback
     *                        returns, so the callback must not call HsBaFreeCoatingPipelineResult.
     * @param result_user_data Result callback user data (can be NULL).
     */
    HSBA_SLICER_API void HsBaRunCoatingPipelineAsync(const HsBaCoatingPipelineConfig_t* config,
                                                    HsBaCoatingProgressCallback callback, void* user_data,
                                                    HsBaCoatingResultCallback result_callback,
                                                    void* result_user_data);

    /**
     * @brief Free memory allocated in coating post-processing result.
     *
     * Only for a result returned by HsBaRunCoatingPipeline; the async completion callback gets a
     * borrowed copy that the job frees for the caller.
     * @param result Result to free.
     */
    HSBA_SLICER_API void HsBaFreeCoatingPipelineResult(HsBaCoatingPipelineResult_t* result);

#ifdef __cplusplus
}  // extern "C"
#endif  // __cplusplus

#endif  // !HSBA_SLICER_COATING_PIPELINE_H
