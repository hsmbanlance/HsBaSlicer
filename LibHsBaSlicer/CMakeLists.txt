if(NOT BUILD_SHARED_LIBS)
    add_library(LibHsBaSlicer STATIC 
    pch_headers.hpp
    version_info.hpp
    Slice/mesh_slice.hpp
    Preprocess/model_preprocess.hpp
    Support/fdm_support.hpp
    Fill/polygon_fill.hpp
    Path/path_generator.hpp
    Path/spiral_path.hpp
    Path/path_optimizer.hpp
    Path/sls_export.hpp
    Path/waam_export.hpp
    Path/machine_export.hpp
    Path/coating_export.hpp
    Floor/sla_floor.hpp
    Transfer/file_transfer.hpp
    ParamStore/param_store_ops.hpp
    ParamStore/config_json_ops.hpp
    Pipeline/kernel_types.hpp
    Pipeline/fdm_pipeline.hpp
    Pipeline/sla_pipeline.hpp
    Pipeline/sls_pipeline.hpp
    Pipeline/slm_pipeline.hpp
    Pipeline/lom_pipeline.hpp
    Pipeline/tdp_pipeline.hpp
    Pipeline/waam_pipeline.hpp
    Pipeline/custom_pipeline.hpp
    Pipeline/machine_pipeline.hpp
    Pipeline/coating_pipeline.hpp
    version_info.cpp
    Slice/mesh_slice.cpp
    Preprocess/model_preprocess.cpp
    Support/fdm_support.cpp
    Fill/polygon_fill.cpp
    Path/path_generator.cpp
    Path/spiral_path.cpp
    Path/path_optimizer.cpp
    Path/sls_export.cpp
    Path/waam_export.cpp
    Path/machine_export.cpp
    Path/coating_export.cpp
    Floor/sla_floor.cpp
    Transfer/file_transfer.cpp
    ParamStore/param_store_ops.cpp
    ParamStore/config_json_ops.cpp
    Pipeline/fdm_pipeline.cpp
    Pipeline/sla_pipeline.cpp
    Pipeline/sls_pipeline.cpp
    Pipeline/slm_pipeline.cpp
    Pipeline/lom_pipeline.cpp
    Pipeline/tdp_pipeline.cpp
    Pipeline/waam_pipeline.cpp
    Pipeline/custom_pipeline.cpp
    Pipeline/machine_pipeline.cpp
    Pipeline/coating_pipeline.cpp
    Extends/LuaAddFunction.hpp
    Extends/LuaAddFunction.cpp
    Extends/EventSourceFunction.hpp
    Extends/EventSourceFunction.cpp
    Extends/LuaCommonTypes.hpp
    Extends/LuaCommonTypes.cpp
    Extends/lua_pipeline.hpp
    Extends/lua_pipeline.cpp
    )
else()
    add_library(LibHsBaSlicer SHARED 
    pch_headers.hpp
    version_info.hpp
    Slice/mesh_slice.hpp
    Preprocess/model_preprocess.hpp
    Support/fdm_support.hpp
    Fill/polygon_fill.hpp
    Path/path_generator.hpp
    Path/spiral_path.hpp
    Path/path_optimizer.hpp
    Path/sls_export.hpp
    Path/waam_export.hpp
    Path/machine_export.hpp
    Path/coating_export.hpp
    Floor/sla_floor.hpp
    Transfer/file_transfer.hpp
    ParamStore/param_store_ops.hpp
    ParamStore/config_json_ops.hpp
    Pipeline/kernel_types.hpp
    Pipeline/fdm_pipeline.hpp
    Pipeline/sla_pipeline.hpp
    Pipeline/sls_pipeline.hpp
    Pipeline/slm_pipeline.hpp
    Pipeline/lom_pipeline.hpp
    Pipeline/tdp_pipeline.hpp
    Pipeline/waam_pipeline.hpp
    Pipeline/custom_pipeline.hpp
    Pipeline/machine_pipeline.hpp
    Pipeline/coating_pipeline.hpp
    version_info.cpp
    Slice/mesh_slice.cpp
    Preprocess/model_preprocess.cpp
    Support/fdm_support.cpp
    Fill/polygon_fill.cpp
    Path/path_generator.cpp
    Path/spiral_path.cpp
    Path/path_optimizer.cpp
    Path/sls_export.cpp
    Path/waam_export.cpp
    Path/machine_export.cpp
    Path/coating_export.cpp
    Floor/sla_floor.cpp
    Transfer/file_transfer.cpp
    ParamStore/param_store_ops.cpp
    ParamStore/config_json_ops.cpp
    Pipeline/fdm_pipeline.cpp
    Pipeline/sla_pipeline.cpp
    Pipeline/sls_pipeline.cpp
    Pipeline/slm_pipeline.cpp
    Pipeline/lom_pipeline.cpp
    Pipeline/tdp_pipeline.cpp
    Pipeline/waam_pipeline.cpp
    Pipeline/custom_pipeline.cpp
    Pipeline/machine_pipeline.cpp
    Pipeline/coating_pipeline.cpp
    Extends/LuaAddFunction.hpp
    Extends/LuaAddFunction.cpp
    Extends/EventSourceFunction.hpp
    Extends/EventSourceFunction.cpp
    Extends/LuaCommonTypes.hpp
    Extends/LuaCommonTypes.cpp
    Extends/lua_pipeline.hpp
    Extends/lua_pipeline.cpp
    )
    # Define the export macro for Windows
    target_compile_definitions(LibHsBaSlicer PRIVATE HSBA_SLICER_EXPORTS)
    # Add the export header to the target
    target_sources(LibHsBaSlicer PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/export.h>
    )
endif()

# PUBLIC: types/symbols exposed in LibHsBaSlicer's public headers
target_link_libraries(LibHsBaSlicer PUBLIC
HsBaSlicerBase
HsBaSlicerMesh
HsBaSlicer2D
HsBaSupport
HsBaPaths
HsBaPipelineTypes
)

# PRIVATE: internal implementation only
target_link_libraries(LibHsBaSlicer PRIVATE
HsBaSlicerUtils
HsBaPreprocess
HsBaVersion
HsBaSlicerFileOperator
)

# OCCT / CAD kernel is a copyleft kernel, not available without HSBA_COPL or on Android, iOS, or game consoles
if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE AND HSBA_COPL)
    target_link_libraries(LibHsBaSlicer PRIVATE HsBaSlicerCADModel)
endif()

target_precompile_headers(LibHsBaSlicer PRIVATE pch_headers.hpp)

# Add the export header to the target
if(BUILD_SHARED_LIBS)
    target_sources(LibHsBaSlicer PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../DllHsBaSlicer/dllexport.h>
    )
endif()

if(BUILD_SHARED_LIBS AND TARGET HsBaCsgWorker)
    add_dependencies(LibHsBaSlicer HsBaCsgWorker)
    add_custom_command(TARGET LibHsBaSlicer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:HsBaCsgWorker> $<TARGET_FILE_DIR:LibHsBaSlicer>
    )
endif()
