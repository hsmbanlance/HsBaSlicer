# DllHsBaSlicer: C export layer for cross-language integration
# On iOS, build as STATIC because iOS apps cannot load arbitrary dylibs.
# On other platforms, build as SHARED for dynamic loading by C#/Java/Python etc.
if(IOS OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
  add_library(DllHsBaSlicer STATIC 
  dllexport.h
  ../cpp.hint
  initialize.h
  initialize.cpp
  progress_stage.h
  progress_stage.cpp
  geometry_export.h
  geometry_store.hpp
  geometry_store.cpp
  job_control.h
  job_control.cpp
  fdm_pipeline.h
  fdm_pipeline.cpp
  sla_pipeline.h
  sla_pipeline.cpp
  sls_pipeline.h
  sls_pipeline.cpp
  slm_pipeline.h
  slm_pipeline.cpp
  lom_pipeline.h
  lom_pipeline.cpp
  tdp_pipeline.h
  tdp_pipeline.cpp
  waam_pipeline.h
  waam_pipeline.cpp
  custom_pipeline.h
  custom_pipeline.cpp
  machine_pipeline.h
  machine_pipeline.cpp
  coating_pipeline.h
  coating_pipeline.cpp
  pipeline_parallel.hpp
  file_transfer_pipeline.h
  param_store_pipeline.h
  config_json_pipeline.h
  file_transfer_pipeline.cpp
  param_store_pipeline.cpp
  config_json_pipeline.cpp
  model_preprocess.h
  model_preprocess.cpp
  pipeline_convert.h
  pipeline_convert.cpp
  lua_register.h
  lua_register.cpp
  lua_policy.h
  lua_policy.cpp
  event_source_register.h
  event_source_register.cpp
  version_info.h
  version_info.cpp
  )
else()
  add_library(DllHsBaSlicer SHARED 
  dllexport.h
  ../cpp.hint
  initialize.h
  initialize.cpp
  progress_stage.h
  progress_stage.cpp
  geometry_export.h
  geometry_store.hpp
  geometry_store.cpp
  job_control.h
  job_control.cpp
  fdm_pipeline.h
  fdm_pipeline.cpp
  sla_pipeline.h
  sla_pipeline.cpp
  sls_pipeline.h
  sls_pipeline.cpp
  slm_pipeline.h
  slm_pipeline.cpp
  lom_pipeline.h
  lom_pipeline.cpp
  tdp_pipeline.h
  tdp_pipeline.cpp
  waam_pipeline.h
  waam_pipeline.cpp
  custom_pipeline.h
  custom_pipeline.cpp
  machine_pipeline.h
  machine_pipeline.cpp
  coating_pipeline.h
  coating_pipeline.cpp
  pipeline_parallel.hpp
  file_transfer_pipeline.h
  param_store_pipeline.h
  config_json_pipeline.h
  file_transfer_pipeline.cpp
  param_store_pipeline.cpp
  config_json_pipeline.cpp
  model_preprocess.h
  model_preprocess.cpp
  pipeline_convert.h
  pipeline_convert.cpp
  lua_register.h
  lua_register.cpp
  lua_policy.h
  lua_policy.cpp
  event_source_register.h
  event_source_register.cpp
  version_info.h
  version_info.cpp
  )
endif()

target_compile_definitions(DllHsBaSlicer PRIVATE HSBA_SLICER_EXPORTS)

target_link_libraries(DllHsBaSlicer PRIVATE
LibHsBaSlicer
HsBaPipelineTypes
# Transitive static dependencies required for link resolution.
# Code-level constraint: DllHsBaSlicer only calls LibHsBaSlicer exported functions.
HsBaSlicerBase
HsBaSlicerUtils
HsBaSlicerMesh
HsBaSlicer2D
HsBaPreprocess
HsBaSupport
HsBaPaths
HsBaSlicerFileOperator
HsBaVersion
HsBaSlicerConverter
HsBaSlicerProto
)

if(TARGET HsBaCsgWorker)
  add_dependencies(DllHsBaSlicer HsBaCsgWorker)
  add_custom_command(TARGET DllHsBaSlicer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      $<TARGET_FILE:HsBaCsgWorker> $<TARGET_FILE_DIR:DllHsBaSlicer>
  )
endif()