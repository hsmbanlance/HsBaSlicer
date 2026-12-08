---
kind: build_system
name: CMake + vcpkg Build System with Multi-Platform CI, Coverage Gates and Binary Distribution
category: build_system
scope:
    - '**'
source_files:
    - CMakeLists.txt
    - CMakePresets.json
    - vcpkg.json
    - vcpkg-configuration.json
    - cmake/coverage.cmake
    - docker/Dockerfile
    - .github/workflows/build-linux.yml
    - .github/workflows/test-coverage.yml
    - .github/workflows/release-binaries.yml
    - scripts/pack_binary_dist.ps1
---

## Overview

HsBaSlicer is a C++20 slicing framework built entirely with **CMake (≥3.28)** plus **vcpkg** for dependency management. The root `CMakeLists.txt` configures the project, runs feature probes, resolves optional features (`copyleft`, `text-csg`, `rest-api`), includes every subdirectory, and installs targets/headers/config files. Platform-specific presets live in `CMakePresets.json`; CI lives under `.github/workflows/`; container builds use `docker/Dockerfile`; packaging uses `scripts/pack_binary_dist.ps1`.

## Toolchain and Dependency Management

- **CMake**: minimum 3.28; C++ standard forced to 20; C standard set to 23 when the compiler supports it (GCC ≥13 / Clang ≥16 / MSVC ≥19.36), otherwise 11. `CMAKE_POSITION_INDEPENDENT_CODE` is ON globally because static libraries are linked into shared ones.
- **vcpkg**: declared via `vcpkg.json` (dependencies, `default-features: [copyleft, text-csg]`) and pinned by `vcpkg-configuration.json` (git baseline `93ad765c...`, registries `microsoft` artifact catalog, `overlay-ports` and `overlay-triplets`).
- `CMAKE_FIND_USE_PACKAGE_REGISTRY` and `CMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY` are both OFF so only vcpkg-provided packages are found.
- Static vs shared linking is driven by `VCPKG_TARGET_TRIPLET`: triplets matching `windows|xbox|dynamic` → `BUILD_SHARED_LIBS=ON`; `linux|android|static` or anything else → `OFF`. This is overridden per-target by each platform's preset.
- Optional features:
  - `HSBA_COPL` (AUTO/ON/OFF) — enables CGAL + OpenCASCADE and switches the project license to GPL-3.0-or-later.
  - `HSBA_ENABLE_TEXT_CSG` (AUTO/ON/OFF) — AUTO disables it when `HSBA_BUILD_REST_API=ON` (no untrusted Tcl interpreter in a server).
  - `HSBA_BUILD_REST_API` — desktop-only; requires the `rest-api` vcpkg manifest feature (`cpp-httplib[openssl]`).
  - `HSBA_SLICER_MODULE` — C++20 module wrapper, gated on `HAS_CXX_MODULES` and TU-local exposure support.
  - `HSBA_USE_DLL_LOADER`, `HSBA_HSBA_USE_BIT7Z`, `HSBA_ENABLE_THREAD_POOL_COROUTINE`, `HSBA_PROTOBUF_OUT`, `HSBA_POLYGON_DUMP`, `HSBA_COVERAGE`, `HSBA_SLICER_USE_TESTS`, `HSBA_SLICER_USE_STATIC_TESTS`, `HSBA_SLICER_BUILD_SAMPLES`, `HSBA_SLICER_BUILD_DOCS`.

## Project Layout and Targets

The top-level `add_subdirectory()` order defines the build graph:

```
proto → base → cipher → utils → logger → 2D → paths → fileoperator
→ meshmodel → cadmodel (optional) → pointcloud (optional)
→ preprocess → support → pipelinetypes → convert → LibHsBaSlicer
→ ModuleHsBaSlicer (optional) → DllHsBaSlicer → HsBaSlicer
→ version → restapi (optional) → samples/*
→ tests → static_tests → docs
```

Key outputs:
- `LibHsBaSlicer` — core library (public header API).
- `DllHsBaSlicer` — C ABI layer.
- `ModuleHsBaSlicer` — C++20 module wrapper.
- `HsBaSlicer` — sample executable.
- `HsBaSlicerRestServer` — optional REST server (desktop only).
- Per-slice executables under `samples/*`.
- All binaries land in `${CMAKE_BINARY_DIR}/bin/$<CONFIG>`; `CMAKE_DEBUG_POSTFIX = "d"`.

## Installation and Packaging

- `install(TARGETS ...)` exports all internal static libs into `HsBaSlicerTargets.cmake` under `lib/cmake/HsBaSlicer` with namespace `HsBaSlicer::`.
- `configure_package_config_file` + `write_basic_package_version_file` produce `HsBaSlicerConfig.cmake` / `HsBaSlicerConfigVersion.cmake` (`SameMajorVersion` compatibility).
- Public headers are installed under `include/HsBaSlicer/<subdir>` (explicitly enumerated per component).
- License compliance: `LICENSE.txt` and generated `THIRD-PARTY-NOTICES.txt` ship under `share/HsBaSlicer/licenses`; vcpkg port `copyright` files are copied into `licenses/thirdparty/<port>` (boost ports merged into one directory).
- `.luarc.json` + `types/*.d.lua` are installed under `share/HsBaSlicer/lua` for LuaLS IDE support.
- `cmake --build . --target dist` invokes `scripts/pack_binary_dist.ps1` to assemble an install tree plus third-party runtime DLLs (Windows). Linux deb and Arch pkg.tar.zst are produced by `release-binaries.yml` using `dpkg-deb` and `pkg.tar.zst` respectively.

## Presets and Cross-Compilation

`CMakePresets.json` defines:
- `windows-base` (Ninja, `out/build/${presetName}`, `out/install/${presetName}`, toolchain from `$env{VCPKG_ROOT}`) → `x64-debug`, `x64-release`, `x64-debug-restapi`, `x64-release-restapi`.
- `linux-*` variants including `linux-coverage` (gcov instrumentation, thresholds 45%/25%, samples/docs/static-tests disabled).
- `macos-*` variants.
- `android-release` (arm64-android, NDK chainload, android-28).
- `ios-release` (Xcode generator, arm64, sysroot iphoneos, deployment target 26.5).
- Matching `buildPresets` and a `testPresets.linux-coverage` that runs ctest after the coverage build.

Cross-compilation is driven through `-DVCPKG_TARGET_TRIPLET=<triplet>` plus `VCPKG_CHAINLOAD_TOOLCHAIN_FILE` (Android/iOS). On Android/iOS/game consoles, tests, dynamic loader, bit7z, OpenCV, CAD kernel, point cloud, SQL backends, and logger are disabled.

## CI Pipelines

- `.github/workflows/build-linux.yml` — checkout, apt deps, bootstrap vcpkg, configure with retry loop (up to 5 attempts, deleting `build/` between failures), build, run `ctest`.
- `.github/workflows/test-coverage.yml` — uses preset `linux-coverage`, runs gcov-instrumented tests, then `cmake --build --preset linux-coverage-report` which executes the `coverage` target enforcing core ≥45% and other ≥25% line coverage; results written to job summary and uploaded as artifacts.
- `.github/workflows/release-binaries.yml` — matrix over `windows-latest | ubuntu-latest | macos-latest`, builds Release, packs via `pack_binary_dist.ps1`, produces deb + Arch package on Linux, uploads artifacts, and on `push: tags: v*` publishes a GitHub Release via `softprops/action-gh-release@v2`. Separate jobs `dist-android` (NDK r27d, arm64-v8a, example APK) and `dist-ios` (verify `libHsBaSlicer.a`, `libLibHsBaSlicer.a`, `libDllHsBaSlicer.a` symbols via `nm`).
- `.github/workflows/docker-rest-api.yml` — builds the Docker image defined in `docker/Dockerfile`.
- Other workflows: `build-windows.yml`, `build-macos.yml`, `build-ios.yml`, `cmake-multi-platform.yml`, `publish-wiki.yml`, `rest-webui.yml`.

## Container Build

`docker/Dockerfile` is a two-stage build:
- Stage 1 (`builder`): Ubuntu + system deps aligned with `build-linux.yml`, PowerShell, vcpkg (baseline from `vcpkg-configuration.json`), pre-warms cmake/ninja from `vcpkg-tool-metadata.txt`, configures with `--preset linux-release` + `-DCMAKE_INSTALL_PREFIX=/opt/hsba-install` + `-DHSBA_BUILD_REST_API=ON` + `-DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON`, builds `HsBaSlicerRestServer`, then `cmake --install`.
- Stage 2 (`runtime`): minimal Ubuntu with only runtime libs (`libssl3t64`, zlib, libpng, libfontconfig, libfreetype, libmysqlclient24, libpq5, sqlite3), copies `/usr/local/`, copies `restapi.ini` (host rewritten to `0.0.0.0`) and `logcfg.ini`, exposes 8080, HEALTHCHECK against `/api/health`, ENTRYPOINT execs `HsBaSlicerRestServer --config ./restapi.ini --host $HSBA_REST_HOST --port $HSBA_REST_PORT`.

Configure retries mirror the CI pattern (5 attempts, 30s sleep, binary dir wiped between attempts) because vcpkg treats connection failures as non-transient.

## Coverage Instrumentation

`cmake/coverage.cmake` (included when `HSBA_COVERAGE=ON`):
- Adds `--coverage` compile/link options to all subsequent targets.
- Defines `HSBA_COVERAGE_THRESHOLD_CORE` (default 45) and `HSBA_COVERAGE_THRESHOLD_OTHER` (default 25).
- Core filters: `base`, `2D`, `utils`, `cipher`, `meshmodel`, `paths`, `preprocess`, `support`, `LibHsBaSlicer`.
- Excludes: `tests`, `samples`, `static_tests`, `static_check`, `third_parts_without_vcpkg`, `docs`, `out`, `build`.
- Produces JSON tracefile once, then two gate passes producing `core_summary.txt`/`other_summary.txt`, XML and HTML reports under `CMAKE_BINARY_DIR/coverage/`.
- `coverage` custom target fails if any threshold is not met.

## Versioning and Generated Files

- `version/Generator_Version.ps1` + `version/version.cpp.in` generate `version/version.hpp` at configure time (PowerShell required on Linux too).
- `proto/*.proto` are compiled to `*.pb.h`/`*.pb.cc` and installed alongside source definitions under `share/HsBaSlicer/proto`.
- `scripts/repowiki_to_github_wiki.py` regenerates the GitHub wiki from `docs/`.

## Conventions Observed

- Every subdirectory has its own `CMakeLists.txt`; the root is the single configuration entry point.
- Feature detection is centralized in `static_check/feature_check.cmake` and invoked early in the root CMakeLists.
- Platform gating uses `HSBA_DESKTOP` / `HSBA_MOBILE` / `HSBA_GAME_CONSOLE` cache variables derived from `CMAKE_SYSTEM_NAME` and `VCPKG_TARGET_TRIPLET`.
- Optional components are enabled via `option(...)` and guarded by `if(...)` blocks around `add_subdirectory`.
- Install layout follows GNUInstallDirs with a consistent `include/HsBaSlicer/<component>` structure.
- CI configure steps wrap `cmake` in a 5-attempt retry loop that deletes the build directory between attempts.
- Coverage gates are enforced via the `coverage` target and the `linux-coverage-report` preset.