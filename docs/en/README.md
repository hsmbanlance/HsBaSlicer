# HsBaSlicer Documentation

Welcome to the HsBaSlicer documentation. This repository contains documentation in multiple languages.

## Language Versions

- [English Documentation](./) - English version of the documentation
- [中文文档](../zh/) - Chinese version of the documentation

## About HsBaSlicer

HsBaSlicer is a high-performance C++ software framework for 3D printing slicing, providing modular and cross-platform slicing core capabilities.

## Module Overview

### Foundation Layer

- **Base** - Core types, fundamental components, and interface definitions (Singleton, Template Helper, Delegate, Coroutine, Object Pool, Thread Pool, Static Reflect, etc.)
- **Utils** - Extended utilities (App Config, Lua bindings, structured JSON/YAML/XML, etc.)
- **Logger** - Thread-safe singleton logging system

### File & Data

- **Cipher** - Encryption, hashing, and encoding tools (AES/3DES/RSA, MD5/SHA, Base64/Hex)
- **FileOperator** - File and property tree operations, including ZIP compression/decompression, SQLite database, Lua adapter, etc.
- **Proto** - Protobuf message definitions (mesh, slice config, paths, points, transforms, etc.)
- **Convert** - Type and Protobuf message conversion for the slicing pipeline

### Geometry Models

- **2D** - 2D polygon processing (integer/float polygons, convex hull, image-to-polygon, polygon fill)
- **MeshModel** - Mesh models with three backends (CGAL / IGL / OpenCascade)
- **CADModel** - CAD models with OpenCascade-based B-Rep modeling and boolean operations
- **Preprocess** - Model preprocessing and loading

### Slicing Core

- **Paths** - Output path management (layer paths, point paths, image paths, robot paths)
- **Support** - Support generation (FDM/SLA support, overhang detection, Lua custom support)
- **[LibHsBaSlicer](./LibHsBaSlicer/)** - Core C++ static library providing five major interfaces: Preprocess, Slice, Support, Fill, Path Generation
- **DllHsBaSlicer** - Upper-level C dynamic library providing coroutine-optimized full-pipeline interfaces (FDM / SLA / SLS / SLM / LOM / 3DP / WAAM / file transfer / custom Lua / two post-processing pipelines), a reflection-driven config JSON codec, and text CSG (OCCT DRAW) model building
- **ModuleHsBaSlicer** - C++20 module interface (`import hsba.slicer;`) wrapping the Lib free functions as classes, sharing the Lib pipeline orchestration kernel with the Dll layer
- **HsBaSlicer** - Final application entry point

### Other

- **Samples** - Usage examples (FDM process pipeline, text CSG via OCCT DRAW, etc.)
- **Tests / Static Tests** - Unit test and static test suites
- **Android** - Android platform project
- **Version** - Version information

## Detailed Module Documentation

### Foundation Layer

- [Base Module](./base/) - Singleton, Template Helper, Delegate, Coroutine, Tuple Each, Any Visit, Static Reflect, Any Object, Object Pool, Memory Pool, Thread Pool
- [Utils Module](./utils/) - AppConfig, Struct JSON, LuaNewObject, PCH Headers, LogCfg
- [Logger Module](./logger/) - LoggerSingletone, LogState

### File & Data

- [Cipher Module](./cipher/) - Encrypt, Hasher, Encoder
- [FileOperator Module](./fileoperator/) - Zipper, Unzipper, SQL Adapter

### Slicing Core

- [LibHsBaSlicer Module](./LibHsBaSlicer/) - Preprocess, Slice, Support, Fill, Path Generation
- [DllHsBaSlicer Module](./DllHsBaSlicer/) - C export layer, FDM/SLA/SLS/SLM/LOM/3DP/WAAM full pipelines plus the two post-processing pipelines (subtractive grinding / coating), config JSON codec, text CSG (OCCT DRAW) and triangle-mesh export, Qt/wxWidgets and Unity/UE cross-platform integration guides, GUI support API (structured progress / layer geometry / job cancellation)
- [REST API Module](./restapi/) - Optional `HsBaSlicerRestServer` executable exposing the C ABI over HTTP (JSON/XML), gated by `HSBA_BUILD_REST_API`

### Quick Start

- [C++ Usage Guide (CMake Integration)](./cpp_cmake_usage.md) - How to use LibHsBaSlicer / DllHsBaSlicer / HsBaSlicer in external C++ projects via CMake (module & non-module)
- [Pipeline Lua API Reference](./lua_pipeline_api.md) - The Lua operations, shared libraries, and stage-script conventions callable inside the slicing pipelines (custom pipeline & built-in stage hooks)
- [Wiki Maintenance Guide](./wiki_maintenance_guide.md) - Standards to keep the GitHub Wiki English/Chinese content parallel and maximize effective content, plus the regeneration workflow
- [File Path Encoding & Non-ASCII Support](./file_path_encoding.md) - How UTF-8 model/result file paths are handled across platforms, the `encoding_convert` helpers, and the Windows UTF-8 active-code-page manifest

# HsBaSlicer Documentation

Welcome to the HsBaSlicer documentation. This repository contains documentation in multiple languages.

## Language Versions

- [English Documentation](./) - English version of the documentation
- [中文文档](../zh/) - Chinese version of the documentation

## About HsBaSlicer

HsBaSlicer is a high-performance C++ software framework for 3D printing slicing, providing modular and cross-platform slicing core capabilities.

## Module Overview

### Foundation Layer

- **Base** - Core types, fundamental components, and interface definitions (Singleton, Template Helper, Delegate, Coroutine, Object Pool, Thread Pool, Static Reflect, etc.)
- **Utils** - Extended utilities (App Config, Lua bindings, structured JSON/YAML/XML, etc.)
- **Logger** - Thread-safe singleton logging system

### File & Data

- **Cipher** - Encryption, hashing, and encoding tools (AES/3DES/RSA, MD5/SHA, Base64/Hex)
- **FileOperator** - File and property tree operations, including ZIP compression/decompression, SQLite database, Lua adapter, etc.
- **Proto** - Protobuf message definitions (mesh, slice config, paths, points, transforms, etc.)
- **Convert** - Type and Protobuf message conversion for the slicing pipeline

### Geometry Models

- **2D** - 2D polygon processing (integer/float polygons, convex hull, image-to-polygon, polygon fill)
- **MeshModel** - Mesh models with three backends (CGAL / IGL / OpenCascade)
- **CADModel** - CAD models with OpenCascade-based B-Rep modeling and boolean operations
- **Preprocess** - Model preprocessing and loading

### Slicing Core

- **Paths** - Output path management (layer paths, point paths, image paths, robot paths)
- **Support** - Support generation (FDM/SLA support, overhang detection, Lua custom support)
- **LibHsBaSlicer** - Core C++ static library providing five major interfaces: Preprocess, Slice, Support, Fill, Path Generation
- **DllHsBaSlicer** - Upper-level C dynamic library providing coroutine-optimized full-pipeline interfaces (FDM / SLA / SLS / SLM / LOM / 3DP / WAAM / file transfer / custom Lua / two post-processing pipelines), a reflection-driven config JSON codec, and text CSG (OCCT DRAW) model building
- **ModuleHsBaSlicer** - C++20 module interface (`import hsba.slicer;`) wrapping the Lib free functions as classes, sharing the Lib pipeline orchestration kernel with the Dll layer
- **HsBaSlicer** - Final application entry point

### Other

- **Samples** - Usage examples (FDM process pipeline, text CSG via OCCT DRAW, etc.)
- **Tests / Static Tests** - Unit test and static test suites
- **Android** - Android platform project
- **Version** - Version information
# HsBaSlicer Documentation

Welcome to the HsBaSlicer documentation. This repository contains documentation in multiple languages.

## Language Versions

- [English Documentation](./) - English version of the documentation
- [中文文档](../zh/) - Chinese version of the documentation

## About HsBaSlicer

HsBaSlicer is a 3D slicer for additive manufacturing that provides various utilities and components for processing 3D models and generating slicing paths.

The project includes several utility modules:

## Base Module

- **Singleton** - Thread-safe singleton pattern implementation
- **Template Helper** - Various template-related utility functions
- **Delegate** - Type-safe delegate/event system
- **Coroutine** - Coroutine and asynchronous task support
- **Tuple Each** - Tuple element iteration and manipulation functions
- **Any Visit** - Type-safe access to std::any and boost::any
- **Static Reflect** - Compile-time type reflection functionality

## Utils Module

- **AppConfig** - Singleton pattern implementation for application configuration
- **Struct JSON** - Serialization and deserialization between C++ structures and JSON
- **LuaNewObject** - Utility functions for object creation and memory management between C++ and Lua
- **PCH Headers** - Precompiled header files containing common library headers
- **LogCfg** - INI format log system configuration file

## Cipher Module

- **Encrypt** - Provides multiple encryption algorithms (AES, 3DES, RSA, etc.)
- **Hasher** - Provides multiple hash algorithms (MD5, SHA1, SHA256, etc.)
- **Encoder** - Provides Base64 and Hex encoding/decoding functions

## FileOperator Module

- **Zipper** - ZIP compression functionality based on miniz
- **Unzipper** - ZIP decompression functionality based on miniz
- **Bit7zZipper / Bit7ZUnzipper** - 7-Zip based (bit7z) multi-format compression/decompression, with direct `.tar.gz` / `.tar.xz` support (requires `HSBA_USE_BIT7Z`)
- **SQL Adapter** - SQLite database operation functionality

## Logger Module

- **LoggerSingletone** - Thread-safe singleton logger
- **LogState** - Log state class providing custom literal operators