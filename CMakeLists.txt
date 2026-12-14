# CMakeList.txt: 顶层 CMake 项目文件，在此处执行全局配置
# 并包含子项目。
#
cmake_minimum_required (VERSION 3.28)

# All static libraries linked into shared libraries (DllHsBaSlicer.so) require -fPIC
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# b1e15efef6758eaa0beb0a8732cfa66f6a68a81d

#force utf-8
if(MSVC)
  add_compile_options("$<$<C_COMPILER_ID:MSVC>:/utf-8>")
  add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
endif()

#add Debug suffix
set(CMAKE_DEBUG_POSTFIX "d")  
set_target_properties(${TARGET_NAME} PROPERTIES DEBUG_POSTFIX "d") 

project("HsBaSlicer" VERSION 1.0.0)

# Standard selection after project() so CMAKE_C_COMPILER_ID/_VERSION are known
# for the C23 probe below (they are empty before project()). The Android C++20
# feature-check fix lives in static_check/feature_check.cmake.
if(CMAKE_VERSION VERSION_GREATER 3.12)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  # Prefer C11 for C sources so features like _Generic are available when supported
  # if able use C23
  if(CMAKE_VERSION VERSION_GREATER 3.23)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU"
      AND CMAKE_C_COMPILER_VERSION VERSION_GREATER_EQUAL 13)
        set(CMAKE_C_STANDARD 23)
    elseif(CMAKE_C_COMPILER_ID MATCHES "Clang"
       AND CMAKE_C_COMPILER_VERSION VERSION_GREATER_EQUAL 16)
      set(CMAKE_C_STANDARD 23)
    elseif(CMAKE_C_COMPILER_ID STREQUAL "MSVC"
       AND CMAKE_C_COMPILER_VERSION VERSION_GREATER_EQUAL 19.36)
      set(CMAKE_C_STANDARD 23)
    else()
      set(CMAKE_C_STANDARD 11)
    endif()
  else()
    set(CMAKE_C_STANDARD 11)
  endif()
  set(CMAKE_C_STANDARD_REQUIRED ON)
endif()

# CMake >= 4.5 turns std-module dependency scanning on by default for toolchains
# that advertise module support, injecting an "import std;" synth target into
# every C++20 target at build time. Under the Android NDK that synth resolves
# host libstdc++ headers (/usr/include/c++/15/bits/std.cc) which are absent
# from the sysroot, so plain targets like HsBaSlicerProto fail ninja scanning.
# The project never uses "import std;", so disable scanning when cross-building
# (native/desktop module builds keep their current behavior).
if(CMAKE_CROSSCOMPILING)
  set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
endif()

# 禁用 CMake 用户/系统包注册表：历史 spike 构建（export(PACKAGE)）会把过期路径
# （如 out/spike/occtcfg3 的 OpenCASCADE）注入 find_package，污染正常配置。
# 依赖统一由 vcpkg 工具链与显式 *_DIR 提供，不依赖机器级注册表状态。
set(CMAKE_FIND_USE_PACKAGE_REGISTRY OFF)
set(CMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY OFF)

include_directories(${CMAKE_SOURCE_DIR})

# Include static feature checks and run them early so results can influence configuration
include(${CMAKE_SOURCE_DIR}/static_check/feature_check.cmake)

# Run required feature checks (fatal if missing)
check_cxx_feature_concepts(HAS_CXX_CONCEPTS)
check_cxx_feature_ranges(HAS_CXX_RANGES)
check_cxx_feature_source_location(HAS_CXX_SOURCE_LOCATION)
check_cxx_feature_nttp_class(HAS_CXX_NTTP_CLASS)
check_cxx_feature_nttp_fp(HAS_CXX_NTTP_FP)
check_cxx_feature_template_template_matching(HAS_CXX_TT_MATCH)
check_c_feature_GENERIC(HAS_C_GENERIC_GENERIC)

if(NOT HAS_CXX_CONCEPTS)
  message(FATAL_ERROR "Compiler does not support C++ concepts (required)")
endif()
if(NOT HAS_CXX_RANGES)
  message(FATAL_ERROR "Compiler does not support C++ ranges (required)")
endif()
if(NOT HAS_CXX_SOURCE_LOCATION)
  message(FATAL_ERROR "Compiler does not support std::source_location (required)")
endif()
if(NOT HAS_CXX_NTTP_CLASS)
  message(FATAL_ERROR "Compiler does not support class-type non-type template parameters (required)")
endif()
if(NOT HAS_CXX_NTTP_FP)
  message(WARNING "Compiler does not support floating-point non-type template parameters; falling back where possible.")
  add_compile_definitions(HSBA_NO_NTTP_FP)
else()
  add_compile_definitions(HSBA_HAS_NTTP_FP)
endif()
if(NOT HAS_CXX_TT_MATCH)
  message(FATAL_ERROR "Compiler does not support template-template parameter matching required by P0522R0")
endif()
if(NOT HAS_C_GENERIC_GENERIC)
  message(WARNING "C compiler does not support _Generic. Some C code may rely on C11 _Generic; falling back where possible.")
  add_compile_definitions(HSBA_NO_C_GENERIC)
else()
  add_compile_definitions(HSBA_HAS_C_GENERIC)
endif()

# Optional checks: coroutines, explicit this, C23 constexpr
check_cxx_feature_coroutines(HAS_CXX_COROUTINES)
check_cxx_feature_explicit_this(HAS_CXX_EXPLICIT_THIS)
check_c_feature_c23_constexpr(HAS_C_C23_CONSTEXPR)

if(HAS_CXX_COROUTINES)
  message(STATUS "Compiler supports C++ coroutines")
  add_compile_definitions(HSBA_HAS_CXX_COROUTINES)
endif()
if(HAS_CXX_EXPLICIT_THIS)
  message(STATUS "Compiler supports explicit object parameter (explicit this)")
  add_compile_definitions(HSBA_HAS_CXX_EXPLICIT_THIS)
endif()
if(HAS_C_C23_CONSTEXPR)
  message(STATUS "C compiler appears to support C23 constexpr-style features")
  add_compile_definitions(HSBA_HAS_C23_CONSTEXPR)
endif()

# Code coverage (gcov/gcovr): instruments all targets with --coverage and adds
# a "coverage" target that gates line coverage (core 45% / other 25% by
# default, see cmake/coverage.cmake). Intended for GCC/Clang (Linux/WSL/CI).
option(HSBA_COVERAGE "Build with gcov coverage instrumentation and add 'coverage' target" OFF)
if(HSBA_COVERAGE)
  include(${CMAKE_SOURCE_DIR}/cmake/coverage.cmake)
endif()

#Todo:add defined for gamer console

# C++20 modules support (optional)
option(HSBA_SLICER_MODULE "Build ModuleHsBaSlicer C++20 module wrapper" ON)
check_cxx_modules_support(HAS_CXX_MODULES)
if(HSBA_SLICER_MODULE AND CMAKE_CROSSCOMPILING)
  # Std-module scanning is disabled globally when cross-compiling (see above),
  # which also stops CMake from wiring named-module BMIs into importers; the
  # wrapper and lib_sample_module ("import hsba.slicer;") could not be built.
  # NDK clang module BMI chains are untested here anyway; mobile consumers use
  # the LibHsBaSlicer header API or the DllHsBaSlicer C ABI.
  message(STATUS "Cross-compiling: C++20 module scan disabled; HSBA_SLICER_MODULE disabled.")
  set(HSBA_SLICER_MODULE OFF)
elseif(HSBA_SLICER_MODULE AND HAS_CXX_MODULES)
  # The wrapper's exported interface reaches internal-linkage names declared by
  # its global module fragment headers (Eigen's `const int Dynamic`, libstdc++
  # internals) plus pipeline_types.h's `static inline` defaults. Toolchains that
  # reject that outright cannot build the wrapper at all; see feature_check.cmake
  # for the probe and for the warning switch that makes it tolerable.
  check_cxx_modules_tu_local_exposure(HSBA_MODULES_TU_LOCAL_OK HSBA_MODULES_TU_LOCAL_FLAGS)
  if(NOT HSBA_MODULES_TU_LOCAL_OK)
    message(STATUS "C++20 modules: GMF headers expose TU-local entities and ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} treats it as an error; HSBA_SLICER_MODULE disabled. Use the LibHsBaSlicer header API or the DllHsBaSlicer C ABI, or build with GCC >= 16.")
    set(HSBA_SLICER_MODULE OFF)
  endif()
endif()
if(HSBA_SLICER_MODULE AND HAS_CXX_MODULES)
  message(STATUS "C++20 modules supported; ModuleHsBaSlicer will be built")
  add_compile_definitions(HSBA_HAS_CXX_MODULES)
else()
  if(HSBA_SLICER_MODULE AND NOT HAS_CXX_MODULES)
    message(STATUS "C++20 modules not supported by current toolchain; HSBA_SLICER_MODULE disabled.")
  endif()
  set(HSBA_SLICER_MODULE OFF)
endif()

message(STATUS "Configuring for platform: ${CMAKE_SYSTEM_NAME}")

#VCPKG triplet
if(DEFINED VCPKG_TARGET_TRIPLET)
  message(STATUS "VCPKG_TARGET_TRIPLET is defined: ${VCPKG_TARGET_TRIPLET}")
  # Xbox or other game console
  if(VCPKG_TARGET_TRIPLET MATCHES "xbox" OR VCPKG_TARGET_TRIPLET MATCHES "switch"
     OR VCPKG_TARGET_TRIPLET MATCHES "playstation" OR VCPKG_TARGET_TRIPLET MATCHES "stadia")
    add_compile_definitions(HSBA_IS_GAME_CONSOLE)
    add_compile_definitions(HSBA_GAME_CONSOLE_${VCPKG_TARGET_TRIPLET})
    #add_options for disable features on game console, such as logger, or use other logger for game console
    set(HSBA_GAME_CONSOLE ON CACHE BOOL "Building for game console" FORCE)
    message(STATUS "Building for game console: ${VCPKG_TARGET_TRIPLET}")
  else()
    set(HSBA_GAME_CONSOLE OFF CACHE BOOL "Not building for game console" FORCE)
  endif()
else()
  message(STATUS "VCPKG_TARGET_TRIPLET is not defined.")
endif()

if(WIN32 OR LINUX OR (APPLE AND NOT IOS))
  message(STATUS "Building for desktop platform: ${CMAKE_SYSTEM_NAME}")
  set(HSBA_DESKTOP ON CACHE BOOL "Building for desktop platform" FORCE)
elseif(ANDROID OR IOS)
  message(STATUS "Building for mobile platform: ${CMAKE_SYSTEM_NAME}")
  set(HSBA_MOBILE ON CACHE BOOL "Building for mobile platform" FORCE)
else()
  message(STATUS "Building for unknown platform: ${CMAKE_SYSTEM_NAME}")
endif()

# SVG polygon dump utilities (HsBaSlicer2D: DumpPolygon/DumpPolygons and the Lua
# dumpPolygon/dumpPolygons bindings). Enabled on desktop by default, but can be
# toggled independently of HSBA_DESKTOP. When OFF, all dump code paths and the
# lua_polygon_operations_test are excluded from the build.
if(HSBA_DESKTOP)
  set(_hsba_polygon_dump_default ON)
else()
  set(_hsba_polygon_dump_default OFF)
endif()
option(HSBA_POLYGON_DUMP "Enable SVG polygon dump utilities in HsBaSlicer2D (DumpPolygon/DumpPolygons)" ${_hsba_polygon_dump_default})

# Optional RESTful API server executable (HsBaSlicerRestServer), backed by
# cpp-httplib and exposing the DllHsBaSlicer C ABI over HTTP with JSON/XML
# responses. Desktop-only and OFF by default. The cpp-httplib dependency is
# gated behind the vcpkg "rest-api" manifest feature, so simply flipping this
# option is not enough: the dependency must also be installed by enabling the
# feature (VCPKG_MANIFEST_FEATURES=rest-api or -DVCPKG_MANIFEST_FEATURES=rest-api).
option(HSBA_BUILD_REST_API "Build optional RESTful API server executable (HsBaSlicerRestServer)" OFF)
if(HSBA_BUILD_REST_API AND NOT HSBA_DESKTOP)
  set(HSBA_BUILD_REST_API OFF CACHE BOOL "REST API server is desktop-only" FORCE)
  message(STATUS "HSBA_BUILD_REST_API disabled on non-desktop platform (${CMAKE_SYSTEM_NAME}).")
endif()
if(HSBA_BUILD_REST_API)
  # Mirror the HSBA_COPL detection pattern: confirm the vcpkg rest-api feature
  # (and thus cpp-httplib) is active before configuring the subdirectory.
  set(_hsba_rest_api_feature_active OFF)
  if(DEFINED ENV{VCPKG_MANIFEST_FEATURES} AND "$ENV{VCPKG_MANIFEST_FEATURES}" MATCHES "(^|;)rest-api(;|$)")
    set(_hsba_rest_api_feature_active ON)
  elseif(DEFINED VCPKG_MANIFEST_FEATURES AND "${VCPKG_MANIFEST_FEATURES}" MATCHES "(^|;)rest-api(;|$)")
    set(_hsba_rest_api_feature_active ON)
  else()
    include(FindPackageHandleStandardArgs QUIET)
    # vcpkg port "cpp-httplib" installs the CMake package under the name "httplib".
    find_package(httplib CONFIG QUIET)
    if(httplib_FOUND)
      set(_hsba_rest_api_feature_active ON)
    endif()
  endif()
  if(NOT _hsba_rest_api_feature_active)
    message(FATAL_ERROR
      "HSBA_BUILD_REST_API=ON requires the cpp-httplib dependency. Re-configure with the vcpkg "
      "rest-api manifest feature enabled, e.g. set VCPKG_MANIFEST_FEATURES=rest-api (or append it to "
      "the existing list) so cpp-httplib gets installed.")
  endif()
  message(STATUS "RESTful API server enabled (HsBaSlicerRestServer).")
endif()

# Text CSG is a full Tcl interpreter (OCCT DRAW), run by a short-lived worker process so Tcl exit or a
# native crash cannot take down the DLL host. It is not an OS sandbox: scripts still have the worker's
# filesystem/process permissions, so a network-facing server must keep the feature off by default.
# AUTO follows the HSBA_COPL pattern; naming ON or OFF decides it regardless of what else is configured.
# The resolution stays here rather than in cadmodel so a re-configure of an old tree follows the current
# options instead of a cached yes.
#
# cadmodel/CMakeLists.txt is the reader: when the resolved value is off, USE_OCCT_DRAW stays
# undefined even if the package provides DRAW, and HSBA_TEXT_CSG_DISABLED is defined instead - that
# is what masks the feature in every layer above the CAD kernel (the Lua binding raises a catchable
# error, the C ABI probe answers 0, the tests assert the degradation). The dependency itself is the
# "text-csg" vcpkg manifest feature; a deployment build can drop that too
# (VCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON plus an explicit feature list) so Tcl is not even built.
set(HSBA_ENABLE_TEXT_CSG "AUTO" CACHE STRING
    "Compile the OCCT DRAW text CSG bridge and its isolated worker (AUTO/ON/OFF)")
set_property(CACHE HSBA_ENABLE_TEXT_CSG PROPERTY STRINGS AUTO ON OFF)
if(HSBA_ENABLE_TEXT_CSG STREQUAL "AUTO")
  if(HSBA_BUILD_REST_API)
    set(HSBA_ENABLE_TEXT_CSG OFF)
    message(STATUS "Text CSG bridge left out because the REST server is built "
                   "(HSBA_ENABLE_TEXT_CSG=AUTO); pass -DHSBA_ENABLE_TEXT_CSG=ON to keep it.")
  else()
    set(HSBA_ENABLE_TEXT_CSG ON)
  endif()
endif()

# Copyleft kernels (CGAL, OpenCascade) are only installed by the vcpkg "copyleft"
# manifest feature. HSBA_COPL is tri-state:
#   AUTO - detect: VCPKG_MANIFEST_FEATURES env -> VCPKG_MANIFEST_NO_DEFAULT_FEATURES env
#          -> probe whether CGAL/OpenCascade are installed (vcpkg manifest install
#          happens during toolchain load, so packages are already in place here;
#          note default-features are NOT listed in VCPKG_MANIFEST_FEATURES)
#   ON/OFF - force explicitly
set(HSBA_COPL "AUTO" CACHE STRING "Link copyleft kernels (CGAL, OpenCascade); switches project license to GPL-3.0-or-later (AUTO/ON/OFF)")
set_property(CACHE HSBA_COPL PROPERTY STRINGS AUTO ON OFF)

if(HSBA_COPL STREQUAL "AUTO")
  if(DEFINED ENV{VCPKG_MANIFEST_FEATURES} AND "$ENV{VCPKG_MANIFEST_FEATURES}" MATCHES "copyleft")
    set(_HSBA_COPL_DETECTED ON)
  elseif(DEFINED ENV{VCPKG_MANIFEST_NO_DEFAULT_FEATURES} AND NOT "$ENV{VCPKG_MANIFEST_NO_DEFAULT_FEATURES}" MATCHES "^(0|OFF|FALSE|N)$")
    # Default features (incl. copyleft) explicitly disabled
    set(_HSBA_COPL_DETECTED OFF)
  else()
    # Probe for installed copyleft kernels (vcpkg manifest default-features or system install)
    find_package(CGAL CONFIG QUIET)
    find_package(OpenCASCADE CONFIG QUIET)
    if(CGAL_FOUND OR OpenCASCADE_FOUND)
      set(_HSBA_COPL_DETECTED ON)
    else()
      set(_HSBA_COPL_DETECTED OFF)
    endif()
  endif()
  set(HSBA_COPL ${_HSBA_COPL_DETECTED})
endif()

if(HSBA_COPL)
  message(STATUS "Copyleft kernels enabled (CGAL, OpenCascade); project license will be GPL-3.0-or-later")
  add_compile_definitions(HSBA_COPL)
else()
  message(STATUS "Copyleft kernels disabled; project license will be MIT")
endif()

find_package(PkgConfig REQUIRED)

#Tripartite library needed

#Boost
if(WIN32)
ADD_DEFINITIONS(-DBOOST_LOG_DYN_LINK)
find_package(Boost REQUIRED log)
elseif(ANDROID OR IOS OR HSBA_GAME_CONSOLE)
  #no log on android, use __android_log_print
  #no log on ios, use os_log
  #no log on game console, use other log or no log
  find_package(Boost REQUIRED)
else()
find_package(Boost REQUIRED log_setup log)
endif()

include_directories(${Boost_INCLUDE_DIRS})

#Clipper2
pkg_check_modules(Clipper2 REQUIRED IMPORTED_TARGET Clipper2)

#runtime dll/so/dylib loader
option(HSBA_USE_DLL_LOADER "Use dynamic library loader" ON)
if(HSBA_DESKTOP)
  message(STATUS "Dynamic library loader enabled for desktop platform.")
elseif(ANDROID)
  set(HSBA_USE_DLL_LOADER OFF CACHE BOOL "Disable dynamic library loader on non-desktop platforms" FORCE)
  add_compile_definitions(HSBA_NO_DLL_LOADER)
  message(STATUS "Dynamic library loader may have limited support on Android Native Development Kit (NDK) due to platform restrictions.")
else()
  set(HSBA_USE_DLL_LOADER OFF CACHE BOOL "Disable dynamic library loader on non-desktop platforms" FORCE)
  add_compile_definitions(HSBA_NO_DLL_LOADER)
  message(STATUS "Dynamic library loader disabled on non-desktop platform.")
endif()

#Compress
#miniz
find_package(miniz CONFIG REQUIRED)
#use bit7z operator zipper
option(HSBA_HSBA_USE_BIT7Z "use bit7z" ON)

if(NOT HSBA_DESKTOP)
  set(HSBA_HSBA_USE_BIT7Z OFF CACHE BOOL "Disable bit7z on non-desktop platforms" FORCE)
  message(STATUS "Bit7z disabled on non-desktop platform.")
endif()

if(HSBA_HSBA_USE_BIT7Z)
	add_compile_definitions(HSBA_USE_BIT7Z)
	find_package(bit7z CONFIG REQUIRED)
endif()

option(HSBA_ENABLE_THREAD_POOL_COROUTINE "Enable coroutine support in thread pool" ON)

if(HSBA_ENABLE_THREAD_POOL_COROUTINE)
  add_compile_definitions(HSBA_ENABLE_THREAD_POOL_COROUTINE)
endif()

#Protobuf
find_package(Protobuf CONFIG REQUIRED)

#RapidJSON
find_package(RapidJSON CONFIG REQUIRED)

#Eigen3
find_package(Eigen3 CONFIG REQUIRED)

#OpenSSL
find_package(OpenSSL REQUIRED)

#OpenCV
if(NOT IOS AND NOT HSBA_GAME_CONSOLE)
  find_package(OpenCV REQUIRED)
  add_compile_definitions(HAS_OPENCV)
endif()

#Option for kernel

#Mesh_kernel
find_package(libigl CONFIG REQUIRED)
if(NOT IOS AND NOT HSBA_GAME_CONSOLE AND HSBA_COPL)
  find_package(CGAL CONFIG REQUIRED)
  add_compile_definitions(USE_CGAL)
  message("Use CGAL and igl enable boolean operations or other features.")
endif()
add_compile_definitions(USE_IGL)
message("Use igl as mesh kernel.")

# glTF colour source (cgltf, MIT, no dependencies): a declared manifest dependency, but probed
# quietly because the coating pipeline is the only consumer and a build without it simply keeps
# the .obj/.ply colour formats instead of failing to configure. The port installs headers only and
# ships no config package, so the include directory is probed directly.
find_path(CGLTF_INCLUDE_DIRS "cgltf.h")
include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(cgltf REQUIRED_VARS CGLTF_INCLUDE_DIRS)
mark_as_advanced(CGLTF_INCLUDE_DIRS)
if(cgltf_FOUND)
  add_compile_definitions(USE_GLTF)
  message("Use cgltf as glTF colour source reader.")
else()
  message("cgltf not found: .glb/.gltf colour sources are not available in this build.")
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_compile_definitions(DISABLE_BOOLEAN_OPERATIONS)
  message("Disable boolean operations in Debug configuration for CGAL and IGL.")
  message("Boolean operations may be slow and cause high memory usage in Debug mode.")
endif()

# Model object pool size: 10 when copyleft kernels (CGAL/OCCT) are available so
# boolean operations can hold multiple models, 1 otherwise
if(NOT IOS AND NOT HSBA_GAME_CONSOLE AND HSBA_COPL)
  add_compile_definitions(HSBA_MODEL_POOL_SIZE=10)
else()
  add_compile_definitions(HSBA_MODEL_POOL_SIZE=1)
endif()

#CAD_kernel
#OpenCascade
#copyleft kernel, only linked when HSBA_COPL is enabled
#disable if andoird and IOS
#Todo: disable if not support OpenCascade, or use other CAD kernel
if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE AND HSBA_COPL)
  find_package(OpenCASCADE CONFIG REQUIRED)
  message("Use occt as cad kernel.")
  add_compile_definitions(USE_OCCT)
  add_compile_definitions(USE_CAD_KERNEL)
endif()

#Point Cloud Library
#openvdb
#disable if andoird and IOS
if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE)
  find_package(OpenVDB CONFIG REQUIRED)
  message("Use openvdb for point cloud and volumetric data.")
  add_compile_definitions(USE_OPENVDB)
endif()

#sqlpp11 with SQLite3 MySQL PostgreSQL
if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE)
	find_package(Sqlpp11 CONFIG REQUIRED COMPONENTS SQLite3 MySQL PostgreSQL)
	add_compile_definitions(HSBA_USE_MYSQL)
	add_compile_definitions(HSBA_USE_PGSQL)
else()
	find_package(Sqlpp11 CONFIG REQUIRED COMPONENTS SQLite3)
endif()

#Lua
find_package(Lua REQUIRED)

#tinyxml2
find_package(tinyxml2 CONFIG REQUIRED)

#yaml-cpp
find_package(yaml-cpp CONFIG REQUIRED)

#magic_enum
find_package(magic_enum CONFIG REQUIRED)

#protobuf out
option(HSBA_PROTOBUF_OUT "protobuf out source" ON)

#Todo: if eigen3 version higher and has matrix hasher,add define eigen_std_hash

#copy logcfg.ini to exe output directory
# Unify output directories on all platforms so that executables, shared libraries,
# and resources end up in the same directory.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")

# file(COPY) runs at configure time, so use CMAKE_BUILD_TYPE (not $<CONFIG>)
if(CMAKE_BUILD_TYPE)
  file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/utils/logcfg.ini
       DESTINATION "${CMAKE_BINARY_DIR}/bin/${CMAKE_BUILD_TYPE}")
  if(HSBA_BUILD_REST_API)
    file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/restapi/restapi.ini
         DESTINATION "${CMAKE_BINARY_DIR}/bin/${CMAKE_BUILD_TYPE}")
  endif()
endif()

# static or dynamic
option(BUILD_SHARED_LIBS "Build using shared libraries" ON)
# set from VCPKG_TARGET_TRIPLE
if(DEFINED VCPKG_TARGET_TRIPLET)
  message("VCPKG_TARGET_TRIPLET is defined: ${VCPKG_TARGET_TRIPLET}")
# for Windows and Xbox default dynamic, Linux and android default static
  if((VCPKG_TARGET_TRIPLET MATCHES "windows" OR VCPKG_TARGET_TRIPLET MATCHES "xbox") AND NOT VCPKG_TARGET_TRIPLET MATCHES "static")
	set(BUILD_SHARED_LIBS ON CACHE BOOL "Build using shared libraries" FORCE)
	message("Set BUILD_SHARED_LIBS to ON for Windows dynamic.")
# if match dynamic use dynamic
  elseif(VCPKG_TARGET_TRIPLET MATCHES "dynamic")
	set(BUILD_SHARED_LIBS ON CACHE BOOL "Build using shared libraries" FORCE)
	message("Set BUILD_SHARED_LIBS to ON for dynamic.")
  elseif(VCPKG_TARGET_TRIPLET MATCHES "linux" OR VCPKG_TARGET_TRIPLET MATCHES "android" OR VCPKG_TARGET_TRIPLET MATCHES "static")
	set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build using shared libraries" FORCE)
	message("Set BUILD_SHARED_LIBS to OFF for Linux or Android or MacOS static.")
#other use static
  else()
	set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build using shared libraries" FORCE)
	message("Set BUILD_SHARED_LIBS to OFF for other static.")
  endif()
else()
  message("VCPKG_TARGET_TRIPLET is not defined.")
endif()

#test
# Declared before the subdirectory section on purpose: HsBaSlicerBase gates the
# AnyObject mockit-like stubbing facility on HSBA_SLICER_USE_TESTS (see
# base/CMakeLists.txt), so the option must already exist when "base" is added.
option(HSBA_SLICER_USE_TESTS "use tests" ON)
if(ANDROID OR IOS OR HSBA_GAME_CONSOLE)
  set(HSBA_SLICER_USE_TESTS OFF CACHE BOOL "use tests" FORCE)
  message(STATUS "Tests disabled on Android, iOS, or game consoles due to output limitations.")
endif()
if(NOT DEFINED HSBA_SLICER_RUN_TESTS_AFTER_BUILD)
  set(HSBA_SLICER_RUN_TESTS_AFTER_BUILD ON CACHE BOOL "Run tests after build" ON)
endif()
if(CMAKE_CROSSCOMPILING)
  set(HSBA_SLICER_RUN_TESTS_AFTER_BUILD OFF CACHE BOOL "Run tests after build" FORCE)
  message(STATUS "Cross-compiling: test executables will be built but not executed.")
endif()

# ---------------------------------------------------------------------------
# Windows: UTF-8 active code page manifest for the executables we own.
# Embedding <activeCodePage>UTF-8</activeCodePage> makes GetACP() return 65001
# for the process, so narrow char* paths handed to libigl/CGAL/OpenCASCADE/
# OpenVDB/miniz (which use fopen/CreateFileA) are interpreted as UTF-8 and
# converted to UTF-16 by the CRT -- enabling full non-ASCII model/result file
# names. It also turns utf8_to_local() into a pass-through. The DLL consumers
# (DllHsBaSlicer) inherit the host executable's manifest, so this only applies
# to the desktop executables built here.
#
# The helper is defined here (before add_subdirectory) so every executable's own
# CMakeLists can call hsba_apply_utf8_codepage(<target>) in the directory where
# its target was created (add_custom_command TARGET requires same-directory
# scope). It is a no-op on non-MSVC / non-Windows toolchains.
# ---------------------------------------------------------------------------
include(${CMAKE_SOURCE_DIR}/cmake/HsBaWindowsUtf8.cmake)

# subdirectory。
add_subdirectory("third_parts_without_vcpkg")
add_subdirectory("proto")
add_subdirectory("base")
add_subdirectory("cipher")
add_subdirectory("utils")
if(HSBA_GAME_CONSOLE)
  LOG(WARNING "Logger is not supported on Game Consoles")
else()
  add_subdirectory("logger")
endif()
add_subdirectory("2D")
add_subdirectory("paths")
add_subdirectory("fileoperator")
add_subdirectory("meshmodel")
if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE AND HSBA_COPL)
  add_subdirectory("cadmodel")
endif()
if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE)
  add_subdirectory("pointcloud")
endif()
add_subdirectory("preprocess")
add_subdirectory("support")
add_subdirectory("pipelinetypes")
add_subdirectory("convert")
add_subdirectory("LibHsBaSlicer")
if(HSBA_SLICER_MODULE)
  add_subdirectory("ModuleHsBaSlicer")
endif()
add_subdirectory("DllHsBaSlicer")
add_subdirectory ("HsBaSlicer")
add_subdirectory("version")

# Optional RESTful API server (desktop-only, gated by HSBA_BUILD_REST_API)
if(HSBA_BUILD_REST_API)
  add_subdirectory("restapi")
endif()

#samples
option(HSBA_SLICER_BUILD_SAMPLES "Build samples" ON)
if(HSBA_SLICER_BUILD_SAMPLES)
  add_subdirectory("samples/FDM")
  add_subdirectory("samples/SLA")
  add_subdirectory("samples/SLS")
  add_subdirectory("samples/SLM")
  add_subdirectory("samples/LOM")
  add_subdirectory("samples/TDP")
  add_subdirectory("samples/WAAM")
  add_subdirectory("samples/Custom")
  add_subdirectory("samples/Machine")
  add_subdirectory("samples/Coating")
  add_subdirectory("samples/CsgModel")
  add_subdirectory("samples/LibHsBaSlicer")
endif()

# ---------------------------------------------------------------------------
# Windows: the UTF-8 active-code-page manifest is applied per-target inside each
# executable's own CMakeLists (hsba_apply_utf8_codepage); see the include above.
# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# Install & Export
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(TARGET HsBaCsgWorker)
  target_compile_definitions(HsBaSlicerCADModel PRIVATE
    "HSBA_CSG_WORKER_INSTALL_BINDIR=\"${CMAKE_INSTALL_BINDIR}\""
  )
endif()

# 安装库目标（RUNTIME → bin, LIBRARY → lib, ARCHIVE → lib）
# 所有内部静态库必须加入导出集，否则 CMake 会报错
set(_HSBA_INSTALL_TARGETS
    DllHsBaSlicer HsBaSlicerLog
    HsBaSlicerBase HsBaSlicerUtils HsBaSlicerMesh
    HsBaSlicer2D HsBaPreprocess HsBaSupport HsBaPaths
    HsBaSlicerFileOperator
    HsBaSlicerProto HsBaCipher
    HsBaVersion
    HsBaSlicerConverter
    HsBaPipelineTypes
)
if(NOT ANDROID AND NOT IOS AND NOT HSBA_GAME_CONSOLE)
  list(APPEND _HSBA_INSTALL_TARGETS HsBaSlicerPointCloud)
  if(HSBA_COPL)
    list(APPEND _HSBA_INSTALL_TARGETS HsBaSlicerCADModel)
  endif()
endif()

# 安装后消费者的头文件搜索接口：伞形目标的公开头全部安装于 include/HsBaSlicer 下，
# 消费者按仓库根相对路径 include（"pipelinetypes/..."、"fdm_pipeline.h" 等）。
# install(TARGETS) 在调用时快照导出属性，故必须设置在其之前。
target_include_directories(LibHsBaSlicer INTERFACE $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer>)
target_include_directories(DllHsBaSlicer INTERFACE $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer>)

# 开源合规：本体协议 + vcpkg 三方库协议（copyright 文件，随当前三元组目录），
# find_package 安装树与二进制分发包（dist 脚本调 cmake --install）均随行携带。
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE.txt
    DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/licenses
)
# 第三方许可索引（version 模块配置时生成，含 boost 等 port 未携带文本的 SPDX/主页）
if(EXISTS "${CMAKE_BINARY_DIR}/version/THIRD-PARTY-NOTICES.txt")
    install(FILES ${CMAKE_BINARY_DIR}/version/THIRD-PARTY-NOTICES.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/licenses
    )
endif()
set(_hsba_vcpkg_share "${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/share")
if(EXISTS "${_hsba_vcpkg_share}")
    # 仅拷各 port 顶层 copyright 文本；boost-* 拆分 port 同为 BSL-1.0 定制协议，
    # 合并到单个 thirdparty/boost 目录，不生成成批 boost-XXX 文件夹。
    install(CODE "
set(_src \"${_hsba_vcpkg_share}\")
set(_dst \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/HsBaSlicer/licenses/thirdparty\")
file(GLOB _hsba_ports LIST_DIRECTORIES true \"\${_src}/*\")
foreach(_p IN LISTS _hsba_ports)
    if(IS_DIRECTORY \"\${_p}\" AND EXISTS \"\${_p}/copyright\")
        get_filename_component(_n \"\${_p}\" NAME)
        if(_n MATCHES \"^boost\")
            set(_n boost)
        endif()
        set(_dir \"\${_dst}/\${_n}\")
        if(NOT EXISTS \"\${_dir}/copyright\")
            file(COPY \"\${_p}/copyright\" DESTINATION \"\${_dir}\")
        endif()
    endif()
endforeach()
")
endif()

# LibHsBaSlicer
install(TARGETS LibHsBaSlicer
    EXPORT HsBaSlicerTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

# Optional RESTful API server executable + default ini
if(HSBA_BUILD_REST_API)
  install(TARGETS HsBaSlicerRestServer
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  )
  install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/restapi/restapi.ini
      DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/HsBaSlicer
  )
endif()

if(TARGET HsBaCsgWorker)
  install(TARGETS HsBaCsgWorker
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  )
endif()

# ModuleHsBaSlicer (C++20 module wrapper)
if(HSBA_SLICER_MODULE)
  install(TARGETS ModuleHsBaSlicer
      EXPORT HsBaSlicerTargets
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
      LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
      ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
      FILE_SET hsba_slicer_modules DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/modules
  )
endif()

# Other targets
install(TARGETS ${_HSBA_INSTALL_TARGETS}
    EXPORT HsBaSlicerTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

# 安装公共头文件 —— DllHsBaSlicer C API
install(FILES
    DllHsBaSlicer/dllexport.h
    DllHsBaSlicer/fdm_pipeline.h
    DllHsBaSlicer/sla_pipeline.h
    DllHsBaSlicer/sls_pipeline.h
    DllHsBaSlicer/slm_pipeline.h
    DllHsBaSlicer/lom_pipeline.h
    DllHsBaSlicer/tdp_pipeline.h
    DllHsBaSlicer/waam_pipeline.h
    DllHsBaSlicer/file_transfer_pipeline.h
    DllHsBaSlicer/custom_pipeline.h
    DllHsBaSlicer/machine_pipeline.h
    DllHsBaSlicer/coating_pipeline.h
    DllHsBaSlicer/param_store_pipeline.h
    DllHsBaSlicer/config_json_pipeline.h
    DllHsBaSlicer/pipeline_convert.h
    DllHsBaSlicer/initialize.h
    DllHsBaSlicer/model_preprocess.h
    DllHsBaSlicer/lua_register.h
    DllHsBaSlicer/lua_policy.h
    DllHsBaSlicer/event_source_register.h
    DllHsBaSlicer/version_info.h
    DllHsBaSlicer/progress_stage.h
    DllHsBaSlicer/geometry_export.h
    DllHsBaSlicer/job_control.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer
)

# pipelinetypes standalone type definitions
install(FILES
    pipelinetypes/pipeline_types.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/pipelinetypes
)

# fileoperator 工艺参数保存流水线（ParamStore）公开头文件
install(FILES
    fileoperator/param_reflect.hpp
    fileoperator/param_convert.hpp
    fileoperator/param_schema.hpp
    fileoperator/param_store.hpp
    # param_schema/param_store 的传递依赖（SQL 适配器抽象层）
    fileoperator/sql_adapter.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/fileoperator
)

# base
install(FILES
    base/IModel.hpp
    base/singleton.hpp
    # 传递闭包：any_object（ParamStore/反射）、error（异常类型）、
    # contracts/concepts/delegate/InplaceVector 被上面已安装头直接/间接 include
    base/any_object.hpp
    base/contracts.hpp
    base/concepts.hpp
    base/delegate.hpp
    base/error.hpp
    base/InplaceVector.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/base
)

# version
install(FILES
    version/version.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer
)

# logger
install(FILES
    logger/logger.hpp
    logger/export.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/logger
)

# LibHsBaSlicer 公开 API
install(FILES
    LibHsBaSlicer/export.h
    LibHsBaSlicer/version_info.hpp
    LibHsBaSlicer/Slice/mesh_slice.hpp
    LibHsBaSlicer/Preprocess/model_preprocess.hpp
    LibHsBaSlicer/Support/fdm_support.hpp
    LibHsBaSlicer/Fill/polygon_fill.hpp
    LibHsBaSlicer/Path/path_generator.hpp
    LibHsBaSlicer/Path/sls_export.hpp
    LibHsBaSlicer/Floor/sla_floor.hpp
    LibHsBaSlicer/ParamStore/param_store_ops.hpp
    LibHsBaSlicer/Pipeline/kernel_types.hpp
    LibHsBaSlicer/Pipeline/fdm_pipeline.hpp
    LibHsBaSlicer/Pipeline/sla_pipeline.hpp
    LibHsBaSlicer/Pipeline/sls_pipeline.hpp
    LibHsBaSlicer/Pipeline/slm_pipeline.hpp
    LibHsBaSlicer/Pipeline/lom_pipeline.hpp
    LibHsBaSlicer/Pipeline/tdp_pipeline.hpp
    LibHsBaSlicer/Pipeline/waam_pipeline.hpp
    LibHsBaSlicer/Pipeline/custom_pipeline.hpp
    LibHsBaSlicer/Pipeline/machine_pipeline.hpp
    LibHsBaSlicer/Pipeline/coating_pipeline.hpp
    LibHsBaSlicer/Extends/lua_pipeline.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/LibHsBaSlicer
)

# LibHsBaSlicer 公开 API 的传递依赖头文件
install(FILES
    2D/FloatPolygons.hpp
    2D/IntPolygon.hpp
    2D/PolygonFill.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/2D
)

install(FILES
    meshmodel/FullTopoModel.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/meshmodel
)

install(FILES
    support/SupportConfig.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/support
)

install(FILES
    paths/IPath.hpp
    paths/pointspath.hpp
    # LibHsBaSlicer/path_generator.hpp 的传递依赖
    paths/gcodepath.hpp
    paths/layerspath.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/paths
)

# convert pipeline conversion headers
install(FILES
    convert/PipelineConfig2Msg.hpp
    convert/Msg2PipelineConfig.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/convert
)

# ---------------------------------------------------------------------------
# proto：协议源文件 + protobuf 生成代码
# 不依赖 HSBA_PROTOBUF_OUT：协议定义与 C++ 生成代码随库始终导出，
# 便于消费者按 ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/proto 下的 .proto
# 重新生成其它语言代码或对齐 protobuf 版本重新编译。
# ---------------------------------------------------------------------------

# .proto 协议源文件（权威协议定义）
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/proto/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/proto
    FILES_MATCHING PATTERN "*.proto"
)

# proto 生成的 C++ 头文件（编译期使用，与 HsBaSlicerProto 的 INSTALL_INTERFACE 对齐）
install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/proto/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/HsBaSlicer/proto
    FILES_MATCHING PATTERN "*.pb.h"
)

# proto 生成的 C++ 源文件（源码级集成/重新编译用）
install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/proto/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/proto/cpp
    FILES_MATCHING PATTERN "*.pb.cc"
)

# proto 其它语言导出文件（仅 HSBA_PROTOBUF_OUT 开启时生成；
# cpp 目录与上面的原生生成代码同源，不再重复安装）
if(HSBA_PROTOBUF_OUT)
    if(HSBA_PROTO_OUT_CSHARP)
        install(DIRECTORY ${HSBA_PROTO_OUT_DIRECTORY}/cs/
            DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/proto/cs
        )
    endif()
    if(HSBA_PROTO_OUT_JAVA)
        install(DIRECTORY ${HSBA_PROTO_OUT_DIRECTORY}/java/
            DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/proto/java
        )
    endif()
    if(HSBA_PROTO_OUT_PYTHON)
        install(DIRECTORY ${HSBA_PROTO_OUT_DIRECTORY}/python/
            DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/proto/python
        )
    endif()
    if(HSBA_PROTO_OUT_PHP)
        install(DIRECTORY ${HSBA_PROTO_OUT_DIRECTORY}/php/
            DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/proto/php
        )
    endif()
endif()

# ---------------------------------------------------------------------------
# Lua 脚本开发支持：LuaLS 配置与类型注解库
# .luarc.json 的 workspace.library 以相对路径 "types" 引用注解目录，
# 两者必须同级安装；用户将 lua/ 目录内容复制到脚本工程根目录
# 即可获得 HsBa API 的 IDE 补全与全局变量白名单。
# ---------------------------------------------------------------------------
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/.luarc.json
    DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/lua
)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/types/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/HsBaSlicer/lua/types
    FILES_MATCHING PATTERN "*.d.lua"
)

# 导出 CMake Targets 文件
install(EXPORT HsBaSlicerTargets
    FILE HsBaSlicerTargets.cmake
    NAMESPACE HsBaSlicer::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/HsBaSlicer
)

# 生成并安装 Config / Version 文件
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/HsBaSlicerConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/HsBaSlicerConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/HsBaSlicer
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/HsBaSlicerConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/HsBaSlicerConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/HsBaSlicerConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/HsBaSlicer
)

#test (the HSBA_SLICER_USE_TESTS / HSBA_SLICER_RUN_TESTS_AFTER_BUILD options are
# declared above the subdirectory section, see the note there)
if(HSBA_SLICER_USE_TESTS)
	# enable_testing must be called at the top level, otherwise ctest run from the
	# root build directory cannot see the add_test entries of the tests subdirectory.
	enable_testing()
	add_subdirectory("tests")
endif()

#static_tests
option(HSBA_SLICER_USE_STATIC_TESTS "use static tests" ON)
if(HSBA_SLICER_USE_STATIC_TESTS)
    add_subdirectory("static_tests")
endif()

#docs
option(HSBA_SLICER_BUILD_DOCS "Build documentation" ON)

#if has not doxygen, disable docs
find_package(Doxygen)
if(NOT DOXYGEN_FOUND)
  set(HSBA_SLICER_BUILD_DOCS OFF CACHE BOOL "Doxygen not found, cannot build documentation" FORCE)
  message(STATUS "Doxygen not found: documentation will not be built.")
endif()

if(HSBA_SLICER_BUILD_DOCS)
  add_subdirectory("docs")
endif()

#dist：组装二进制分发包（与 docs 同为 opt-in 目标：cmake --build . --target dist，
#普通构建与 cmake --install 均不触发）。分发包 = install 产物 + 构建期 applocal
#部署在 bin/<Config> 的第三方运行时库；是否携带由三元组决定的 BUILD_SHARED_LIBS
#判定（静态三元组无第三方动态库），三元组/路径信息经参数传入脚本。
set(_hsba_dist_args
    -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/pack_binary_dist.ps1"
    -BuildDir "${CMAKE_CURRENT_BINARY_DIR}"
    -Config "$<CONFIG>")
if(VCPKG_TARGET_TRIPLET)
    list(APPEND _hsba_dist_args -Triplet "${VCPKG_TARGET_TRIPLET}")
endif()
add_custom_target(dist
    COMMAND ${POWERSHELL_EXECUTABLE} ${_hsba_dist_args}
    COMMENT "Packaging HsBaSlicer binary distribution (install tree + third-party runtime libs)"
    VERBATIM)
