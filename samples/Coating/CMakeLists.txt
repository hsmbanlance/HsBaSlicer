# ---------------------------------------------------------------------------
# Sample: COATING (paint / plating / inkjet) pipeline usage demo
# ---------------------------------------------------------------------------

if(ANDROID OR IOS)
    add_library(coating_sample STATIC main.cpp)
else()
    add_executable(coating_sample main.cpp)
endif()

target_link_libraries(coating_sample PRIVATE DllHsBaSlicer)

target_include_directories(coating_sample PRIVATE
    ${CMAKE_SOURCE_DIR}/DllHsBaSlicer
    ${CMAKE_SOURCE_DIR}
)

if(NOT HSBA_GAME_CONSOLE)
    target_link_libraries(coating_sample PRIVATE HsBaSlicerLog)
endif()

# ---------------------------------------------------------------------------
# 资源文件：复用FDM示例的模型（被涂零件）+ 复制Lua导出脚本到运行目录
# ---------------------------------------------------------------------------
set(_model_dir "${CMAKE_SOURCE_DIR}/samples/FDM/models")
set(_bunny_stl "${_model_dir}/stanford_bunny.stl")

if(NOT ANDROID AND NOT IOS)
    add_custom_command(TARGET coating_sample POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:coating_sample>/models"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:coating_sample>/output"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_bunny_stl}"
            "$<TARGET_FILE_DIR:coating_sample>/models/stanford_bunny.stl"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts"
            "$<TARGET_FILE_DIR:coating_sample>/scripts"
        COMMENT "Copying COATING sample resources to output directory"
        COMMAND_EXPAND_LISTS
    )
endif()

# UTF-8 active-code-page manifest (no-op on non-MSVC / non-Windows).
hsba_apply_utf8_codepage(coating_sample)
