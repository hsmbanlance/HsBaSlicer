# define check for C/C++ features
include(CheckCSourceCompiles)
include(CheckCXXSourceCompiles)

# Helper: check C feature: C11/C23 _Generic
function(check_c_feature_GENERIC result)
	check_c_source_compiles(
"#include <stdio.h>
#define CHK(x) _Generic((x), int:1, default:0)
int main(void){ return CHK(1); }
" ${result})
endfunction()

# Force the language standard explicitly inside C++ feature probes.
# Cross-compilation toolchains (e.g. Android NDK r27d) re-inject an explicit
# -std= flag into CMAKE_CXX_FLAGS_INIT when their toolchain file is reloaded by
# the whole-project try_compile used by check_cxx_source_compiles. That silently
# downgrades the standard (to C++17 on NDK) regardless of CMAKE_CXX_STANDARD.
# Appending the flag via CMAKE_REQUIRED_FLAGS places it last on the compile
# command line, so it wins over the toolchain's -std= under last-flag-wins.
# std_arg selects the standard token (default 20; use 2b for C++23 probes).
function(hsba_check_cxx_std_compiles source result)
  set(_std "20")
  if(ARGC GREATER 2)
    set(_std "${ARGV2}")
  endif()
  set(_saved "${CMAKE_REQUIRED_FLAGS}")
  set(_flag "")
  if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    if(_std STREQUAL "2b")
      set(_flag "/std:c++latest")
    else()
      set(_flag "/std:c++${_std}")
    endif()
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU|AppleClang")
    set(_flag "-std=c++${_std}")
  endif()
  set(CMAKE_REQUIRED_FLAGS "${_saved} ${_flag}")
  check_cxx_source_compiles("${source}" ${result})
  set(CMAKE_REQUIRED_FLAGS "${_saved}")
endfunction()

# C++ feature checks
function(check_cxx_feature_concepts result)
  hsba_check_cxx_std_compiles(
"template<typename T> concept C = true;
int main() { return 0; }
" ${result})
endfunction()

function(check_cxx_feature_ranges result)
  hsba_check_cxx_std_compiles(
"#include <ranges>
#include <vector>
static_assert(std::ranges::range<std::vector<int>>);
int main() { return 0; }
" ${result})
endfunction()

function(check_cxx_feature_source_location result)
  hsba_check_cxx_std_compiles(
"#include <source_location>
int main(){ auto loc = std::source_location::current(); (void)loc; }
" ${result})
endfunction()

# Non-type template parameter: class-type
function(check_cxx_feature_nttp_class result)
  hsba_check_cxx_std_compiles(
"struct S { int v; };
constexpr S s{1};
template <S> struct X {};
X<s> x;
int main(){ return 0; }
" ${result})
endfunction()

# Non-type template parameter: floating point
function(check_cxx_feature_nttp_fp result)
  hsba_check_cxx_std_compiles(
"constexpr double d = 3.1415;
template<double> struct Y {};
Y<d> y;
int main(){ return 0; }
" ${result})
endfunction()

# Template-template parameter matching (P0522R0 style)
function(check_cxx_feature_template_template_matching result)
  hsba_check_cxx_std_compiles(
"template<template<typename, int = 0> class TT> struct S {};
template<typename T, int N = 0> struct A {};
S<A> s;
int main(){ return 0; }
" ${result})
endfunction()

# Optional: C++ coroutines
function(check_cxx_feature_coroutines result)
  hsba_check_cxx_std_compiles(
"#include <coroutine>
struct A {
	struct promise_type {
		A get_return_object() { return {}; }
		std::suspend_never initial_suspend() { return {}; }
		std::suspend_never final_suspend() noexcept { return {}; }
		void return_void() {}
		void unhandled_exception() {}
	};
};
A f(){ co_return; }
int main(){ return 0; }
" ${result})
endfunction()

# Optional: explicit object parameter (explicit this)
function(check_cxx_feature_explicit_this result)
  hsba_check_cxx_std_compiles(
"struct S { void foo(this S& self, int) {} };
int main(){ S s; s.foo(1); return 0; }
" ${result} "2b")
endfunction()

# C++20 modules support check
function(check_cxx_modules_support result)
  # CMake 3.28+ with a module-aware compiler (MSVC 19.34+, GCC 14+, Clang 16+)
  if(CMAKE_VERSION VERSION_LESS 3.28)
    set(${result} FALSE PARENT_SCOPE)
    return()
  endif()
  if(MSVC AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 19.34)
    set(${result} TRUE PARENT_SCOPE)
  elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 14)
    set(${result} TRUE PARENT_SCOPE)
  elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16)
    # NOTE: AppleClang excluded (STREQUAL, not MATCHES) - it lacks CMake module
    # import-graph discovery support (cmake-cxxmodules(7)).
    set(${result} TRUE PARENT_SCOPE)
  else()
    set(${result} FALSE PARENT_SCOPE)
  endif()
endfunction()

# Optional: C23 constexpr-like support check (try compile with C2x-style constexpr usage)
function(check_c_feature_c23_constexpr result)
	check_c_source_compiles(
"
constexpr int a = 42;
int main(void){ (void)a; return 1; }
" ${result})
endfunction()

# Module interface units must not expose TU-local (internal-linkage) entities,
# but a global module fragment always carries some: Eigen declares
# `const int Dynamic = -1;` and libstdc++ keeps internal constants, both
# reachable through any interface mentioning Eigen/std containers.
# GCC 16 turned the diagnostic into -Wexpose-global-module-tu-local, while older
# GCC treats it as a hard error with no way to silence it. MSVC and Clang do not
# implement the check, so they are accepted without probing.
# Sets ${result} to TRUE when the wrapper can be built and ${flag_var} to the
# compile options required to keep it alive (empty when none are needed).
function(check_cxx_modules_tu_local_exposure result flag_var)
  if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(${result} TRUE PARENT_SCOPE)
    set(${flag_var} "" PARENT_SCOPE)
    return()
  endif()
  include(CheckCXXSourceCompiles)
  include(CheckCXXCompilerFlag)
  set(_src [[
module;
namespace probe {
const int InternalDim = -1;
struct S { int get(int v = InternalDim) const { return v; } };
}
export module hsba_tu_local_probe;
export namespace hsba_probe { inline int use(const probe::S& s) { return s.get(); } }
]])
  # Unknown -W... options are a driver error for GCC, so this reports the real
  # availability; -Wno- forms would be silently accepted even when unknown.
  check_cxx_compiler_flag("-Wexpose-global-module-tu-local" HSBA_HAS_TU_LOCAL_WARN)
  if(HSBA_HAS_TU_LOCAL_WARN)
    set(_flags "-Wno-expose-global-module-tu-local")
  else()
    set(_flags "")
  endif()
  set(_saved_flags "${CMAKE_REQUIRED_FLAGS}")
  set(_saved_type "${CMAKE_TRY_COMPILE_TARGET_TYPE}")
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  # Compile only: a module interface unit has nothing to link.
  set(CMAKE_REQUIRED_FLAGS "-fmodules-ts")
  check_cxx_source_compiles("${_src}" HSBA_TU_LOCAL_PLAIN_OK)
  set(_ok "${HSBA_TU_LOCAL_PLAIN_OK}")
  if(NOT HSBA_TU_LOCAL_PLAIN_OK AND _flags)
    set(CMAKE_REQUIRED_FLAGS "-fmodules-ts ${_flags}")
    check_cxx_source_compiles("${_src}" HSBA_TU_LOCAL_SUPPRESSED_OK)
    set(_ok "${HSBA_TU_LOCAL_SUPPRESSED_OK}")
  endif()
  set(CMAKE_REQUIRED_FLAGS "${_saved_flags}")
  set(CMAKE_TRY_COMPILE_TARGET_TYPE "${_saved_type}")
  if(NOT _ok)
    set(_flags "")
  endif()
  set(${result} ${_ok} PARENT_SCOPE)
  set(${flag_var} "${_flags}" PARENT_SCOPE)
endfunction()
