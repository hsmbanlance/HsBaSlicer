find_package(Boost 1.54 REQUIRED unit_test_framework)

if(NOT DEFINED HSBA_SLICER_RUN_TESTS_AFTER_BUILD)
  set(HSBA_SLICER_RUN_TESTS_AFTER_BUILD ON)
endif()

set(HSBA_RUN_TESTS_AFTER_BUILD ${HSBA_SLICER_RUN_TESTS_AFTER_BUILD})

#force utf-8
if(MSVC)
  add_compile_options("$<$<C_COMPILER_ID:MSVC>:/utf-8>")
  add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
endif()

# any_object_test
add_executable(any_object_test AnyObject/any_object_test.cpp)

target_link_libraries(any_object_test
	HsBaSlicerBase
    HsBaSlicerUtils
	Boost::unit_test_framework
)

target_compile_definitions(any_object_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME any_object_test
  COMMAND $<TARGET_FILE:any_object_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET any_object_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R any_object_test
  )
endif()

# app_config_test
add_executable(app_config_test AppConfig/app_config_test.cpp)

target_link_libraries(app_config_test
	HsBaSlicerBase
    HsBaSlicerUtils
	Boost::unit_test_framework
)

target_compile_definitions(app_config_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME app_config_test
  COMMAND $<TARGET_FILE:app_config_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET app_config_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R app_config_test
  )
endif()

#any_visit_test
add_executable(anyvisit_test AnyVisit/anyvisit_test.cpp)

target_link_libraries(anyvisit_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(anyvisit_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME anyvisit_test
  COMMAND $<TARGET_FILE:anyvisit_test>
  -t any_visit
  )

#coroutines_test
add_executable(coroutines_test Coroutines/coroutines_test.cpp)

target_link_libraries(coroutines_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(coroutines_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME coroutines_test
  COMMAND $<TARGET_FILE:coroutines_test>
  -t generator_tasks
  )

# memory_pool_test
add_executable(memory_pool_test Pool/memory_pool_test.cpp)

target_link_libraries(memory_pool_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(memory_pool_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME memory_pool_test
  COMMAND $<TARGET_FILE:memory_pool_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET memory_pool_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R memory_pool_test
  )
endif()

# thread_pool_test
add_executable(thread_pool_test Pool/thread_pool_test.cpp)

target_link_libraries(thread_pool_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(thread_pool_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME thread_pool_test
  COMMAND $<TARGET_FILE:thread_pool_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET thread_pool_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R thread_pool_test
  )
endif()

# object_pool_test
add_executable(object_pool_test Pool/object_pool_test.cpp)

target_link_libraries(object_pool_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(object_pool_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME object_pool_test
  COMMAND $<TARGET_FILE:object_pool_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET object_pool_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R object_pool_test
  )
endif()

# graph_test
add_executable(graph_test Graph/graph_test.cpp)

# Boost.Graph 模板实例化超出 MSVC 65535 段限制
if(MSVC)
set_source_files_properties(Graph/graph_test.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
endif()

target_link_libraries(graph_test
	HsBaSlicerBase
    HsBaSlicerUtils
	Boost::unit_test_framework
)

target_compile_definitions(graph_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME graph_test
  COMMAND $<TARGET_FILE:graph_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET graph_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R graph_test
  )
endif()

#filename check and operator
#test for filename check
add_executable(filename_check_test
	FilesOperator/filename_check_test.cpp
)

target_link_libraries(filename_check_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(filename_check_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME filename_check_test
  COMMAND $<TARGET_FILE:filename_check_test>
  )

# encoding_convert_test
add_executable(encoding_convert_test EncodingConvert/encoding_convert_test.cpp)

target_link_libraries(encoding_convert_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(encoding_convert_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME encoding_convert_test
  COMMAND $<TARGET_FILE:encoding_convert_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET encoding_convert_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R encoding_convert_test
  )
endif()

#ConfigMap
#test for configmap used std::variant
add_executable(configmap_test ConfigMap/configmap_test.cpp)

target_link_libraries(configmap_test
	HsBaSlicerFileOperator
	Eigen3::Eigen
	Boost::unit_test_framework
)

target_compile_definitions(configmap_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME configmap_test
  COMMAND $<TARGET_FILE:configmap_test>
  -t configmap
  )

#boost std convert
add_executable(boost_std_convert_test BoostStdConvert/boost_std_convert_test.cpp)

target_link_libraries(boost_std_convert_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(boost_std_convert_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME boost_std_convert_test
  COMMAND $<TARGET_FILE:boost_std_convert_test>
  -t boost_std_convert
  )


#enum simple convert test
add_executable(enum_simple_convert_test EnumSimpleConvert/enum_simple_convert_test.cpp)

target_link_libraries(enum_simple_convert_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(enum_simple_convert_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME enum_simple_convert_test
  COMMAND $<TARGET_FILE:enum_simple_convert_test>
  -t enum_simple_convert
  )

# lua common types test
add_executable(lua_common_types_test LuaCommonTypes/lua_common_types_test.cpp)

target_link_libraries(lua_common_types_test
	LibHsBaSlicer
	HsBaSlicer2D
	HsBaSlicerBase
	HsBaSlicerUtils
	Eigen3::Eigen
	Boost::unit_test_framework
	${LUA_LIBRARIES}
)

target_include_directories(lua_common_types_test PRIVATE ${LUA_INCLUDE_DIR})

target_compile_definitions(lua_common_types_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME lua_common_types_test
  COMMAND $<TARGET_FILE:lua_common_types_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET lua_common_types_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R lua_common_types_test
  )
endif()

# lua sandbox test (utils/LuaSandbox.hpp: the policy-aware standard library opener, the state stamp and
# the file domain). Header-only state plus Lua, so the static modules are not needed and must not be
# pulled in - the case asserts what a freshly opened environment contains.
add_executable(lua_sandbox_test LuaSandbox/lua_sandbox_test.cpp)

target_link_libraries(lua_sandbox_test
	HsBaSlicerBase
    HsBaSlicerUtils
	Boost::unit_test_framework
	${LUA_LIBRARIES}
)

target_include_directories(lua_sandbox_test PRIVATE ${LUA_INCLUDE_DIR} ${CMAKE_SOURCE_DIR})

target_compile_definitions(lua_sandbox_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME lua_sandbox_test
  COMMAND $<TARGET_FILE:lua_sandbox_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET lua_sandbox_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R lua_sandbox_test
  )
endif()

set(ALL_TEST_TARGETS
  any_object_test
  anyvisit_test
  coroutines_test
  memory_pool_test
  thread_pool_test
  object_pool_test
  filename_check_test
  encoding_convert_test
  configmap_test
  boost_std_convert_test
  enum_simple_convert_test
  sqlite_test
  zipper_test
  json_convert_test
  cipher_test
  cipher_lua_adapter_test
  string_utils_test
  points_path_test
  layers_path_test
  images_path_test
  igl_model_test
  colored_mesh_test
  full_topo_model_test
  polygon_fill_test
  spiral_path_test
  image_polygons_test
  static_reflect_test
  support_test
  model_loader_test
  openvdb_model_test
  lua_common_types_test
  lua_sandbox_test
  param_store_test
  hull_2d_test
  gcode_path_test
  weld_robot_path_test
  float_polygons_test
  fdm_support_lib_test
  robot_path_test
  path_generator_test
  int_polygon_test
  sla_floor_test
)

if(TARGET HsBaSlicerCADModel)
  list(APPEND ALL_TEST_TARGETS occt_model_test)
endif()

# CGAL is a copyleft kernel, its test only builds when HSBA_COPL is enabled
if(HSBA_COPL)
  list(APPEND ALL_TEST_TARGETS cgal_model_test)
endif()

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_target(RunAllTests
    COMMAND ${CMAKE_CTEST_COMMAND} -V
    DEPENDS ${ALL_TEST_TARGETS}
  )
endif()

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET anyvisit_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R anyvisit_test
  )
endif()

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET coroutines_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R coroutines_test
  )
endif()

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET filename_check_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R filename_check_test
  )
endif()

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET configmap_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R configmap_test
  )
endif()

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET boost_std_convert_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R boost_std_convert_test
  )
endif()

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET enum_simple_convert_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R enum_simple_convert_test
  )
endif()

#filename check and operator
#test for sql operator
add_executable(sqlite_test
	FilesOperator/sqlite_test.cpp
)

target_link_libraries(sqlite_test
	HsBaSlicerBase
	HsBaSlicerFileOperator
	Boost::unit_test_framework
)

target_compile_definitions(sqlite_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME sqlite_test
  COMMAND $<TARGET_FILE:sqlite_test>
  )


if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET sqlite_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R sqlite_test
  )
endif()

# param store test (AnyObject + SQLAdapter 工艺参数保存流水线)
add_executable(param_store_test
	ParamStore/param_store_test.cpp
)

target_link_libraries(param_store_test
	HsBaSlicerBase
	HsBaSlicerFileOperator
	HsBaPipelineTypes
	LibHsBaSlicer
	DllHsBaSlicer
	Boost::unit_test_framework
	${LUA_LIBRARIES}
)

target_include_directories(param_store_test PRIVATE ${LUA_INCLUDE_DIR} ${CMAKE_SOURCE_DIR})

target_compile_definitions(param_store_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME param_store_test
  COMMAND $<TARGET_FILE:param_store_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET param_store_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R param_store_test
  )
endif()

#filename check and operator
#test for zipper operator
add_executable(zipper_test
	FilesOperator/zipper_test.cpp
)

target_link_libraries(zipper_test
	HsBaSlicerBase
	HsBaSlicerFileOperator
	Boost::unit_test_framework
)

target_compile_definitions(zipper_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME zipper_test
  COMMAND $<TARGET_FILE:zipper_test>
  )


if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET zipper_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R zipper_test
  )
endif()

# remote executor test
add_executable(remote_executor_test
	FilesOperator/remote_executor_test.cpp
)

target_link_libraries(remote_executor_test
	HsBaSlicerBase
	HsBaSlicerFileOperator
	Boost::unit_test_framework
)

target_compile_definitions(remote_executor_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME remote_executor_test
  COMMAND $<TARGET_FILE:remote_executor_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET remote_executor_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R remote_executor_test
  )
endif()

#json convert test
#test for json convert
add_executable(json_convert_test
	"ConfigMap/json_convert_test.cpp"
)

target_link_libraries(json_convert_test
	HsBaSlicerBase
	HsBaSlicerUtils
	Boost::unit_test_framework
)

target_compile_definitions(json_convert_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME json_convert_test
  COMMAND $<TARGET_FILE:json_convert_test>
  )


if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET json_convert_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R json_convert
  )
endif()

# cipher tests
add_executable(cipher_test
    Cipher/cipher_test.cpp
)

target_link_libraries(cipher_test
    HsBaCipher
    Boost::unit_test_framework
)

target_compile_definitions(cipher_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME cipher_test
  COMMAND $<TARGET_FILE:cipher_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET cipher_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R cipher_test
  )
endif()

# cipher Lua adapter tests (cipher/LuaAdapter.cpp)
add_executable(cipher_lua_adapter_test
    Cipher/cipher_lua_adapter_test.cpp
)

target_link_libraries(cipher_lua_adapter_test
    HsBaCipher
    Boost::unit_test_framework
)

target_compile_definitions(cipher_lua_adapter_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME cipher_lua_adapter_test
  COMMAND $<TARGET_FILE:cipher_lua_adapter_test>
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET cipher_lua_adapter_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R cipher_lua_adapter_test
  )
endif()


#string utils test
#test for string utils
add_executable(string_utils_test
	"StringUtils/string_utils_test.cpp"
)

target_link_libraries(string_utils_test
	HsBaSlicerBase
	Boost::unit_test_framework
)

target_compile_definitions(string_utils_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME string_utils_test
  COMMAND $<TARGET_FILE:string_utils_test>
  )


if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET string_utils_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R string_utils_test
  )
endif()

#points path test
#test for points path
add_executable(points_path_test
	"PathsOut/points_path_test.cpp"
)

target_link_libraries(points_path_test
	HsBaSlicerBase
	HsBaPaths
	Boost::unit_test_framework
)

target_compile_definitions(points_path_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

enable_testing()
add_test(
  NAME points_path_test
  COMMAND $<TARGET_FILE:points_path_test>
  )


if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET points_path_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R points_path_test
  )
endif()

# layers path test
add_executable(layers_path_test
    "PathsOut/layers_path_test.cpp"
)

target_link_libraries(layers_path_test
    HsBaSlicerBase
    HsBaPaths
    Boost::unit_test_framework
)

target_compile_definitions(layers_path_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME layers_path_test
  COMMAND $<TARGET_FILE:layers_path_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET layers_path_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R layers_path_test
  )
endif()

# images path test
add_executable(images_path_test
    "PathsOut/images_path_test.cpp"
)

target_link_libraries(images_path_test
    HsBaSlicerBase
    HsBaPaths
    HsBaCipher
    Boost::unit_test_framework
)

target_compile_definitions(images_path_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME images_path_test
  COMMAND $<TARGET_FILE:images_path_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET images_path_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R images_path_test
  )
endif()

include_directories(${CMAKE_SOURCE_DIR})


# Only add OCCT test if CAD model library was built (OpenCASCADE found)
if(TARGET HsBaSlicerCADModel)
  find_package(Fontconfig REQUIRED)
  find_package(Freetype REQUIRED)
  add_executable(occt_model_test Models/occt_model_test.cpp)
  target_link_libraries(occt_model_test PRIVATE Boost::unit_test_framework
    HsBaSlicerCADModel Eigen3::Eigen)
  target_compile_definitions(occt_model_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME occt_model_test COMMAND $<TARGET_FILE:occt_model_test>)
  if(TARGET HsBaCsgWorker)
    add_dependencies(occt_model_test HsBaCsgWorker)
    set_tests_properties(occt_model_test PROPERTIES
      ENVIRONMENT "HSBA_CSG_WORKER_PATH=$<TARGET_FILE:HsBaCsgWorker>"
    )
  endif()
  if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET occt_model_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R occt_model_test
  )
endif()
endif()

# CGAL is a copyleft kernel, cgal_model_test only builds when HSBA_COPL is enabled
if(HSBA_COPL)
add_executable(cgal_model_test Models/cgal_model_test.cpp)
target_link_libraries(cgal_model_test PRIVATE Boost::unit_test_framework HsBaSlicerMesh Eigen3::Eigen)
target_compile_definitions(cgal_model_test PRIVATE BOOST_TEST_DYN_LINK)
target_compile_definitions(cgal_model_test PRIVATE $<$<CONFIG:Debug>:DISABLE_BOOLEAN_OPERATIONS_TESTS;DISABLE_ADVANCE_OPERATIONS_TESTS>)
endif()
add_executable(igl_model_test Models/igl_model_test.cpp)

target_link_libraries(igl_model_test PRIVATE Boost::unit_test_framework HsBaSlicerMesh Eigen3::Eigen)

# Always enable Boost test dynamic link
target_compile_definitions(igl_model_test PRIVATE BOOST_TEST_DYN_LINK)

# In Debug configuration, disable boolean operation tests for CGAL and IGL
target_compile_definitions(igl_model_test PRIVATE $<$<CONFIG:Debug>:DISABLE_BOOLEAN_OPERATIONS_TESTS>)

#target_compile_definitions(cgal_model_test PRIVATE $<$<CONFIG:Debug>:DISABLE_ADVANCE_OPERATIONS_TESTS>)

enable_testing()
if(HSBA_COPL)
add_test(NAME cgal_model_test COMMAND $<TARGET_FILE:cgal_model_test>)
endif()
add_test(NAME igl_model_test COMMAND $<TARGET_FILE:igl_model_test>)
if(HSBA_COPL AND HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET cgal_model_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R cgal_model_test
  )
endif()
if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET igl_model_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R igl_model_test
  )
endif()

# per-face colour carrier of the coating pipeline (obj+mtl / ply channels, slab coverage)
add_executable(colored_mesh_test Models/colored_mesh_test.cpp)

target_link_libraries(colored_mesh_test PRIVATE Boost::unit_test_framework HsBaSlicerMesh Eigen3::Eigen)

target_compile_definitions(colored_mesh_test PRIVATE BOOST_TEST_DYN_LINK)

enable_testing()
add_test(NAME colored_mesh_test COMMAND $<TARGET_FILE:colored_mesh_test>)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET colored_mesh_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R colored_mesh_test
  )
endif()

add_executable(full_topo_model_test Models/full_topo_model_test.cpp)

target_compile_definitions(full_topo_model_test
  PRIVATE
      BOOST_TEST_DYN_LINK
  )

target_link_libraries(full_topo_model_test
	PRIVATE
	HsBaSlicerMesh
	Boost::unit_test_framework
)

enable_testing()
add_test(
  NAME full_topo_model_test
  COMMAND $<TARGET_FILE:full_topo_model_test>
  -t full_topo_model_test
  )

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET full_topo_model_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R full_topo_model_test
  )
endif()


## PolygonFill tests
add_executable(polygon_fill_test
    "PolygonFill/polygon_fill_test.cpp"
)

target_link_libraries(polygon_fill_test
    HsBaSlicer2D
    LibHsBaSlicer
    Boost::unit_test_framework
)

target_compile_definitions(polygon_fill_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME polygon_fill_test
  COMMAND $<TARGET_FILE:polygon_fill_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET polygon_fill_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R polygon_fill_test
  )
endif()

## SpiralPath (inter-layer helical outer wall) tests
add_executable(spiral_path_test
    "SpiralPath/spiral_path_test.cpp"
)

target_link_libraries(spiral_path_test
    HsBaSlicer2D
    LibHsBaSlicer
    Boost::unit_test_framework
)

target_compile_definitions(spiral_path_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME spiral_path_test
  COMMAND $<TARGET_FILE:spiral_path_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET spiral_path_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R spiral_path_test
  )
endif()

# The Lua polygon dump test exercises DumpPolygon/DumpPolygons via the Lua
# bindings; it is only built and registered when the dump utilities are enabled.
if(HSBA_POLYGON_DUMP)
add_executable(lua_polygon_operations_test
    "PolygonFill/lua_polygon_operations_test.cpp"
)

target_link_libraries(lua_polygon_operations_test
    HsBaSlicer2D
    Boost::unit_test_framework
)

target_compile_definitions(lua_polygon_operations_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

add_test(
  NAME lua_polygon_operations_test
  COMMAND $<TARGET_FILE:lua_polygon_operations_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET lua_polygon_operations_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R lua_polygon_operations_test
  )
endif()
endif()

## ImagePolygons tests
add_executable(image_polygons_test
    "PolygonFill/image_polygons_test.cpp"
)

target_link_libraries(image_polygons_test
    HsBaSlicer2D
    Boost::unit_test_framework
)

target_compile_definitions(image_polygons_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME image_polygons_test
  COMMAND $<TARGET_FILE:image_polygons_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET image_polygons_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R image_polygons_test
  )
endif()


## Static Reflect tests
add_executable(static_reflect_test
    "Reflect/static_reflect_test.cpp"
)

target_link_libraries(static_reflect_test
    HsBaSlicerBase
    Boost::unit_test_framework
)

target_compile_definitions(static_reflect_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME static_reflect_test
  COMMAND $<TARGET_FILE:static_reflect_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET static_reflect_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R static_reflect_test
  )
endif()

## Support tests
add_executable(support_test
    "Support/support_test.cpp"
)

target_link_libraries(support_test
    HsBaSupport
    Boost::unit_test_framework
    ${LUA_LIBRARIES}
)

target_compile_definitions(support_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

target_include_directories(support_test PRIVATE ${LUA_INCLUDE_DIR})

enable_testing()
add_test(
  NAME support_test
  COMMAND $<TARGET_FILE:support_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET support_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R support_test
  )
endif()

## ModelLoader (preprocess) tests
add_executable(model_loader_test
    "Preprocess/model_loader_test.cpp"
)

target_link_libraries(model_loader_test
    HsBaPreprocess
    Boost::unit_test_framework
)

target_compile_definitions(model_loader_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

# In Debug configuration, skip boolean operation tests (CGAL boolean ops are slow in Debug)
target_compile_definitions(model_loader_test PRIVATE $<$<CONFIG:Debug>:DISABLE_BOOLEAN_OPERATIONS_TESTS>)

enable_testing()
add_test(
  NAME model_loader_test
  COMMAND $<TARGET_FILE:model_loader_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET model_loader_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R model_loader_test
  )
endif()

## OpenVDB model tests
add_executable(openvdb_model_test
    "Models/openvdb_model_test.cpp"
)

target_link_libraries(openvdb_model_test
    HsBaSlicerPointCloud
    HsBaSlicerBase
    Eigen3::Eigen
    Boost::unit_test_framework
)

target_compile_definitions(openvdb_model_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME openvdb_model_test
  COMMAND $<TARGET_FILE:openvdb_model_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET openvdb_model_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R openvdb_model_test
  )
endif()

## StructXml tests
add_executable(struct_xml_test
    "ConfigMap/struct_xml_test.cpp"
)

target_link_libraries(struct_xml_test
    HsBaSlicerUtils
    Boost::unit_test_framework
)

target_compile_definitions(struct_xml_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME struct_xml_test
  COMMAND $<TARGET_FILE:struct_xml_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET struct_xml_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R struct_xml_test
  )
endif()

## StructYaml tests
add_executable(struct_yaml_test
    "ConfigMap/struct_yaml_test.cpp"
)

target_link_libraries(struct_yaml_test
    HsBaSlicerUtils
    Boost::unit_test_framework
)

target_compile_definitions(struct_yaml_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME struct_yaml_test
  COMMAND $<TARGET_FILE:struct_yaml_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET struct_yaml_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R struct_yaml_test
  )
endif()

## Hull (2D convex/concave) tests
add_executable(hull_2d_test
    "Hull/2dhull_test.cpp"
)

target_link_libraries(hull_2d_test
    HsBaSlicer2D
    Boost::unit_test_framework
)

target_compile_definitions(hull_2d_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME hull_2d_test
  COMMAND $<TARGET_FILE:hull_2d_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET hull_2d_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R hull_2d_test
  )
endif()

## GCodePath (multi-firmware g-code) tests
add_executable(gcode_path_test
    "PathsOut/gcode_path_test.cpp"
)

target_link_libraries(gcode_path_test
    HsBaSlicerBase
    HsBaPaths
    Boost::unit_test_framework
    ${LUA_LIBRARIES}
)

target_include_directories(gcode_path_test PRIVATE ${LUA_INCLUDE_DIR})

target_compile_definitions(gcode_path_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME gcode_path_test
  COMMAND $<TARGET_FILE:gcode_path_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET gcode_path_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R gcode_path_test
  )
endif()

## WeldRobotPath (welding robot program) tests
add_executable(weld_robot_path_test
    "PathsOut/weld_robot_path_test.cpp"
)

target_link_libraries(weld_robot_path_test
    HsBaSlicerBase
    HsBaPaths
    Boost::unit_test_framework
    ${LUA_LIBRARIES}
)

target_include_directories(weld_robot_path_test PRIVATE ${LUA_INCLUDE_DIR})

target_compile_definitions(weld_robot_path_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME weld_robot_path_test
  COMMAND $<TARGET_FILE:weld_robot_path_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET weld_robot_path_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R weld_robot_path_test
  )
endif()

## FloatPolygons (double-precision polygon ops) tests
add_executable(float_polygons_test
    "PolygonFill/float_polygons_test.cpp"
)

target_link_libraries(float_polygons_test
    HsBaSlicer2D
    HsBaSlicerBase
    Boost::unit_test_framework
)

target_compile_definitions(float_polygons_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME float_polygons_test
  COMMAND $<TARGET_FILE:float_polygons_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET float_polygons_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R float_polygons_test
  )
endif()

## IntPolygon (integer-coordinate geometry primitives) tests
add_executable(int_polygon_test
    "IntPolygon/int_polygon_test.cpp"
)

target_link_libraries(int_polygon_test
    HsBaSlicer2D
    Boost::unit_test_framework
)

target_compile_definitions(int_polygon_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME int_polygon_test
  COMMAND $<TARGET_FILE:int_polygon_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET int_polygon_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R int_polygon_test
  )
endif()

## FdmSupport (LibHsBaSlicer support wrapper) tests
add_executable(fdm_support_lib_test
    "Support/fdm_support_lib_test.cpp"
)

target_link_libraries(fdm_support_lib_test
    LibHsBaSlicer
    HsBaSlicer2D
    HsBaSlicerBase
    Boost::unit_test_framework
    ${LUA_LIBRARIES}
)

target_include_directories(fdm_support_lib_test PRIVATE ${LUA_INCLUDE_DIR})

target_compile_definitions(fdm_support_lib_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME fdm_support_lib_test
  COMMAND $<TARGET_FILE:fdm_support_lib_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET fdm_support_lib_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R fdm_support_lib_test
  )
endif()

## SlaFloor (LibHsBaSlicer raft/border generation) tests
add_executable(sla_floor_test
    "Floor/sla_floor_test.cpp"
)

target_link_libraries(sla_floor_test
    LibHsBaSlicer
    HsBaSlicer2D
    HsBaSlicerBase
    Boost::unit_test_framework
    ${LUA_LIBRARIES}
)

target_include_directories(sla_floor_test PRIVATE ${LUA_INCLUDE_DIR} ${CMAKE_SOURCE_DIR})

target_compile_definitions(sla_floor_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME sla_floor_test
  COMMAND $<TARGET_FILE:sla_floor_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET sla_floor_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R sla_floor_test
  )
endif()

## RobotPath (ABB/KUKA/FANUC robot program) tests
add_executable(robot_path_test
    "PathsOut/robot_path_test.cpp"
)

target_link_libraries(robot_path_test
    HsBaSlicerBase
    HsBaPaths
    Boost::unit_test_framework
    ${LUA_LIBRARIES}
)

target_include_directories(robot_path_test PRIVATE ${LUA_INCLUDE_DIR})

target_compile_definitions(robot_path_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME robot_path_test
  COMMAND $<TARGET_FILE:robot_path_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET robot_path_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R robot_path_test
  )
endif()

## PathGenerator (Lib-layer FDM g-code path generation) tests
add_executable(path_generator_test
    "PathsOut/path_generator_test.cpp"
)

target_link_libraries(path_generator_test
    LibHsBaSlicer
    HsBaPaths
    HsBaSlicer2D
    HsBaSlicerBase
    Boost::unit_test_framework
    ${LUA_LIBRARIES}
)

target_include_directories(path_generator_test PRIVATE ${LUA_INCLUDE_DIR} ${CMAKE_SOURCE_DIR})

target_compile_definitions(path_generator_test
  PRIVATE
      BOOST_TEST_DYN_LINK
)

enable_testing()
add_test(
  NAME path_generator_test
  COMMAND $<TARGET_FILE:path_generator_test>
)

if(HSBA_RUN_TESTS_AFTER_BUILD)
  add_custom_command(TARGET path_generator_test POST_BUILD
    COMMAND ${CMAKE_CTEST_COMMAND} -V -R path_generator_test
  )
endif()

## UserCustomPointCloudModel (mock dll) tests
if(TARGET HsBaSlicerPointCloud AND HSBA_USE_DLL_LOADER)
  # mock point cloud dll loaded at runtime by the test, exports "mockpc_" prefixed functions
  add_library(mock_point_cloud_dll SHARED
      "PointCloud/mock_point_cloud_dll.cpp"
  )

  target_link_libraries(mock_point_cloud_dll
      PRIVATE
      HsBaSlicerBase
      Eigen3::Eigen
  )

  add_executable(user_custom_point_cloud_model_test
      "PointCloud/user_custom_point_cloud_model_test.cpp"
  )

  # the mock dll must exist before the test runs right after build
  add_dependencies(user_custom_point_cloud_model_test mock_point_cloud_dll)

  target_link_libraries(user_custom_point_cloud_model_test
      PRIVATE
      HsBaSlicerPointCloud
  )

  # locate the mock dll by absolute path in the test, relative loading depends on the cwd
  target_compile_definitions(user_custom_point_cloud_model_test
      PRIVATE
      MOCK_POINT_CLOUD_DLL_DIR="$<TARGET_FILE_DIR:mock_point_cloud_dll>"
  )

  enable_testing()
  add_test(
    NAME user_custom_point_cloud_model_test
    COMMAND $<TARGET_FILE:user_custom_point_cloud_model_test>
    WORKING_DIRECTORY $<TARGET_FILE_DIR:user_custom_point_cloud_model_test>
  )

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET user_custom_point_cloud_model_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R user_custom_point_cloud_model_test
    )
  endif()
endif()

## UserCustomCADModel (mock dll) tests
if(TARGET HsBaSlicerCADModel AND HSBA_USE_DLL_LOADER)
  # mock cad dll loaded at runtime by the test, exports "mockcad_" prefixed functions
  add_library(mock_cad_dll SHARED
      "CADModel/mock_cad_dll.cpp"
  )

  target_link_libraries(mock_cad_dll
      PRIVATE
      HsBaSlicerBase
      Eigen3::Eigen
  )

  add_executable(user_custom_cad_model_test
      "CADModel/user_custom_cad_model_test.cpp"
  )

  # the mock dll must exist before the test runs right after build
  add_dependencies(user_custom_cad_model_test mock_cad_dll)

  target_link_libraries(user_custom_cad_model_test
      PRIVATE
      HsBaSlicerCADModel
  )

  # locate the mock dll by absolute path in the test, relative loading depends on the cwd
  target_compile_definitions(user_custom_cad_model_test
      PRIVATE
      MOCK_CAD_DLL_DIR="$<TARGET_FILE_DIR:mock_cad_dll>"
  )

  enable_testing()
  add_test(
    NAME user_custom_cad_model_test
    COMMAND $<TARGET_FILE:user_custom_cad_model_test>
    WORKING_DIRECTORY $<TARGET_FILE_DIR:user_custom_cad_model_test>
  )

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET user_custom_cad_model_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R user_custom_cad_model_test
    )
  endif()
endif()

## Lua DllLoader binding tests (utils/LuaDllLoader.cpp)
if(HSBA_USE_DLL_LOADER)
  # mock library loaded at runtime by the DllLoader binding; plain C functions only,
  # so it links nothing. Debug postfix cleared so the test path is config-independent.
  add_library(mock_dll_loader_dll SHARED
      "DllLoader/mock_dll_loader_dll.cpp"
  )
  set_target_properties(mock_dll_loader_dll PROPERTIES DEBUG_POSTFIX "")

  add_executable(dll_loader_test
      "DllLoader/dll_loader_test.cpp"
  )

  # the mock dll must exist before the test runs right after build
  add_dependencies(dll_loader_test mock_dll_loader_dll)

  target_link_libraries(dll_loader_test
      PRIVATE
      HsBaSlicerUtils
      HsBaSlicerBase
      ${CMAKE_DL_LIBS}
  )

  # locate the mock dll by absolute path; inject the directory as a macro
  target_compile_definitions(dll_loader_test
      PRIVATE
      MOCK_DL_LOADER_DLL_DIR="$<TARGET_FILE_DIR:mock_dll_loader_dll>"
  )

  enable_testing()
  add_test(
    NAME dll_loader_test
    COMMAND $<TARGET_FILE:dll_loader_test>
    WORKING_DIRECTORY $<TARGET_FILE_DIR:dll_loader_test>
  )

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET dll_loader_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R dll_loader_test
    )
  endif()
endif()

# ---------------------------------------------------------------------------
# GUI support API tests: structured progress stages, layer geometry snapshots and
# cancellable job handles. They link DllHsBaSlicer because that is where the C ABI
# under test is published; gui_geometry_store_test is the exception, it compiles the
# internal snapshot translation unit because the pool itself is not part of the ABI.
# ---------------------------------------------------------------------------
if(TARGET DllHsBaSlicer)
  # progress stage classification (HsBaStageFromText / HsBaStageName)
  add_executable(gui_progress_stage_test
      GuiApi/progress_stage_test.cpp
  )

  target_link_libraries(gui_progress_stage_test
      PRIVATE
      DllHsBaSlicer
      HsBaPipelineTypes
      Boost::unit_test_framework
  )

  target_include_directories(gui_progress_stage_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(gui_progress_stage_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME gui_progress_stage_test COMMAND $<TARGET_FILE:gui_progress_stage_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_progress_stage_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_progress_stage_test
    )
  endif()

  # snapshot pool (LRU bound, reference counting, single-block ownership)
  add_executable(gui_geometry_store_test
      GuiApi/geometry_store_test.cpp
      ${CMAKE_SOURCE_DIR}/DllHsBaSlicer/geometry_store.cpp
  )

  target_link_libraries(gui_geometry_store_test
      PRIVATE
      HsBaSlicer2D
      HsBaSlicerBase
      HsBaPipelineTypes
      Boost::unit_test_framework
  )

  # The exported queries are implemented by the translation unit compiled above, so the
  # test has to see the export flavour of HSBA_SLICER_API instead of the import one.
  target_compile_definitions(gui_geometry_store_test
      PRIVATE
      BOOST_TEST_DYN_LINK
      HSBA_SLICER_EXPORTS
  )

  target_include_directories(gui_geometry_store_test PRIVATE ${CMAKE_SOURCE_DIR})

  enable_testing()
  add_test(NAME gui_geometry_store_test COMMAND $<TARGET_FILE:gui_geometry_store_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_geometry_store_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_geometry_store_test
    )
  endif()

  # job handle lifecycle (submit, cancel, wait, result view)
  add_executable(gui_job_control_test
      GuiApi/job_control_test.cpp
  )

  target_link_libraries(gui_job_control_test
      PRIVATE
      DllHsBaSlicer
      HsBaPipelineTypes
      # The preview case decodes the Base64 a job wrote into its G-code back into image bytes.
      HsBaCipher
      Boost::unit_test_framework
  )

  target_include_directories(gui_job_control_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(gui_job_control_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME gui_job_control_test COMMAND $<TARGET_FILE:gui_job_control_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_job_control_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_job_control_test
    )
  endif()

  # custom Lua pipeline through the C ABI (HsBa table, config readers, result strings)
  add_executable(gui_custom_pipeline_test
      GuiApi/custom_pipeline_test.cpp
  )

  target_link_libraries(gui_custom_pipeline_test
      PRIVATE
      DllHsBaSlicer
      HsBaPipelineTypes
      Boost::unit_test_framework
  )

  target_include_directories(gui_custom_pipeline_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(gui_custom_pipeline_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME gui_custom_pipeline_test COMMAND $<TARGET_FILE:gui_custom_pipeline_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_custom_pipeline_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_custom_pipeline_test
    )
  endif()

  # Policy contrast (same binary, second ctest entry, like the HSBA_PIPELINE_THREADS=1 parity entries):
  # the suite installs "strict" through the C ABI before its first state exists, so passing here proves
  # that the confinement costs the pipeline surface nothing - the scripts never ask for os/io/db.
  add_test(NAME gui_custom_pipeline_test_confined COMMAND $<TARGET_FILE:gui_custom_pipeline_test>)
  set_tests_properties(gui_custom_pipeline_test_confined PROPERTIES
      ENVIRONMENT "HSBA_TEST_LUA_POLICY=strict")

  # subtractive post-processing through the C ABI (band planning, G-code writer, cancellation)
  add_executable(gui_machine_pipeline_test
      GuiApi/machine_pipeline_test.cpp
  )

  target_link_libraries(gui_machine_pipeline_test
      PRIVATE
      DllHsBaSlicer
      HsBaPipelineTypes
      Boost::unit_test_framework
  )

  target_include_directories(gui_machine_pipeline_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(gui_machine_pipeline_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME gui_machine_pipeline_test COMMAND $<TARGET_FILE:gui_machine_pipeline_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_machine_pipeline_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_machine_pipeline_test
    )
  endif()

  # Thread parity (ADR requirement): the same binary re-run with the shared pipeline pool
  # collapsed to a single worker has to satisfy every expectation above on the serial path.
  # The cases use fixed temp-file names, so both entries are pinned serial to keep a -j run
  # from racing the two processes against each other.
  add_test(NAME gui_machine_pipeline_test_single_thread COMMAND $<TARGET_FILE:gui_machine_pipeline_test>)
  set_tests_properties(gui_machine_pipeline_test_single_thread PROPERTIES
      ENVIRONMENT "HSBA_PIPELINE_THREADS=1" RUN_SERIAL TRUE)

  # coating post-processing through the C ABI (zones, robot program, mask images, plating budget)
  add_executable(gui_coating_pipeline_test
      GuiApi/coating_pipeline_test.cpp
  )

  target_link_libraries(gui_coating_pipeline_test
      PRIVATE
      DllHsBaSlicer
      HsBaPipelineTypes
      Boost::unit_test_framework
  )

  target_include_directories(gui_coating_pipeline_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(gui_coating_pipeline_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME gui_coating_pipeline_test COMMAND $<TARGET_FILE:gui_coating_pipeline_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_coating_pipeline_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_coating_pipeline_test
    )
  endif()

  # Same thread-parity entry as the subtractive pipeline: slice, spray and mask stages fan out
  # over ParallelForLayers, so the serial path must reproduce every program and mask set.
  add_test(NAME gui_coating_pipeline_test_single_thread COMMAND $<TARGET_FILE:gui_coating_pipeline_test>)
  set_tests_properties(gui_coating_pipeline_test_single_thread PROPERTIES
      ENVIRONMENT "HSBA_PIPELINE_THREADS=1" RUN_SERIAL TRUE)

  # text CSG through the C ABI (capability probe, script build, failure reasons).
  # Gated on the compile state cadmodel publishes, not on the CAD target: the kernel is still
  # needed for STEP loading in a build that left the DRAW bridge out (HSBA_ENABLE_TEXT_CSG=OFF via
  # AUTO, which is what a REST server build resolves to), and every case here requires the bridge.
  if(HSBA_TEXT_CSG_ENABLED)
    add_executable(gui_csg_cabi_test
        GuiApi/csg_cabi_test.cpp
    )

    target_link_libraries(gui_csg_cabi_test
        PRIVATE
        DllHsBaSlicer
        HsBaPipelineTypes
        Boost::unit_test_framework
    )

    target_include_directories(gui_csg_cabi_test PRIVATE ${CMAKE_SOURCE_DIR})
    target_compile_definitions(gui_csg_cabi_test PRIVATE BOOST_TEST_DYN_LINK)
    enable_testing()
    add_test(NAME gui_csg_cabi_test COMMAND $<TARGET_FILE:gui_csg_cabi_test>)
    if(TARGET HsBaCsgWorker)
      add_dependencies(gui_csg_cabi_test HsBaCsgWorker)
      set_tests_properties(gui_csg_cabi_test PROPERTIES
        ENVIRONMENT "HSBA_CSG_WORKER_PATH=$<TARGET_FILE:HsBaCsgWorker>"
      )
    endif()

    if(HSBA_RUN_TESTS_AFTER_BUILD)
      add_custom_command(TARGET gui_csg_cabi_test POST_BUILD
        COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_csg_cabi_test
      )
    endif()
  endif()

  # triangle export through the C ABI (HsBaGetModelTriangles / HsBaFreeModelTriangles).
  # Not gated on the CAD kernel: the case feeds itself an ASCII STL cube, so plain
  # mesh loading is the only capability it exercises.
  add_executable(gui_triangle_export_test
    GuiApi/triangle_export_cabi_test.cpp
  )

  target_link_libraries(gui_triangle_export_test
      PRIVATE
      DllHsBaSlicer
      Boost::unit_test_framework
  )

  target_include_directories(gui_triangle_export_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(gui_triangle_export_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME gui_triangle_export_test COMMAND $<TARGET_FILE:gui_triangle_export_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_triangle_export_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_triangle_export_test
    )
  endif()

  # Lua policy through the C ABI (HsBaSetLuaPolicy and friends). Deliberately linked without
  # HsBaSlicerUtils: the only evidence that counts is what a run started inside the DLL sees, since
  # HsBaSlicerUtils is also statically linked into the REST executable and would carry its own copy.
  add_executable(gui_lua_policy_cabi_test
    GuiApi/lua_policy_cabi_test.cpp
  )

  target_link_libraries(gui_lua_policy_cabi_test
      PRIVATE
      DllHsBaSlicer
      HsBaPipelineTypes
      Boost::unit_test_framework
  )

  target_include_directories(gui_lua_policy_cabi_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(gui_lua_policy_cabi_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME gui_lua_policy_cabi_test COMMAND $<TARGET_FILE:gui_lua_policy_cabi_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET gui_lua_policy_cabi_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R gui_lua_policy_cabi_test
    )
  endif()
endif()

# ---------------------------------------------------------------------------
# C++20 module smoke tests. Unlike the GuiApi tests these link ModuleHsBaSlicer
# and drive the native class API via `import hsba.slicer;`, so they are gated on
# the same feature probe (HSBA_SLICER_MODULE) that builds the module target. The
# module propagates its FILE_SET/BMI through PUBLIC linking, exactly like the
# lib_sample_module consumer.
# ---------------------------------------------------------------------------
if(HSBA_SLICER_MODULE AND TARGET ModuleHsBaSlicer)
  add_executable(module_hsba_slicer_test
      Module/hsba_slicer_module_test.cpp
  )

  target_link_libraries(module_hsba_slicer_test
      PRIVATE
      ModuleHsBaSlicer
      HsBaPipelineTypes
      Eigen3::Eigen
      Boost::unit_test_framework
  )

  target_include_directories(module_hsba_slicer_test PRIVATE ${CMAKE_SOURCE_DIR})
  target_compile_definitions(module_hsba_slicer_test PRIVATE BOOST_TEST_DYN_LINK)

  enable_testing()
  add_test(NAME module_hsba_slicer_test COMMAND $<TARGET_FILE:module_hsba_slicer_test>)

  if(HSBA_RUN_TESTS_AFTER_BUILD)
    add_custom_command(TARGET module_hsba_slicer_test POST_BUILD
      COMMAND ${CMAKE_CTEST_COMMAND} -V -R module_hsba_slicer_test
    )
  endif()
endif()

# ---------------------------------------------------------------------------
# REST API server unit tests. Gated by HSBA_BUILD_REST_API, the same option that
# builds HsBaSlicerRestServer, so a default build neither builds restapi nor
# advertises tests for it. Every case links HsBaSlicerRestApi - the shared
# implementation library the server itself links - so these tests always compile
# the real HTTP layer (routes.cpp) instead of a hand-picked subset of sources.
# ---------------------------------------------------------------------------
if(HSBA_BUILD_REST_API)
  # content_negotiate_test
  add_executable(restapi_content_negotiate_test
    RestApi/content_negotiate_test.cpp)
  target_link_libraries(restapi_content_negotiate_test PRIVATE
    HsBaSlicerRestApi
    Boost::unit_test_framework)
  target_compile_definitions(restapi_content_negotiate_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME restapi_content_negotiate_test COMMAND $<TARGET_FILE:restapi_content_negotiate_test>)

  # config_roundtrip_test
  add_executable(restapi_config_roundtrip_test
    RestApi/config_roundtrip_test.cpp)
  target_link_libraries(restapi_config_roundtrip_test PRIVATE
    HsBaSlicerRestApi
    Boost::unit_test_framework)
  target_compile_definitions(restapi_config_roundtrip_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME restapi_config_roundtrip_test COMMAND $<TARGET_FILE:restapi_config_roundtrip_test>)

  # job_manager_test
  add_executable(restapi_job_manager_test
    RestApi/job_manager_test.cpp)
  target_link_libraries(restapi_job_manager_test PRIVATE
    HsBaSlicerRestApi
    Boost::unit_test_framework)
  target_compile_definitions(restapi_job_manager_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME restapi_job_manager_test COMMAND $<TARGET_FILE:restapi_job_manager_test>)

  # auth_gate_test (pure policy decisions + ini parsing)
  add_executable(restapi_auth_gate_test
    RestApi/auth_gate_test.cpp)
  target_link_libraries(restapi_auth_gate_test PRIVATE
    HsBaSlicerRestApi
    Boost::unit_test_framework)
  target_compile_definitions(restapi_auth_gate_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME restapi_auth_gate_test COMMAND $<TARGET_FILE:restapi_auth_gate_test>)

  # upload_store_test (upload pool + name sanitizing + [upload] ini normalization)
  add_executable(restapi_upload_store_test
    RestApi/upload_store_test.cpp)
  target_link_libraries(restapi_upload_store_test PRIVATE
    HsBaSlicerRestApi
    Boost::unit_test_framework)
  target_compile_definitions(restapi_upload_store_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME restapi_upload_store_test COMMAND $<TARGET_FILE:restapi_upload_store_test>)

  # endpoint_http_test (the production route table on a real cpp-httplib listener, driven
  # by an HTTP client: status codes, download headers, multipart uploads and the auth gate)
  # header-only cpp-httplib plus Boost.Test exceeds the MSVC 65535 section limit in one TU
  if(MSVC)
    set_source_files_properties(RestApi/endpoint_http_test.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
  endif()
  add_executable(restapi_endpoint_http_test
    RestApi/endpoint_http_test.cpp)
  target_link_libraries(restapi_endpoint_http_test PRIVATE
    HsBaSlicerRestApi
    Boost::unit_test_framework)
  target_compile_definitions(restapi_endpoint_http_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME restapi_endpoint_http_test COMMAND $<TARGET_FILE:restapi_endpoint_http_test>)

  # lua_policy_test ([lua] ini parsing, environment precedence, preset path containment and the rule
  # that an uploaded script is never a host preset script)
  add_executable(restapi_lua_policy_test
    RestApi/lua_policy_test.cpp)
  target_link_libraries(restapi_lua_policy_test PRIVATE
    HsBaSlicerRestApi
    Boost::unit_test_framework)
  target_compile_definitions(restapi_lua_policy_test PRIVATE BOOST_TEST_DYN_LINK)
  enable_testing()
  add_test(NAME restapi_lua_policy_test COMMAND $<TARGET_FILE:restapi_lua_policy_test>)
endif()