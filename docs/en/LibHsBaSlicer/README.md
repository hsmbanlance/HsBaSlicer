# LibHsBaSlicer Module

LibHsBaSlicer is the core C++ library of HsBaSlicer, providing the full slicing pipeline: Preprocess, Slice, Support, Fill, Path Generation, SLA Floor/Render/Package, SLS Export, File Transfer, and Lua Extensions.

## Submodule List

- [Preprocess (Model Preprocessing)](./model_preprocess.md) - Model loading, transformation, information queries, boolean operations, shelling, text CSG (OCCT DRAW) and triangle-mesh export
- [Slice (Mesh Slicing)](./mesh_slice.md) - Z-axis plane slicing for generating layer contours
- [Support (Support Generation)](./fdm_support.md) - FDM/SLA/Lua support cross-section generation
- [Fill (Polygon Fill)](./polygon_fill.md) - Polygon infill with various patterns
- [Path (Path Generation)](./path_generator.md) - G-code path generation from layer data, with pre-output region path optimization
- **Floor (SLA Floor/Render/Package)** - SLA raft generation, layer image rendering and zip packaging
- **Path/SLS Export** - SLS Lua-script-driven export (no standard format)
- **Transfer (File Transfer)** - Remote executor file transfer (pooled TCP connections)
- **ParamStore (Process Parameter Store)** - Persist/reuse per-pipeline process-parameter structs by writing/reading a database, plus reflection-driven PipelineConfig ↔ JSON codec (`config_json_ops.hpp`)
- **Pipeline (Orchestration Kernel)** - The shared stage-logic kernel that both `DllHsBaSlicer` (C ABI) and `ModuleHsBaSlicer` (C++20 module) call, so the two surfaces behave identically
- **Extends (Extension Registration)** - External Lua function pools, event callbacks and C++ event sources, plus the authoritative Lua-policy store behind the [confined environment](#the-lua-policy)

## Architecture

```
LibHsBaSlicer
├── Preprocess/    Model loading, transformation, boolean operations, shelling, text CSG (OCCT DRAW) and triangle export
├── Slice/         Mesh slicing at specified heights
├── Support/       FDM/SLA/Lua support generation
├── Fill/          Polygon infill patterns
├── Path/          G-code path generation + region path optimization + SLS Lua export
├── Floor/         SLA floor/raft generation, layer rendering, zip packaging
├── Transfer/      Remote file transfer (pooled connections)
├── Pipeline/      Per-process orchestration kernel shared by Dll (C ABI) and Module (C++20 module)
├── ParamStore/    Process-parameter write/read + PipelineConfig ↔ JSON reflection codec (wraps fileoperator ParamStore)
└── Extends/       External Lua function registration + C++ event sources (Zipper/DB) + the custom-pipeline environment and Lua policy bridges
```

## Usage

To use LibHsBaSlicer, include the corresponding header files:

```cpp
#include "LibHsBaSlicer/Preprocess/model_preprocess.hpp"
#include "LibHsBaSlicer/Slice/mesh_slice.hpp"
#include "LibHsBaSlicer/Support/fdm_support.hpp"
#include "LibHsBaSlicer/Fill/polygon_fill.hpp"
#include "LibHsBaSlicer/Path/path_generator.hpp"
#include "LibHsBaSlicer/Path/path_optimizer.hpp"        // Pre-output path optimization
#include "LibHsBaSlicer/Path/sls_export.hpp"            // SLS Lua export
#include "LibHsBaSlicer/Path/machine_export.hpp"        // Subtractive tool-path (G-code/NC) writer
#include "LibHsBaSlicer/Path/coating_export.hpp"        // Coating robot program + per-level mask writer
#include "LibHsBaSlicer/Floor/sla_floor.hpp"            // SLA floor/render/package
#include "LibHsBaSlicer/Transfer/file_transfer.hpp"     // File transfer
#include "LibHsBaSlicer/ParamStore/param_store_ops.hpp"  // Process parameter store
#include "LibHsBaSlicer/ParamStore/config_json_ops.hpp"  // PipelineConfig <-> JSON reflection codec
#include "LibHsBaSlicer/Pipeline/kernel_types.hpp"       // Kernel::Hooks / Kernel::GeometryCapture
#include "LibHsBaSlicer/Pipeline/fdm_pipeline.hpp"       // Kernel::RunFdm
#include "LibHsBaSlicer/Pipeline/sla_pipeline.hpp"       // Kernel::RunSla
#include "LibHsBaSlicer/Pipeline/sls_pipeline.hpp"       // Kernel::RunSls
#include "LibHsBaSlicer/Pipeline/slm_pipeline.hpp"       // Kernel::RunSlm
#include "LibHsBaSlicer/Pipeline/lom_pipeline.hpp"       // Kernel::RunLom
#include "LibHsBaSlicer/Pipeline/tdp_pipeline.hpp"       // Kernel::RunTdp
#include "LibHsBaSlicer/Pipeline/waam_pipeline.hpp"      // Kernel::RunWaam
#include "LibHsBaSlicer/Pipeline/custom_pipeline.hpp"    // Kernel::RunCustom
#include "LibHsBaSlicer/Pipeline/machine_pipeline.hpp"   // Kernel::RunMachine
#include "LibHsBaSlicer/Pipeline/coating_pipeline.hpp"   // Kernel::RunCoating
#include "LibHsBaSlicer/Extends/LuaAddFunction.hpp"     // Lua extension registration
#include "LibHsBaSlicer/Extends/EventSourceFunction.hpp" // C++ event sources
#include "LibHsBaSlicer/version_info.hpp"               // Version info
```

Link against `LibHsBaSlicer` and its dependencies.

For detailed CMake integration steps, see the [C++ Usage Guide (CMake Integration)](../cpp_cmake_usage.md).

## Lua Extension Function Registration

Use `Extends/LuaAddFunction.hpp` to register external Lua functions that are automatically injected when pipeline stages create their Lua environments:

```cpp
#include "LibHsBaSlicer/Extends/LuaAddFunction.hpp"
using namespace HsBa::Slicer;

// Register custom 2D functions (available in Support, Fill, SLA Output stages)
Add2DFunctions([](lua_State* L) {
    lua_register(L, "my_2d_func", my_2d_func_impl);
});

// Register custom 3D functions (available in Slice, Support stages)
Add3DFunctions([](lua_State* L) {
    lua_register(L, "my_3d_func", my_3d_func_impl);
});

// Register custom File functions (available in SLS Output, SLA Output stages)
AddFileFunctions([](lua_State* L) {
    lua_register(L, "my_file_func", my_file_func_impl);
});

// Register event callbacks (e.g. Zipper events)
AddEventCallback("zipper.on_add", [](lua_State* L) {
    lua_register(L, "on_zip_add", on_zip_add_impl);
});
```

### Function Types Available Per Stage

| Pipeline Stage | Available Function Types |
| --- | --- |
| Slice | 3D |
| Support | 2D + 3D |
| Fill | 2D |
| SLS Output | File |
| SLA Output | 2D + File |

## The Lua Policy

The policy lives in `utils/LuaSandbox.hpp` (header-only, target `HsBaSlicerUtils`). It sits at the same layer as `LuaNewObject.hpp`, so `2D/`, `paths/`, `support/`, `meshmodel/` and this module all depend on it downwards and no reverse edge appears. Three levels decide what a script gets:

- **Process policy** (`int flags` bitmap): `open` (0 by default) / `standard` (STD|FS|PACK) / `strict` (plus DB|DLL), settable only by the host
- **Script origin** (`LuaTrust`): `Trusted` / `Untrusted`, classified at the place that **creates the `lua_State`**
- **Effective policy** = process policy ∧ origin: `Trusted` is always exactly `luaL_openlibs`; only an untrusted script inside a restricted process is tightened

| API | Purpose |
| --- | --- |
| `SetLuaPolicy(flags, preset_dirs)` | Set the bitmap; the `std::string_view` overload takes a `;` separated list and **replaces** the current one |
| `AddLuaPresetDir(dir)` / `AddLuaDeniedDir(dir)` | Append one preset root / mark a directory as never trusted |
| `GetLuaPolicyFlags()` / `GetLuaPresetDirs()` / `LuaPolicyName(flags)` | Read the state back, for capability bits and startup logs |
| `ParseLuaPolicyName(name)` | `open`/`none`/`off`/`standard`/`strict`/decimal → bitmap, `-1` when unrecognised |
| `IsLuaPresetScript(path)` | Whether the resolved path lies inside a preset root (`..` escapes, relative paths, `/` vs `\`, Windows drive case and symlinks all handled) |
| `ClassifyLuaTrust(script_path, inline_text)` | The weaker source decides: non-empty inline text ⇒ `Untrusted`; a path-only run inside a preset root ⇒ `Trusted` |
| `LuaPresetScope` | Thread-local RAII that vouches for Lua text an outer frame just read out of a preset file |
| `EffectiveLuaFlags(trust)` / `LuaPolicyBlocked(bit, trust)` | What a registration site consults to skip a library |
| `OpenStdLibs(L, trust)` | The `luaL_openlibs` replacement; also stamps trust/flags into the registry |
| `GetLuaStateFlags(L)` / `GetLuaStateTrust(L)` | The policy a given state actually runs under |
| `AddLuaFsScope(L, dir)` | Register one writable/readable directory for this run (repeatable) |
| `IsLuaPathAllowed(L, path, for_write)` | The `FS`/`PACK` domain check, reads and writes share one boundary |

### Wiring per layer

`OpenStdLibs(L, ClassifyLuaTrust(<the script path the site already holds>, <inline text or empty>))` replaced 27 `luaL_openlibs` calls across 13 files: `meshmodel/FullTopoModel.cpp` (4), `paths/imagespath.cpp` (4), `paths/layerspath.cpp` (4), `2D/ImageToPolygons.cpp` (2), `2D/PolygonFill.cpp` (2), `paths/pointspath.cpp` (2), `paths/robotpath.cpp` (2), `LibHsBaSlicer/Floor/sla_floor.cpp` (2), plus one each in `LibHsBaSlicer/Extends/lua_pipeline.cpp`, `LibHsBaSlicer/Path/path_optimizer.cpp`, `paths/gcodepath.cpp`, `paths/weldrobotpath.cpp` and `support/LuaSupport.cpp`. Host code under `tests/` and `samples/` builds its own states and keeps `luaL_openlibs`.

`SetupLuaPipelineEnvironment` in this module's `Extends/lua_pipeline.cpp` carries two more things: with the `DB` bit the SQLite/MySQL/PostgreSQL adapters and `ParamStore` are not registered, with the `DLL` bit the `DllLoader` is not registered (complementing the compile-time `HSBA_NO_DLL_LOADER`); `RunLuaPipeline` registers the parent directories of `output_path` and `model_path` as the file domain after creating the state. `readFile`/`writeFile` consult `IsLuaPathAllowed` on entry and raise a catchable Lua error naming `blocked by the Lua policy` instead of returning nil silently. The `AddFile`/`Save` of `Zipper`/`Bit7zZipper` are confined to the same domain in `fileoperator/LuaAdapter.cpp`.
The packaging sites themselves — the `Save` overloads of `paths/imagespath.cpp` and `paths/layerspath.cpp` that take an inline script — register the directory of the archive they were asked to produce right after opening the libraries, otherwise a confined run could not write the very file it exists to write.

### Where the state lives: the exported bridges

`LuaSandbox.hpp` is header-only, so the static store inside its `inline` functions exists **once per binary image**, not once per process. With the default `BUILD_SHARED_LIBS=ON`, `utils` is statically linked into `LibHsBaSlicer.dll`, `DllHsBaSlicer.dll` and `HsBaSlicerRestApi.exe`, while every `lua_State` is created inside `LibHsBaSlicer.dll` — that image's store is therefore authoritative and the other copies are inert. This module accordingly exports a set of bridges (`Extends/lua_pipeline.hpp`, `HSBA_SLICER_LIB_API`):

```cpp
namespace HsBa::Slicer {
HSBA_SLICER_LIB_API int SetLuaPipelinePolicy(const char* policy, const char* preset_dirs);
HSBA_SLICER_LIB_API int GetLuaPipelinePolicyFlags();
HSBA_SLICER_LIB_API const char* GetLuaPipelinePolicyName();
HSBA_SLICER_LIB_API int GetLuaPipelinePresetDirCount();
HSBA_SLICER_LIB_API void AddLuaPipelinePresetDir(const char* dir);
HSBA_SLICER_LIB_API void AddLuaPipelineDeniedDir(const char* dir);
}
```

The `DllHsBaSlicer` C ABI (`HsBaSetLuaPolicy()` and friends, see the [DllHsBaSlicer module](../DllHsBaSlicer/README.md#lua-policy-with-preset-script-exemption)) forwards here instead of writing into its own copy; with `BUILD_SHARED_LIBS=OFF` the bridges collapse into direct same-image calls and the semantics are unchanged. Per-state trust/flags/scope live in the Lua registry (`LUA_REG_TRUST`/`LUA_REG_FLAGS`/`LUA_REG_SCOPE`), which travels with the state and is safe across images. `tests/GuiApi/lua_policy_cabi_test.cpp` proves the constraint end to end: a `HsBaSetLuaPolicy("strict", …)` call in this process must be visible to a job run through `HsBaRunCustomPipeline()`.

> The policy removes privilege, not availability: there is no resource quota (Lua cannot be interrupted safely) and this is not a sandbox. See [Lua policy in restapi/README.md](../restapi/README.md#lua-policy) for the full boundary.

## C++ Event Source Registration

Use `Extends/EventSourceFunction.hpp` to register native C++ event callbacks (non-Lua) for Zipper progress and database event notifications:

```cpp
#include "LibHsBaSlicer/Extends/EventSourceFunction.hpp"
using namespace HsBa::Slicer;

// Register Zipper event callback (progress percentage + stage description)
AddZipperEventCallback([](double percent, std::string_view stage) {
    // handle compression progress
});

// Register database event callback (key + value)
AddDBEventCallback([](std::string_view key, std::string_view value) {
    // handle database events
});
```

## File Transfer

Use `Transfer/file_transfer.hpp` for remote file transfer with pooled TCP connections:

```cpp
#include "LibHsBaSlicer/Transfer/file_transfer.hpp"
using namespace HsBa::Slicer;

FileTransferConfig config;
config.host = "192.168.1.100";
config.port = "9000";
config.pool_size = 4;
config.files = {"part_a.stl", "part_b.stl"};

FileTransferResult result = TransferFiles(config, [](int percent, std::string_view stage) {
    // progress callback
});

if (result.success) {
    // result.files_transferred == result.total_files
}
```

## Process Parameter Store

Use `ParamStore/param_store_ops.hpp` to write/read each pipeline's process parameters (`HsBa*PipelineConfig_t` structs) to/from a database for reuse. The Dll layer's `param_store_pipeline.h` wraps these very functions; the Lib layer returns a `ParamStoreOutcome` with `std::string`/enum values and does not expose the C ABI ownership details.

```cpp
#include "LibHsBaSlicer/ParamStore/param_store_ops.hpp"
using namespace HsBa::Slicer;

ParamStoreConn conn;
conn.backend    = ParamBackend::Sqlite;
conn.sqlitePath = "params.db";
// conn.cryptoKey = "secret";  // optional: when non-empty the whole config is encrypted into the param_blob column

HsBaFdmPipelineConfig_t cfg = HsBaFdmConfigDefault();
cfg.model_name   = "tough_template";
cfg.layer_height = 0.2f;

// Save (upsert by key); empty table uses the type-derived default name
ParamStoreOutcome saved = SavePipelineParams(conn, ParamPipelineKind::Fdm, "", "tough_template", &cfg);
if (saved.success) { /* saved.paramId */ }

// Load (read back into a caller-supplied struct)
HsBaFdmPipelineConfig_t out = HsBaFdmConfigDefault();
ParamStoreOutcome loaded = LoadPipelineParams(conn, ParamPipelineKind::Fdm, "", "tough_template", &out);
if (loaded.success) {
    // use out.model_name (heap-allocated by the library)...
    FreeLoadedConfigStrings(ParamPipelineKind::Fdm, &out);  // release the loaded heap strings
}
```

- `SavePipelineParams` / `LoadPipelineParams` build a SQLite/MySQL/PostgreSQL adapter from `conn.backend`, then `EnsureTable` -> `Save`/`Load`; exceptions are collapsed into `ParamStoreOutcome::error` (`success=false`) and never propagate outward.
- The MySQL/PostgreSQL branches are gated by the `HSBA_USE_MYSQL` / `HSBA_USE_PGSQL` compile macros; when disabled they return `success=false` instead of crashing (mobile builds: SQLite only).
- The `const char*` fields filled during a load are owned by `std::malloc` and must be released with `FreeLoadedConfigStrings`.
- The underlying storage/reflection/CRUD capabilities (`List`/`Update`/`Delete`/Lua) live in fileoperator's `ParamStore`; this layer only exposes write/read against the C config structs.
- Optional encryption at rest: when `conn.cryptoKey` is non-empty the config is serialized and encrypted with AES-256-CBC (key derived by `HsBaCipher`) into the `param_blob` column; leaving it empty keeps the original plaintext behaviour. Loading an encrypted row without the correct key yields `success=false`. See [fileoperator/param_store.md](../fileoperator/param_store.md).

## Pipeline Configuration JSON Codec

`ParamStore/config_json_ops.hpp` is the reflection-driven `PipelineConfig` ↔ JSON codec used by
the REST server (`restapi/config_bridge`). It is exposed in the shared core so a directly linked
GUI host or the Dll C ABI (`config_json_pipeline.h`) can build config editors without an HTTP
round-trip. The codec walks the same `TypeInfo::fields` table as `param_reflect` and converges
each field through `param_convert` (`FieldToAny` / `AnyToField`); only the three reflected kinds
(`const char*`, double/float, int/int64_t/enum) appear in JSON, anything else is silently
skipped so the struct's existing value stays intact.

```cpp
#include "LibHsBaSlicer/ParamStore/config_json_ops.hpp"
using namespace HsBa::Slicer;

// (1) Default-config JSON, mirrors a freshly initialized HsBa*ConfigDefault() struct
std::string defaults = DefaultConfigJson(ParamPipelineKind::Fdm);

// (2) Serialize any caller-owned config struct to pretty JSON
HsBaFdmPipelineConfig_t cfg = HsBaFdmConfigDefault();
cfg.layer_height = 0.2f;
std::string json = ConfigToJson(ParamPipelineKind::Fdm, &cfg);

// (3) Decode into an existing struct; pre-initialize so every const char* field starts NULL
HsBaFdmPipelineConfig_t out = HsBaFdmConfigDefault();
if (ConfigFromJson(ParamPipelineKind::Fdm, json, &out)) {
    // out.model_name etc. were malloc'd by the codec when present in the JSON
    FreeLoadedConfigStrings(ParamPipelineKind::Fdm, &out);
}
```

The Dll layer wraps the same three functions as `HsBaGetDefaultConfigJson` / `HsBaConfigToJson` /
`HsBaConfigFromJson` (see [DllHsBaSlicer README](../DllHsBaSlicer/README.md)). Ownership rule:
decoded strings are `std::malloc`'d and must be released via `FreeLoadedConfigStrings` /
`HsBaFreeLoadedPipelineConfig`, identical to `LoadPipelineParams`.

## Pipeline Orchestration Kernel (`Pipeline/`)

`Pipeline/*_pipeline.hpp` carries the per-process stage logic (Slice → Support → Fill → Path for
FDM; Preprocess → Slice → Floor → Support → Export for SLA; the Lua-script-driven export flow for
SLS/SLM/LOM/TDP/WAAM; and the Lua-environment entry for Custom) that previously lived inside the
Dll coroutines. Both `DllHsBaSlicer/*_pipeline.cpp` and `ModuleHsBaSlicer` call into one kernel
implementation, so they cannot drift apart on stage order, percentages, spiral/vase handling,
top/bottom solid layering, density-driven spacing, seam staggering, cooperative cancellation or
layer-geometry capture.

### Shared types

```cpp
#include "LibHsBaSlicer/Pipeline/kernel_types.hpp"
namespace HsBa::Slicer::Kernel {
    struct GeometryCapture {                 // Populated only when cfg.capture_geometry was set
        bool valid;
        std::vector<PolygonsD> outlines;     // Part contours per layer
        std::vector<PolygonsD> fills;        // FDM infill / SLA floor rings per layer
        std::vector<PolygonsD> supports;     // Support cross sections per layer
        std::vector<double>  zs;             // Layer platform heights (mm)
        std::vector<double>  path_xyz;       // Flattened x,y,z triples for a continuous (spiral) path
    };
    struct Hooks {                           // Native callbacks the kernel invokes
        std::function<void(int, std::string_view)> progress; // [0,100], stage text
        const std::atomic<bool>* cancel_flag = nullptr;      // Polled at stage boundaries and inside layer loops
    };
}
```

### Per-process entry points

| Header | Function | Input | Output struct |
| --- | --- | --- | --- |
| `fdm_pipeline.hpp` | `Kernel::RunFdm` | `HsBaFdmPipelineConfig_t` + `Hooks` | `Kernel::FdmOutput` (`success`, `total_layers`, `gcode`, `error`, `elapsed_seconds`, `cancelled`, `geometry`) |
| `sla_pipeline.hpp` | `Kernel::RunSla` | `HsBaSlaPipelineConfig_t` + `Hooks` | `Kernel::SlaOutput` |
| `sls_pipeline.hpp` | `Kernel::RunSls` | `HsBaSlsPipelineConfig_t` + `Hooks` | `Kernel::SlsOutput` |
| `slm_pipeline.hpp` | `Kernel::RunSlm` | `HsBaSlmPipelineConfig_t` + `Hooks` | `Kernel::SlmOutput` |
| `lom_pipeline.hpp` | `Kernel::RunLom` | `HsBaLomPipelineConfig_t` + `Hooks` | `Kernel::LomOutput` |
| `tdp_pipeline.hpp` | `Kernel::RunTdp` | `HsBaTdpPipelineConfig_t` + `Hooks` | `Kernel::TdpOutput` |
| `waam_pipeline.hpp` | `Kernel::RunWaam` | `HsBaWaamPipelineConfig_t` + `Hooks` | `Kernel::WaamOutput` |
| `custom_pipeline.hpp` | `Kernel::RunCustom` | `HsBaCustomPipelineConfig_t` + `Hooks` | `Kernel::CustomOutput` |
| `machine_pipeline.hpp` | `Kernel::RunMachine` | `HsBaMachinePipelineConfig_t` + `Hooks` | `Kernel::MachineOutput` (adds `scan_point_count`, `removed_volume`) |
| `coating_pipeline.hpp` | `Kernel::RunCoating` | `HsBaCoatingPipelineConfig_t` + `Hooks` | `Kernel::CoatingOutput` (adds `zone_count`, `coat_volume`, `mask_dir`) |

Each kernel entry takes the C-ABI config struct (the common currency both callers already hold)
and returns a native output struct holding `std::string` errors / G-code / export paths plus the
optional `GeometryCapture`. The Dll converts the output into `HsBa*PipelineResult_t` (malloc'ing
strings, parking the geometry into its snapshot pool); the module returns it as the corresponding
`*Result` class so a `FdmPipeline::run()` keeps native lifetimes.

```cpp
#include "LibHsBaSlicer/Pipeline/fdm_pipeline.hpp"
#include "pipelinetypes/pipeline_types.h"
#include <atomic>

HsBaFdmPipelineConfig_t cfg = HsBaFdmConfigDefault();
cfg.model_path = "model.stl";
cfg.output_path = "out.gcode";

std::atomic<bool> cancel{false};
HsBa::Slicer::Kernel::Hooks hooks{
    [](int pct, std::string_view stage) { /* UI hook */ },
    &cancel,
};
auto out = HsBa::Slicer::Kernel::RunFdm(cfg, hooks);
if (out.success) {
    // out.gcode / out.total_layers / out.geometry
}
```

> The kernel is **synchronous**: `ParallelForLayers` in `base/parallel.hpp` is byte-identical to
> the coroutine wrapper when driven blocking, which is exactly how the Dll synchronous entry
> (`task.get_result()`) and the module's `run()` consume it. Asynchronous semantics belong to the
> caller: the Dll wraps the kernel inside a coroutine task / `HsBaSubmitJob` job; the module
> composes the kernel into its own `Task`/`Job` types.

## SLA Floor / Render / Package

Use `Floor/sla_floor.hpp` for SLA raft generation, layer image rendering, and zip package export:

```cpp
#include "LibHsBaSlicer/Floor/sla_floor.hpp"
using namespace HsBa::Slicer;

// Configure floor parameters
SlaFloorConfig floor_cfg;
floor_cfg.raft_offset = 2.0;
floor_cfg.border_width = 1.0;
floor_cfg.fill_spacing = 0.5;
floor_cfg.use_convex_hull = false;

// Generate complete floor (border + fill)
Polygons floor = GenerateFloorRaft(bottom_layer, floor_cfg);

// Render polygons to layer image
RenderPolygonsToImage(layer_polys, 1920, 1080, "output/layer_0.png");

// Package as zip
SlaPackage pkg;
pkg.layer_outlines = layers;
pkg.image_width = 1920;
pkg.image_height = 1080;
SaveSlaPackage(pkg, "output/result.zip");

// Or use Lua custom export
SaveSlaPackageLua(pkg, "output/result.zip", lua_script, "export_sla");
```

### Main Functions

| Function | Description |
| --- | --- |
| `GenerateFloorContact()` | Compute build-plate contact area |
| `GenerateFloorRaft()` | Generate complete raft (border + fill) |
| `GenerateFloorBorder()` | Generate border ring only |
| `GenerateFloorFill()` | Generate internal fill only |
| `LuaCustomFloorByFile()` | Custom floor via Lua script file |
| `LuaCustomFloorByString()` | Custom floor via inline Lua script |
| `RenderPolygonsToImage()` | Render polygons to image (PNG/JPG/SVG) |
| `SaveSlaPackage()` | Package as zip archive |
| `SaveSlaPackageLua()` | Package with Lua custom export logic |

## SLS Lua Export

Use `Path/sls_export.hpp` for SLS export. SLS has no standard output format; output is entirely determined by the Lua script:

```cpp
#include "LibHsBaSlicer/Path/sls_export.hpp"
using namespace HsBa::Slicer;

SlsPackage pkg;
pkg.layer_outlines = layers;      // Per-layer outlines
pkg.layer_z_heights = z_heights;  // Per-layer Z heights

// Lua script receives config/images/output_path globals
SaveSlsPackageLua(pkg, "output/result.zip", "scripts/export_sls.lua", "export_sls");
```

## Post-Processing Export (Subtractive / Coating)

The two post-processing pipelines do not write through the slicing or image packaging channels; the
work is done by the thin wrappers `Path/machine_export.hpp` and `Path/coating_export.hpp` (the
matching C ABI entries in the Dll layer only marshal structs).

```cpp
#include "LibHsBaSlicer/Path/machine_export.hpp"
#include "LibHsBaSlicer/Path/coating_export.hpp"
using namespace HsBa::Slicer;

// Subtractive: motion words only (G21/G90/G17, G0 travels, G1 cuts); spindle, coolant and tool
// changes belong to the post-processor.
MachineToolPath tp;                       // layers / rapid_height / travel_feed / cut_feed / plunge_feed
SaveMachinePath(tp, "out/program.nc");    // third argument: inline Lua post-processor text

// Coating: robot program plus one mask image per level
CoatingProgram prog;                      // paths / brand / travel_velocity / spray_velocity
SaveCoatingProgram(prog, "out/program.txt");   // third argument: export_coating() script file path
WriteCoatingMasks(masks, zs, "out/program_masks", 0.2);  // layer_%04d.png, white = coated
```

Both writers return `bool` and optionally report the failure detail through `error_out`; the verdict is
made before the output file is opened, so no empty file is left behind. Their script guards are asymmetric:
`SaveMachinePath` returns `false` when the inline script neither returns a string nor sets `result`,
whereas `SaveCoatingProgram` accepts the empty text and writes it. They build a `PointsPath` and a
`RobotPath` respectively, so the globals available to a Lua script follow the path-writer convention (see
section C.5 of the [Pipeline Lua API Reference](../lua_pipeline_api.md)).

## Path Optimization (Pre-Path-Output)

Use `Path/path_optimizer.hpp` for pre-path-output optimization: independent polygon regions are modeled as
graph vertices (AreaGraph) and the region visiting order minimizing travel cost is solved, reducing travel
moves in the final output. Two modes by execution timing (cannot be mixed within one optimizer):

| Mode | Execution Timing | Region Input | Gates (candidate entry/exit points) | Output |
| --- | --- | --- | --- | --- |
| Polygon mode | Before fill | Polygons themselves (contours) | All polygon vertices | Polygons in optimized order (for subsequent fill) |
| Fill-result mode | After fill | Fill paths (multi-point polylines supported) | First/last endpoint of each polyline | Complete fill paths |

### C++ API

```cpp
#include "LibHsBaSlicer/Path/path_optimizer.hpp"
using namespace HsBa::Slicer;

// Polygon mode (before fill): outputs polygons in optimized order for subsequent filling
RegionPathOptimizer opt;
opt.addPolygonRegion(1, region1_polys);
opt.addPolygonRegion(2, region2_polys);
opt.optimizeOrder();                       // Genetic TSP for >= 3 regions
PolygonsD ordered_polys = opt.buildPolygons();
// Region-internal order arranged greedily; each polygon only rotates its start vertex to the entry gate, winding direction preserved

// Fill-result mode (after fill): supports multi-point polylines, outputs complete fill paths
RegionPathOptimizer opt2;
opt2.addRegion(1, region1_paths);
opt2.addRegion(2, region2_paths);
opt2.addRoute(1, 2, 42.0);                 // Optional: manual override of inter-region travel cost (symmetric)
opt2.optimizeOrder();
PolygonsD full_paths = opt2.buildPaths();  // Region-internal path direction/order arranged greedily to reduce jumps

// Full combination graphs: let a user algorithm decide the region visit order
RegionPathOptimizer opt3;
opt3.addRegion(1, region1_paths);
opt3.addRegion(2, region2_paths);
opt3.addRegion(3, region3_paths);
auto fg = opt3.getFullGraph();             // N x N pairwise shortest-path cost matrix + flat edge list
auto eg = opt3.getExpandedGraph();         // gate-level expanded graph (all entry/exit vertices and edges)
opt3.setCustomTour({3, 1, 2});             // feed a user-computed order (skips the built-in genetic TSP)
PolygonsD custom_paths = opt3.buildPaths();
```

### Lua Script Embedding (the only delivery entry)

The script environment registers the global table `PathOptimize`:

| Lua Interface | Description |
| --- | --- |
| `PathOptimize.new()` | Create optimizer object (`addPolygons`/`addRegion`/`addRoute`/`optimizeOrder`/`buildPolygons`/`buildPaths`/`getFullGraph`/`getExpandedGraph`/`setCustomTour`) |
| `PathOptimize.optimizePolygons(regions)` | One-shot polygon-mode optimization, returns polygons in optimized order |
| `PathOptimize.optimizeRegions(regions)` | One-shot fill-result-mode optimization, returns complete fill paths (multi-point polylines supported) |

The optimizer object additionally exposes the **full combination graphs** so users can design arbitrary path-optimization algorithms in Lua:

| Lua Interface | Description |
| --- | --- |
| `opt:getFullGraph()` | Area-level complete graph: `{vertices, distMatrix (false = unreachable), edges, areaCount}` — pairwise gate-aware shortest-path costs |
| `opt:getExpandedGraph()` | Gate-level expanded graph: `{vertices (areaId/gateId/isExit), edges (from/to/weight, 1-based), vertexCount, edgeCount}` |
| `opt:setCustomTour(tour[, entryGates])` | Feed a user order (array of ids) and optional `{[areaId]=gateIndex}` map; `buildPaths()`/`buildPolygons()` reuse it, skipping the built-in genetic TSP |

where `regions` = array of regions, each region = array of polylines/polygons, each polyline/polygon = array of `{x=.., y=..}` points.

Script contract: the function receives `regions` and returns the optimized result table in the same format;
polygon operations and fill functions are also available inside the script.
See `tests/PolygonFill/optimize_paths.lua` (built-in strategies) and `tests/PolygonFill/custom_tsp.lua`
(user-defined algorithms over the full graph) for example scripts:

```lua
-- Fill-result mode: outputs complete fill paths (multi-point polylines supported)
function optimize_paths(regions)
    return PathOptimize.optimizeRegions(regions)
end

-- Polygon mode (before fill): outputs polygons in optimized order for subsequent filling
function optimize_polygons(regions)
    return PathOptimize.optimizePolygons(regions)
end

-- User-defined algorithm over the full combination graph (nearest-neighbor example)
function optimize_paths_custom(regions)
    local opt = PathOptimize.new()
    for i, paths in ipairs(regions) do
        opt:addRegion(i, paths)
    end
    local graph = opt:getFullGraph()          -- N x N pairwise cost matrix
    local tour = { graph.vertices[1] }         -- start from the first region
    -- ...pick the cheapest unvisited region each step, then feed the order back...
    opt:setCustomTour(tour)
    return opt:buildPaths()
end
```

C++ embedding entries (script file / inline string variants):

| Function | Description |
| --- | --- |
| `LuaOptimizeRegionPolygons()` / `LuaOptimizeRegionPolygonsString()` | Polygon mode (default function name `optimize_polygons`) |
| `LuaOptimizeRegionPaths()` / `LuaOptimizeRegionPathsString()` | Fill-result mode (default function name `optimize_paths`) |

```cpp
// The script environment registers polygon operations, fill and PathOptimize functions; extra registrations can be appended via lua_reg
PolygonsD optimized = LuaOptimizeRegionPaths(regions, "scripts/optimize_paths.lua");
```

### Pipeline Integration

Per the layered contract, `RegisterLuaPathOptimizeFunctions` is integrated into the **Fill stage**: the Lua
environment of `LuaCustomFillByFile()` automatically registers `PathOptimize` in addition to the external 2D
function pool, so fill scripts can optimize region order directly before path output.
The Slice/Support/SLS Output/SLA Output stages have no travel-move semantics and are not integrated.


## Version Information

```cpp
#include "LibHsBaSlicer/version_info.hpp"
using namespace HsBa::Slicer;

std::string json = GetVersionJson();  // JSON format version info
std::string xml = GetVersionXml();    // XML format version info
```

## Typical Workflow

1. **Preprocess**: Load model via `LoadModel()`, apply transforms, optionally perform boolean operations/shelling
2. **Slice**: Generate layer contours via `Slice()` at each layer height
3. **Support**: Generate support structures via `GenerateAllFdmSupport()` / `GenerateAllSlaSupport()`
4. **Fill**: Fill layer polygons via `FillPolygon()` or `FillWithBorder()`; optionally optimize region path order via `RegionPathOptimizer` / Lua scripts before fill (polygon mode) or after fill (fill-result mode)
5. **Path**: Generate G-code paths via `GenerateGCodePathV2()` with multi-firmware output
6. **SLA Export**: Use `GenerateFloorRaft()` + `RenderPolygonsToImage()` + `SaveSlaPackage()` for SLA output
7. **SLS Export**: Use `SaveSlsPackageLua()` for Lua-script-determined output format

## Advanced Model Preprocessing (CGAL/OCCT)

When compiled with the `USE_CGAL` macro enabled, the preprocessing module provides the following advanced geometric operations:

```cpp
#include "LibHsBaSlicer/Preprocess/model_preprocess.hpp"
using namespace HsBa::Slicer;

// Load models
LoadModel("body", "models/body.step");    // BRep via OCCT
LoadModel("cavity", "models/cavity.stl"); // Mesh via IGL

// Insert externally constructed model into pool
auto custom_model = std::make_shared<FullTopoModel>(/*...*/);
InsertModel("custom", custom_model);

// ThickSolid (shell) - requires OCCT BRep source
ThickSolidModel("body", "shelled", 2.0f);

// ThickSolid with face exclusion (open faces specified as vertex loops)
std::vector<std::vector<Eigen::Vector3f>> open_faces = {{{0,0,0},{1,0,0},{1,1,0}}};
ThickSolidModel("body", "shelled_open", open_faces, 2.0f);

// Boolean operations - OCCT for BRep-BRep, IGL/CGAL fallback for mesh
BooleanUnion("body", "cavity", "merged");
BooleanDifference("body", "cavity", "cut");
BooleanIntersection("body", "cavity", "common");
BooleanXor("body", "cavity", "xor_result");

// Pool management
ContainsModel("merged");   // true
ModelCount();              // number of models
GetModelNames();           // all names
CleanupModels();           // remove unreferenced models
```

### Triangle-mesh export

`GetModelTriangles` returns the model as an `Eigen` vertex / face pair (igl style). Mesh models
answer from their stored data; BRep models (STEP / IGES / BREP, text CSG) are tessellated on
demand, so the triangle count follows the kernel's default deflection.

```cpp
auto [vertices, faces] = GetModelTriangles("merged");   // vertices: N x 3 (mm), faces: M x 3 (0-based)
```

The Dll C ABI exposes the same data as `HsBaGetModelTriangles` / `HsBaFreeModelTriangles`, packed
into a single `malloc`'d block (the same ownership contract as `HsBaLayerGeometry_t`).

### Process-wide publishing (`PublishModel` / `UnpublishModel`)

The model pool is **thread local**, and a pipeline coroutine runs its stages on executor threads,
so a model the caller registered on the UI thread is invisible to `RunFdm` / `RunSla` / ... by
name. `PublishModel(name)` keeps a second, process-wide reference under the same name that every
lookup in this file falls back to; transforms stay visible across threads until the model is
unpublished or removed. Concurrent publishes overwrite: the last publisher's instance is shared.

```cpp
LoadModel("body", "models/body.step");     // Caller-thread pool
PublishModel("body");                       // Make it visible to pipeline executor threads
Kernel::RunFdm(cfg, hooks);                 // cfg.model_name = "body" resolves on the worker thread
UnpublishModel("body");                     // Drop the process-wide copy; the local entry remains
```

`RemoveModel` drops both the caller-thread pool entry and any published copy.

### Text CSG via OCCT DRAW (`BuildCsgModel`)

When OpenCASCADE is built with its Draw module (vcpkg feature `text-csg`, which adds the port
feature `opencascade[tcl]`), a B-Rep model can be defined by a *text* CSG script rather than a
file. `HasTextCsgSupport()` reports whether the running binary can evaluate such scripts;
`BuildCsgModel(name, script, shapeName)` returns a model that is fully interchangeable with one
loaded from a file (transformable, queryable, sliceable).

Each evaluation runs in a short-lived worker process, so Tcl `exit` or a native worker crash cannot
terminate the DLL host. This is crash isolation, not an OS sandbox: Tcl scripts still have the
worker's filesystem and process permissions. The bridge is not compiled into a REST server build by
default: `HSBA_ENABLE_TEXT_CSG` defaults to `AUTO`, which resolves to `OFF` whenever
`HSBA_BUILD_REST_API=ON`, and the bridge then stays out even when the OpenCascade package does
provide Draw. `HasTextCsgSupport()` reports false in such a binary and `BuildCsgModel` throws
`NotSupportedError`.

The script is OCCT DRAW Test Harness text, one command per line:

| Group | Commands |
| --- | --- |
| Primitives | `box`, `wedge`, `pcylinder`, `pcone`, `psphere`, `ptorus` |
| Transforms | `ttranslate`, `trotate`, `tscale`, `tmirror`, `tcopy`, `reset` |
| Booleans | `bcut`, `bfuse`, `bcommon`, `bsection` and the `bop*` family |
| Utilities | `compound`, `explode`, `orientation`, `nbshapes`, `checkshape`, `vprops` |
| Tcl | `set`, `expr` for parameter substitution |

```cpp
if (HasTextCsgSupport()) {
    static const char* bracket =
        "set t 3\n"
        "box base 60 40 $t\n"
        "pcylinder boss 8 12\n"
        "ttranslate boss 30 20 $t\n"
        "bfuse result base boss\n";
    auto model = BuildCsgModel("bracket", bracket);   // shapeName defaults to "result"
}
```

Failures surface as project exceptions: `InvalidArgumentError` for malformed scripts or invalid API arguments,
`AlreadyExistsError` for a duplicate model name, `NotSupportedError` when this build has no DRAW
Test Harness, `NotFoundError` when the requested shape is missing, and `RuntimeError` when the
worker exits abnormally or times out.
The interpreter is a full Tcl one and is **not sandboxed** (`exec`, `open`, `source`, `file`,
`readbrep`, `binsave`, ... all reachable); only trusted scripts should be passed.

### Kernel Routing Strategy

| Operation | BRep Model (OCCT) | Mesh Model (IGL/CGAL) |
| --- | --- | --- |
| Boolean operations | OCCT preferred | IGL/CGAL fallback |
| ThickSolid (shell) | Supported | Not supported (throws exception) |
| Loading | STEP/IGES/VRML/BREP | STL/OBJ/PLY/OFF |

## GCode Multi-Firmware Output (V2)

`GenerateGCodePathV2()` returns a `GCodePath` object (inheriting from `LayersPath`) that generates standard 3D printer GCode for the target firmware:

```cpp
#include "LibHsBaSlicer/Path/path_generator.hpp"
#include "paths/gcodepath.hpp"
using namespace HsBa::Slicer;

// Configure printer parameters
GCodePrinterConfig printer_cfg;
printer_cfg.nozzle_temp = 210.0f;
printer_cfg.bed_temp = 60.0f;
printer_cfg.filament_diameter = 1.75f;
printer_cfg.retract_length = 1.2f;

// Generate GCode path
auto gcode_path = GenerateGCodePathV2(layer_data, path_cfg, printer_cfg);

// Output by firmware format
std::string marlin_gcode = gcode_path->ToGCode(GCodeFirmware::Marlin);
std::string klipper_gcode = gcode_path->ToGCode(GCodeFirmware::Klipper);

// Save to file
gcode_path->SaveGCode("output/model.gcode", GCodeFirmware::Marlin);
```

### Supported Firmware Formats

| Firmware | Enum Value | Features |
| --- | --- | --- |
| Marlin | `GCodeFirmware::Marlin` | M104/M109 temp wait, G92 E0 reset, M82/M83 extrusion mode |
| RepRap/RRF | `GCodeFirmware::RepRap` | Additional M106 fan control, M82/M83 explicit switch |
| Klipper | `GCodeFirmware::Klipper` | SET_PRESSURE_ADVANCE, M220/M221 speed/flow percentage, SET_FAN_SPEED |

### GCodePrinterConfig Fields

| Field | Default | Description |
| --- | --- | --- |
| `nozzle_diameter` | 0.4 | Nozzle diameter (mm) |
| `filament_diameter` | 1.75 | Filament diameter (mm) |
| `nozzle_temp` | 200.0 | Nozzle temperature (°C) |
| `bed_temp` | 60.0 | Bed temperature (°C) |
| `retract_length` | 1.0 | Retraction length (mm) |
| `retract_speed` | 40.0 | Retraction speed (mm/s) |
| `first_layer_speed` | 20.0 | First layer speed (mm/s) |
| `relative_extrusion` | false | Relative extrusion mode (M83) |
| `enable_retraction` | true | Enable retraction |

> The original `GenerateGCodePath()` remains available (returns `PointsPath`) for backward compatibility.

## Namespace

All APIs are in the `HsBa::Slicer` namespace.

## Samples

- `samples/LibHsBaSlicer/main_header.cpp` — Full FDM slicing workflow using traditional #include
- `samples/LibHsBaSlicer/main_module.cpp` — C++20 module version (`import hsba.slicer;`, class-based API)
- `samples/CsgModel/main.cpp` — Text CSG (OCCT DRAW) C ABI workflow; primitives, Tcl parameters, fuse / cut, handoff to the FDM pipeline, and failure-reason probing

## C++20 Module Version (ModuleHsBaSlicer)

If your compiler supports C++20 modules, use the `ModuleHsBaSlicer` wrapper for a class-based API:

```cpp
#include <iostream>          // MSVC: #include must precede import
#include "LibHsBaSlicer/Preprocess/model_preprocess.hpp"  // GMF types not exported
#include "pipelinetypes/pipeline_types.h"

import hsba.slicer;
using namespace HsBa::Slicer;

Model model("bunny", "model.stl");   // RAII
HsBaFdmPipelineConfig_t cfg = defaultFdmConfig();
cfg.output_path = "out.gcode";
FdmPipeline pipeline(cfg);
FdmResult result = pipeline.run(model);  // Full pipeline
```

**Important**:
- On MSVC, `#include` must appear before `import` (otherwise C2572 redefinition errors)
- Project types in the GMF (`ModelInfo`, etc.) are NOT exported by the module; consumers must `#include` them directly
- The aliases `Point2`/`Polygon`/`Polygons`/`Point2D`/`PolygonD`/`PolygonsD`/`LuaRegFunc` are re-exported on MSVC only: GCC (>= 15) and Clang reject re-declaring a GMF name in the module purview, so include `2D/IntPolygon.hpp`, `2D/FloatPolygons.hpp` and `LibHsBaSlicer/Extends/LuaAddFunction.hpp` when naming them
- Config structs are shared from `pipelinetypes/pipeline_types.h`—do NOT redefine them
- The module wrapper builds on MSVC, Clang or GCC >= 16 only: GMF headers (Eigen/libstdc++) expose TU-local entities, which GCC 15 treats as a hard error; the configure-time probe then disables `HSBA_SLICER_MODULE` automatically, so use the classic `#include` API (see `samples/LibHsBaSlicer/main_header.cpp`) or the DllHsBaSlicer C ABI instead

See [C++ Usage Guide](../cpp_cmake_usage.md#using-modulehsbaslicer-c20-module) for details.
