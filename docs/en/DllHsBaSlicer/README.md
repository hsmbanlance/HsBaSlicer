# DllHsBaSlicer Module

DllHsBaSlicer is the **upper-level C export shared library** of HsBaSlicer. It wraps the C++ slicing core of [LibHsBaSlicer](../LibHsBaSlicer/) behind a pure C ABI so that any host language — **Qt / wxWidgets / Unity / Unreal Engine / C# / Java / Python / Swift** — can call the slicer cross-platform.

Internally the pipeline scheduling is built on C++20 coroutines, and both **synchronous** and **asynchronous** call styles are provided.

## Design Position

```
Host application (Qt / wxWidgets / Unity / UE / Android / iOS ...)
        |  pure C ABI (extern "C")
        v
DllHsBaSlicer  <- this module: C export layer (dll / so / dylib / static lib)
        |  calls only LibHsBaSlicer exported functions
        v
LibHsBaSlicer  <- C++ static lib: Preprocess / Slice / Support / Fill / Path Generation
```

Constraint: DllHsBaSlicer may only call LibHsBaSlicer's exported interfaces and never touches lower-level modules directly, keeping the ABI boundary clean.

## Build Artifacts

| Platform | Artifact | Notes |
| --- | --- | --- |
| Windows | `DllHsBaSlicer.dll` + `.lib` import library | Output to `bin/<CONFIG>/` |
| Linux | `libDllHsBaSlicer.so` | Shared library |
| macOS | `libDllHsBaSlicer.dylib` | Shared library |
| Android | `libDllHsBaSlicer.so` | Shared library, called via JNI |
| iOS | `libDllHsBaSlicer.a` | **Static library** (iOS forbids loading arbitrary dylibs) |

All public headers are exported to `include/HsBaSlicer/` in the install tree.

## Headers

| Header | Content |
| --- | --- |
| `dllexport.h` | `HSBA_SLICER_API` export macro |
| `initialize.h` | `initialize()` global initialization (must be called first) |
| `model_preprocess.h` | Model preprocessing interface (load/transform/query/boolean/shell) |
| `fdm_pipeline.h` | FDM full-pipeline interface |
| `sla_pipeline.h` | SLA full-pipeline interface |
| `sls_pipeline.h` | SLS full-pipeline interface |
| `slm_pipeline.h` | SLM metal powder-bed full-pipeline interface |
| `lom_pipeline.h` | LOM laminated-object full-pipeline interface |
| `tdp_pipeline.h` | 3DP binder-jetting full-pipeline interface |
| `waam_pipeline.h` | WAAM arc-additive (robot) full-pipeline interface |
| `machine_pipeline.h` | Subtractive post-processing pipeline (scan alignment → stock → 2.5D tool path) |
| `coating_pipeline.h` | Paint/plating post-processing pipeline (zones → conformal gun path → robot program / masks) |
| `file_transfer_pipeline.h` | File transfer pipeline interface (sync/async) |
| `param_store_pipeline.h` | Process-parameter store pipeline interface (save/load) |
| `config_json_pipeline.h` | Reflection-driven PipelineConfig ↔ JSON codec (default JSON, encode, decode) |
| `custom_pipeline.h` | Custom Lua pipeline interface (sync/async) |
| `lua_policy.h` | Lua security policy interface (host-side switch, preset-script exemption, capability queries) |
| `pipeline_convert.h` | Proto serialized bytes ↔ C struct conversion |
| `lua_register.h` | Lua extension function registration (2D/3D/File/Event callbacks) |
| `event_source_register.h` | C++ event source registration (Zipper progress / DB events) |
| `progress_stage.h` | Progress stage classification (stage text ↔ enum ↔ stable identifier) |
| `geometry_export.h` | Layer geometry snapshot queries (outline/fill/support rings, the continuous toolpath of a spiral run, refcounting & reclamation) |
| `job_control.h` | Job handle interface (true async submit, cancellation, polling, unified result view) |
| `version_info.h` | Version information (JSON / XML strings) |
| `pipelinetypes/pipeline_types.h` | All config/result structs, enums, callback types and inline default initializers (**no DLL dependency**, can be included standalone) |

## API Overview

### Initialization

```c
void initialize(void);   // call once after process startup
```

### Model Preprocessing

Standalone model management interface for operating on models before or outside pipeline execution. Models are referenced via opaque handles (`void*`) with internal reference counting for lifetime management.

#### Basic Operations

```c
void* HsBaLoadModel(const char* name, const char* file_path);  // Load model (IGL: STL/OBJ/PLY/OFF; OCCT: STEP/IGES/VRML/BREP)
void* HsBaGetModel(const char* name);                          // Get a previously loaded model
void  HsBaRemoveModel(const char* name);                       // Remove model from pool
int   HsBaContainsModel(const char* name);                     // Check if model exists
int   HsBaModelCount(void);                                    // Number of models in pool
int   HsBaCleanupModels(void);                                 // Clean up unreferenced models
```

#### Transform Operations

```c
int HsBaTranslateModel(const char* name, float tx, float ty, float tz);       // Translation
int HsBaRotateModel(const char* name, float qx, float qy, float qz, float qw); // Rotation (quaternion)
int HsBaScaleModelUniform(const char* name, float scale);                      // Uniform scale
int HsBaScaleModel(const char* name, float sx, float sy, float sz);            // Non-uniform scale
```

#### Query Operations

```c
int HsBaGetModelInfo(const char* name, float out_bbox_min[3], float out_bbox_max[3], float* out_volume);
```

#### Triangle-Mesh Export

```c
typedef struct HsBaModelTriangles
{
    int          vertex_count;   // Number of stored vertices
    const float* xyz;            // Flattened interleaved coords, length 3 * vertex_count, owns the malloc'd block
    int          face_count;     // Number of stored triangles
    const int*   indices;        // Flattened 0-based vertex indices, length 3 * face_count, inside the same block
} HsBaModelTriangles_t;

int  HsBaGetModelTriangles(const char* name, HsBaModelTriangles_t* out);
void HsBaFreeModelTriangles(HsBaModelTriangles_t* tris);   // NULL or already freed: no-op
```

Both arrays live inside a single `malloc`'d block starting at `xyz`, the same ownership contract as
`HsBaLayerGeometry_t`: never `free` the arrays individually; call `HsBaFreeModelTriangles` exactly
once. An empty face section still hands back a valid (shared) address inside the block rather than
NULL, so a mesh-less model exports successfully with both counts at zero. Mesh models return their
stored triangles; BRep models (STEP / IGES / BREP, text CSG) are tessellated on demand and the
count depends on the kernel's deflection settings.

#### Text CSG (OCCT DRAW)

When OpenCASCADE is built with its Draw module (vcpkg feature `text-csg`, which adds the port
feature `opencascade[tcl]`), a B-Rep model can be defined by a *text* CSG script instead of a file.
Each evaluation runs in a short-lived worker process, protecting the DLL host from Tcl `exit` and
native worker crashes. This is crash isolation, not an OS sandbox: scripts still have the worker's
filesystem and process permissions. The feature remains compiled out of REST server builds by
default — `HSBA_ENABLE_TEXT_CSG` resolves `AUTO` to off there, and request bodies are untrusted.
`HsBaTextCsgAvailable()` reports the build state either way.

```c
int   HsBaTextCsgAvailable(void);                                              // 1 if HsBaBuildCsgModel can succeed
void* HsBaBuildCsgModel(const char* name, const char* script, const char* shape_name,
                        char* error_out, int error_cap);                      // opaque handle, NULL on failure
```

`script` is DRAW Test Harness text, one command per line: primitives (`box`, `wedge`, `pcylinder`,
`pcone`, `psphere`, `ptorus`), transforms (`ttranslate`, `trotate`, `tscale`, ...), utilities
(`compound`, `explode`, `checkshape`, `vprops`, ...) and booleans (`bcut`, `bfuse`, `bcommon`,
`bsection`, `bop*`); Tcl `set` / `expr` provide parameter substitution. The model can then be
transformed, queried and sliced like one loaded from a file.

Unlike the boolean helpers that simply return NULL, `HsBaBuildCsgModel` always writes a NUL-
terminated UTF-8 reason into `error_out` (empty on success), so one print covers both outcomes.
A NULL `error_out` or `error_cap = 0` skips the message. An existing `name` is reported as a failure
rather than silently replaced.

#### Cross-thread Publishing

The model pool is **thread local** and pipeline coroutines run their stages on executor threads, so
a model built or loaded on the caller's thread is invisible to `HsBaRun*Pipeline` by name until
published. `HsBaPublishModel(name)` keeps a process-wide reference under the same name; queries,
transforms, triangle export and pipelines then share one instance.

```c
int HsBaPublishModel(const char* name);     // 1 if exists (locally or already published)
int HsBaUnpublishModel(const char* name);   // 1 if a published copy was dropped
```

`HsBaRemoveModel` drops both the caller-thread pool entry and the published copy. Concurrent
publishes overwrite: the last publisher's instance is shared.

#### Advanced Operations (require CGAL/OCCT)

```c
void* HsBaThickSolidModel(const char* source_name, const char* result_name, float thickness);  // Shell (requires OCCT BRep model)
void* HsBaBooleanUnion(const char* left_name, const char* right_name, const char* result_name);        // Boolean union
void* HsBaBooleanIntersection(const char* left_name, const char* right_name, const char* result_name); // Boolean intersection
void* HsBaBooleanDifference(const char* left_name, const char* right_name, const char* result_name);   // Boolean difference
void* HsBaBooleanXor(const char* left_name, const char* right_name, const char* result_name);          // Boolean XOR
```

#### Handle Management

```c
void HsBaReleaseModelHandle(void* handle);  // Release handle reference (model stays in pool)
```

> **Kernel routing strategy**: Boolean operations prefer OCCT (BRep-BRep); falls back to IGL/CGAL for mesh models. ThickSolid only supports OCCT BRep models. Advanced operations are compile-time gated by the `USE_CGAL` macro and return NULL when unavailable.

#### Model Preprocessing Example

```c
#include "initialize.h"
#include "model_preprocess.h"

int main(void)
{
    initialize();

    // Load mesh model (IGL)
    void* h1 = HsBaLoadModel("part_a", "models/part_a.stl");
    void* h2 = HsBaLoadModel("part_b", "models/part_b.stl");

    // Transform
    HsBaTranslateModel("part_b", 10.0f, 0.0f, 0.0f);

    // Boolean union (IGL/CGAL fallback for mesh)
    void* merged = HsBaBooleanUnion("part_a", "part_b", "merged");

    // Query
    float bmin[3], bmax[3], vol;
    HsBaGetModelInfo("merged", bmin, bmax, &vol);

    // Release handles
    HsBaReleaseModelHandle(h1);
    HsBaReleaseModelHandle(h2);
    HsBaReleaseModelHandle(merged);

    // Cleanup when done
    HsBaCleanupModels();
    return 0;
}
```

### FDM Pipeline

Preprocess -> Slice -> Support -> Fill -> Path Generation, outputs standard 3D printer G-code (supports Marlin / RepRap / Klipper firmware formats).

```c
HsBaFdmPipelineConfig_t HsBaCreateDefaultConfig(void);

HsBaFdmPipelineResult_t HsBaRunFdmPipeline(const HsBaFdmPipelineConfig_t* config,
                                           HsBaProgressCallback callback, void* user_data);

void HsBaRunFdmPipelineAsync(const HsBaFdmPipelineConfig_t* config,
                             HsBaProgressCallback callback, void* user_data,
                             HsBaResultCallback result_callback, void* result_user_data);

void HsBaFreePipelineResult(HsBaFdmPipelineResult_t* result);
```

#### GCode Firmware Selection

Use the `gcode_firmware` field to specify the target firmware for standards-compliant GCode output:

| Enum Value | Firmware | Features |
| --- | --- | --- |
| `HSBA_GCODE_MARLIN` | Marlin (default) | M104/M109 temp wait, G92 E0, M82/M83 |
| `HSBA_GCODE_REPRAP` | RepRap/RRF | Additional M106 fan control |
| `HSBA_GCODE_KLIPPER` | Klipper | SET_PRESSURE_ADVANCE, M220/M221, SET_FAN_SPEED |

#### Printer Configuration Fields (New)

| Field | Default | Description |
| --- | --- | --- |
| `gcode_firmware` | `HSBA_GCODE_MARLIN` | Target firmware type |
| `nozzle_diameter` | 0.4 | Nozzle diameter (mm) |
| `filament_diameter` | 1.75 | Filament diameter (mm) |
| `nozzle_temp` | 200.0 | Nozzle temperature (°C) |
| `bed_temp` | 60.0 | Bed temperature (°C) |
| `retract_length` | 1.0 | Retraction length (mm) |
| `retract_speed` | 40.0 | Retraction speed (mm/s) |
| `first_layer_speed` | 20.0 | First layer speed (mm/s) |
| `spiral_mode` | 0 | Spiralize the outer wall into a single continuous rising path (vase mode, 0=false, 1=true); when enabled the outer contour is emitted as one extrusion-continuous helix and per-layer infill/support are skipped |
| `randomize_start_point` | 0 | Start-point randomization (0=false, 1=true); when enabled, each per-layer closed contour/offset loop starts at a uniformly sampled random split point on one of its edges (deterministic per layer), staggering extrusion seams across layers and nested rings; selectable only for wire-deposition processes (FDM/TDP/WAAM) |
| `gcode_thumbnails` | 0 | Embed model projection previews into the G-code header comments (0=false, 1=true); see [G-code Preview Image Blocks](#g-code-preview-image-blocks). Only the FDM pipeline reads this field |
| `gcode_thumbnail_size` | 0 | Long edge of each preview image in pixels; 0 selects the default 256, and any other value is clamped to [32, 512]. Only read when `gcode_thumbnails` is 1 |

#### G-code Preview Image Blocks

When `gcode_thumbnails` is 1 the FDM pipeline projects the **original model mesh** (not the sliced
contours, and not the emitted motion commands) orthographically onto two planes - the XY top view
`model_top` and the XZ side view `model_side` - rasterizes each silhouette as a grayscale PNG (white
foreground on black) and Base64-encodes it. The two images are then carried inside the G-code as
comment lines, so a single `.gcode` file stays self-describing.

Every block is written **at the very top of the file, before `; Generated by HsBaSlicer`**, because a
preview reads only the head of a multi-megabyte file:

```
; thumbnail begin name=model_top width=256 height=256 format=png b64len=13142
; iVBORw0KGgoAAAANSUhEUgAA...   (72 Base64 characters per line, each line prefixed by exactly "; ")
; thumbnail end name=model_top
```

A view that could not be produced emits one line instead of an image, so a reader can tell "this
preview was skipped, and why" from "the feature was never asked for":

```
; thumbnail skipped name=model_side reason=mesh_too_large
```

The keys of the `begin` line are `name`, `width`, `height`, `format` and `b64len`, where `b64len` is
the **character count of the Base64 text** (not the decoded byte count). `reason` is one of
`mesh_too_large` (the mesh exceeds the 200000-triangle projection budget), `empty_silhouette` (the
projection has no area), `render_failed` (rasterization failed) or `image_too_large` (the encoded
image is over the 48 KiB budget that keeps both blocks inside a 64 KiB head read). An encoded image
larger than that budget, or a mesh above the triangle budget, leaves the other view untouched.

> **This block format is specific to this project.** It is deliberately *not* advertised as
> OctoPrint, PrusaSlicer or Cura thumbnail syntax - those use `; thumbnail <WxH>:<N>:` line prefixes
> and a different key set, and no third-party grammar is referenced here. A consumer that needs one
> of those dialects should emit additional lines at the same position rather than reinterpret these.
> When `gcode_thumbnails` is 0 (the default) no line is emitted and the header is byte-identical to
> earlier releases, so C hosts see no change.

### SLA Pipeline

Preprocess -> Slice -> Floor/Raft -> Support -> Export (zip of layer images), outputs a PNG/JPG/SVG layer-image archive.

```c
HsBaSlaPipelineConfig_t HsBaCreateDefaultSlaConfig(void);

HsBaSlaPipelineResult_t HsBaRunSlaPipeline(const HsBaSlaPipelineConfig_t* config,
                                           HsBaSlaProgressCallback callback, void* user_data);

void HsBaRunSlaPipelineAsync(const HsBaSlaPipelineConfig_t* config,
                             HsBaSlaProgressCallback callback, void* user_data,
                             HsBaSlaResultCallback result_callback, void* result_user_data);

void HsBaFreeSlaPipelineResult(HsBaSlaPipelineResult_t* result);
```

### SLS Pipeline

Preprocess -> Slice -> Lua-script export (no standard output format; entirely determined by the export script).

```c
HsBaSlsPipelineConfig_t HsBaCreateDefaultSlsConfig(void);

HsBaSlsPipelineResult_t HsBaRunSlsPipeline(const HsBaSlsPipelineConfig_t* config,
                                           HsBaSlsProgressCallback callback, void* user_data);

void HsBaRunSlsPipelineAsync(const HsBaSlsPipelineConfig_t* config,
                             HsBaSlsProgressCallback callback, void* user_data,
                             HsBaSlsResultCallback result_callback, void* result_user_data);

void HsBaFreeSlsPipelineResult(HsBaSlsPipelineResult_t* result);
```

> The SLS `export_lua_script` field **must not be NULL**.

### SLM Pipeline

Selective Laser Melting of metal powder beds (laser / e-beam). The flow mirrors SLS exactly (Preprocess -> Slice -> Lua-script export: zip + database registration, no floor/support), additionally carrying metal-specific parameters (material, energy source, shielding gas) that are folded into the config handed to the export script.

```c
HsBaSlmPipelineConfig_t HsBaCreateDefaultSlmConfig(void);

HsBaSlmPipelineResult_t HsBaRunSlmPipeline(const HsBaSlmPipelineConfig_t* config,
                                           HsBaSlmProgressCallback callback, void* user_data);

void HsBaRunSlmPipelineAsync(const HsBaSlmPipelineConfig_t* config,
                             HsBaSlmProgressCallback callback, void* user_data,
                             HsBaSlmResultCallback result_callback, void* result_user_data);

void HsBaFreeSlmPipelineResult(HsBaSlmPipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.06 / 0.08 | Layer / first-layer height (mm) |
| `laser_power` | 200.0 | Laser power (W) |
| `scan_speed` | 1000.0 | Scan speed (mm/s) |
| `hatch_spacing` / `hatch_rotation` | 0.1 / 67.0 | Hatch line spacing (mm) / inter-layer rotation (deg) |
| `bed_temperature` | 100.0 | Powder bed temperature (°C) |
| `material` | `HSBA_SLM_MATERIAL_TITANIUM` | Metal powder: IRON / ALUMINUM / TITANIUM / UNKNOWN |
| `light_source` | `HSBA_SLM_LIGHT_LASER` | Energy source: LASER / EBEAM / UNKNOWN |
| `protect_gas` | `HSBA_METAL_GAS_ARGON` | Shielding gas: ARGON / HELIUM / N2 / CO2 / UNKNOWN |
| `export_lua_script` | NULL | Export Lua script path (**must not be NULL**) |
| `export_lua_func` | NULL | Export function name, `export_slm` when NULL |
| `output_path` | NULL | Output path |

### LOM Pipeline

Laminated Object Manufacturing (sheet-by-sheet bonding + laser cutting). Slices per sheet thickness and hands each layer's contour outlines plus cut/bond parameters to the Lua export script.

```c
HsBaLomPipelineConfig_t HsBaCreateDefaultLomConfig(void);

HsBaLomPipelineResult_t HsBaRunLomPipeline(const HsBaLomPipelineConfig_t* config,
                                           HsBaLomProgressCallback callback, void* user_data);

void HsBaRunLomPipelineAsync(const HsBaLomPipelineConfig_t* config,
                             HsBaLomProgressCallback callback, void* user_data,
                             HsBaLomResultCallback result_callback, void* result_user_data);

void HsBaFreeLomPipelineResult(HsBaLomPipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.2 / 0.2 | Sheet / first-sheet thickness (mm) |
| `cut_speed` / `cut_power` / `cut_margin` | 300.0 / 0.8 / 0.5 | Laser cut speed (mm/s) / power [0,1] / contour offset (mm) |
| `bond_temperature` / `bond_pressure` / `bond_time` | 150.0 / 1.0 / 5.0 | Bonding temperature (°C) / pressure (MPa) / per-layer time (s) |
| `seal_contour` | 1 | Seal part edge (0=false, 1=true) |
| `cut_mode` | `HSBA_LOM_CUT_CONTOUR` | Cut mode: CONTOUR / HALFTONE |
| `export_lua_script` | NULL | Export Lua script path (**must not be NULL**) |
| `export_lua_func` | NULL | Export function name, `export_lom` when NULL |
| `output_path` | NULL | Output path |

### 3DP Pipeline

Binder jetting (powder bed + liquid binder). Slices per layer and hands each layer's binder-jet outlines plus head/curing parameters to the Lua export script.

```c
HsBaTdpPipelineConfig_t HsBaCreateDefaultTdpConfig(void);

HsBaTdpPipelineResult_t HsBaRunTdpPipeline(const HsBaTdpPipelineConfig_t* config,
                                           HsBaTdpProgressCallback callback, void* user_data);

void HsBaRunTdpPipelineAsync(const HsBaTdpPipelineConfig_t* config,
                             HsBaTdpProgressCallback callback, void* user_data,
                             HsBaTdpResultCallback result_callback, void* result_user_data);

void HsBaFreeTdpPipelineResult(HsBaTdpPipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.1 / 0.12 | Layer / first-layer height (mm) |
| `head_count` | 128 | Print-head nozzle count |
| `drop_spacing` | 0.05 | Binder drop spacing (mm) |
| `binder_saturation` | 0.6 | Binder saturation [0,1] |
| `ink_curing_time` | 1.0 | Per-layer curing time (s) |
| `bed_temperature` | 40.0 | Powder bed temperature (°C) |
| `binder_mode` | `HSBA_TDP_SINGLE` | Mode: FULL_COLOR / SINGLE / SINTERING |
| `spiral_mode` | 0 | Spiralize outer contour into a continuous rising path (0=false, 1=true) |
| `randomize_start_point` | 0 | Randomize closed-contour start points to edge split points per layer, staggering deposition seams (0=false, 1=true); selectable only for wire-deposition processes |
| `export_lua_script` | NULL | Export Lua script path (**must not be NULL**) |
| `export_lua_func` | NULL | Export function name, `export_tdp` when NULL |
| `output_path` | NULL | Output path |

### WAAM Pipeline

Wire Arc Additive Manufacturing (robot bead-by-bead metal deposition). Fundamentally different from bed-based modes: the output is a **robot language program** (ABB / KUKA / FANUC) rather than a layer-image zip. The `UNKNOWN` robot type requires a Lua path script to customize code generation.

```c
HsBaWaamPipelineConfig_t HsBaCreateDefaultWaamConfig(void);

HsBaWaamPipelineResult_t HsBaRunWaamPipeline(const HsBaWaamPipelineConfig_t* config,
                                             HsBaWaamProgressCallback callback, void* user_data);

void HsBaRunWaamPipelineAsync(const HsBaWaamPipelineConfig_t* config,
                              HsBaWaamProgressCallback callback, void* user_data,
                              HsBaWaamResultCallback result_callback, void* result_user_data);

void HsBaFreeWaamPipelineResult(HsBaWaamPipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `layer_height` / `first_layer_height` | 0.8 / 1.0 | Bead/layer height / first-layer height (mm) |
| `bead_width` | 1.2 | Deposited bead width (mm) |
| `travel_speed` / `wire_feed_speed` | 8.0 / 5.0 | Torch travel speed (mm/s) / wire feed speed (m/min) |
| `arc_current` / `arc_voltage` | 180.0 / 22.0 | Welding current (A) / arc voltage (V) |
| `gas_flow_rate` | 15.0 | Shielding gas flow (L/min) |
| `material` | `HSBA_WAAM_MATERIAL_STEEL` | Material: STEEL / ALUMINUM / TITANIUM / COPPER / UNKNOWN |
| `welding_process` | `HSBA_WAAM_WELD_ARC` | Process: ARC / LASER / UNKNOWN |
| `protection` / `protect_gas` | `SHIELD_GAS` / `ARGON` | Protection method (shield-gas / vacuum) / shielding gas |
| `interpass_temperature` | 100.0 | Interpass temperature (°C) |
| `robot_type` | `HSBA_WAAM_ROBOT_ABB` | Robot: ABB / KUKA / FANUC / UNKNOWN (requires a Lua path script) |
| `path_lua_script` / `path_lua_func` | NULL | Optional custom robot-code generator script and function name (built-in when NULL, default `export_waam`) |
| `spiral_mode` | 0 | Deposit the outer wall as one continuous, Z-rising bead (0=false, 1=true) |
| `randomize_start_point` | 0 | Randomize closed-contour start points to edge split points per layer, staggering bead start seams (0=false, 1=true); selectable only for wire-deposition processes |
| `output_path` | NULL | Output robot-program path |

> The WAAM result struct reports its output through the `output_path` field (the robot-program path), rather than the `export_path` used by the other pipelines.

### File Transfer Pipeline

Validate -> Establish connection pool -> Transfer files sequentially to a remote executor service.

```c
HsBaFileTransferPipelineConfig_t HsBaCreateDefaultFileTransferConfig(void);

HsBaFileTransferPipelineResult_t HsBaRunFileTransferPipeline(
    const HsBaFileTransferPipelineConfig_t* config,
    HsBaFileTransferProgressCallback callback, void* user_data);

void HsBaRunFileTransferPipelineAsync(
    const HsBaFileTransferPipelineConfig_t* config,
    HsBaFileTransferProgressCallback callback, void* user_data,
    HsBaFileTransferResultCallback result_callback, void* result_user_data);

void HsBaFreeFileTransferPipelineResult(HsBaFileTransferPipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `host` | NULL | Remote host address |
| `port` | NULL | Remote service port |
| `pool_size` | 4 | Connection pool size [1, 16] |
| `file_paths` | NULL | Array of file paths to transfer |
| `file_count` | 0 | Number of files |

### Param Store Pipeline

Persists each pipeline's process parameters (`HsBa*PipelineConfig_t` structs) into a database for **reuse**: upsert by a business-unique key (Save), read back into a caller-supplied struct by key (Load). It reuses the fileoperator ParamStore reflection / type-coercion machinery, storing one wide table per pipeline kind so no per-process table needs to be hand-authored. Synchronous interface; a single call internally performs "connect -> ensure table -> execute -> disconnect".

```c
HsBaParamStoreResult_t HsBaSavePipelineParams(const HsBaParamStoreConn_t* conn, HsBaPipelineKind kind,
                                              const char* table, const char* key, const void* config);

HsBaParamStoreResult_t HsBaLoadPipelineParams(const HsBaParamStoreConn_t* conn, HsBaPipelineKind kind,
                                              const char* table, const char* key, void* out_config);

void HsBaFreeLoadedPipelineConfig(HsBaPipelineKind kind, void* config);
void HsBaFreeParamStoreResult(HsBaParamStoreResult_t* result);
```

#### Connection struct `HsBaParamStoreConn_t`

| Field | Description |
| --- | --- |
| `backend` | Storage backend: `HSBA_PARAM_BACKEND_SQLITE` / `_MYSQL` / `_POSTGRESQL` (Android/iOS: SQLite only) |
| `sqlite_path` | SQLite database file path (used by the SQLite backend) |
| `host` / `port` / `user` / `password` / `database` | MySQL/PostgreSQL connection parameters; `port` `0` means use the adapter's default port |

#### Parameters

| Parameter | Description |
| --- | --- |
| `kind` | Config type `HsBaPipelineKind` (FDM/SLA/SLS/SLM/LOM/TDP/WAAM/CUSTOM/FILETRANSFER/MACHINE/COATING); must match the struct `config` points to |
| `table` | Target table name; `NULL` or `""` derives the default table from `kind` (e.g. `hsba_param_fdm`) |
| `key` | Business-unique key (e.g. a template name); must not be `NULL` |
| `config` / `out_config` | Pointer to the corresponding `HsBa*PipelineConfig_t` struct; for reads, initialize it with `HsBa*ConfigDefault()` first |

#### Result struct `HsBaParamStoreResult_t`

| Field | Description |
| --- | --- |
| `success` | `0`/`1`; `0` when a load misses or the backend is unavailable (errors are never swallowed) |
| `param_id` | Save: the persisted row id; Load: the matched row id |
| `error_message` | UTF-8 error message, freed via `HsBaFreeParamStoreResult` |
| `elapsed_seconds` | Elapsed time of the call (seconds) |

> **String ownership**: the `const char*` fields `HsBaLoadPipelineParams` fills into `out_config` are allocated by the library with `malloc` (`NULL` fields stay `NULL`); before reusing or discarding the struct you must call `HsBaFreeLoadedPipelineConfig(kind, &cfg)` to release them. `error_message` is released separately via `HsBaFreeParamStoreResult`.

> **Backend availability**: the MySQL/PostgreSQL branches are gated at compile time by `HSBA_USE_MYSQL` / `HSBA_USE_PGSQL`; when not compiled in, calls against those backends return `success=0` with an error message instead of crashing.

### Config JSON Pipeline

Exposes the same reflection-driven PipelineConfig ↔ JSON codec that the REST server uses
(`restapi/config_bridge`) as in-process C exports, so a GUI host that direct-links the core can
build config editors without an HTTP round-trip. Field name/type/default metadata comes from the
shared `param_reflect` `TypeInfo::fields` table and converges each field through `param_convert`
(`FieldToAny` / `AnyToField`); only the three reflected kinds (`const char*`, double/float,
int/int64_t/enum) appear in JSON. The wire-level Proto converters below remain unchanged; this
section is a sibling JSON path.

```c
// 1) Default JSON for a pipeline kind, mirrors a freshly initialized HsBa*ConfigDefault() struct
const char* HsBaGetDefaultConfigJson(HsBaPipelineKind kind);

// 2) Serialize a caller-owned config struct to pretty JSON
const char* HsBaConfigToJson(HsBaPipelineKind kind, const void* cfg);

// 3) Decode a JSON object into an existing struct (must be pre-initialized so const char* fields
//    start NULL). Returns 1 on success, 0 for an invalid kind, NULL pointers or malformed JSON.
int HsBaConfigFromJson(HsBaPipelineKind kind, const char* json, void* cfg);
```

> **String ownership**: `HsBaGetDefaultConfigJson` / `HsBaConfigToJson` return library-owned pointers
> that stay valid only until the next call of the same function on the same thread and **must not**
> be freed by the caller. `HsBaConfigFromJson` writes JSON-supplied strings into `cfg` with
> `std::malloc`; before discarding or reusing `cfg`, release them with `HsBaFreeLoadedPipelineConfig`
> (the same contract as `HsBaLoadPipelineParams`).

```c
HsBaFdmPipelineConfig_t cfg = HsBaFdmConfigDefault();
const char* defaults = HsBaGetDefaultConfigJson(HSBA_PIPELINE_FDM);  // do not free
printf("%s\n", defaults);

cfg.layer_height = 0.2f;
const char* json = HsBaConfigToJson(HSBA_PIPELINE_FDM, &cfg);        // do not free

HsBaFdmPipelineConfig_t out = HsBaFdmConfigDefault();
if (HsBaConfigFromJson(HSBA_PIPELINE_FDM, json, &out)) {
    // use out.layer_height / out.model_name ...
    HsBaFreeLoadedPipelineConfig(HSBA_PIPELINE_FDM, &out);
}
```

The underlying Lib functions live in `LibHsBaSlicer/ParamStore/config_json_ops.hpp`
(`DefaultConfigJson` / `ConfigToJson` / `ConfigFromJson`); the Dll entry points above only marshal
between the C ABI and the native `std::string` return type. See
[LibHsBaSlicer README](../LibHsBaSlicer/README.md) for the C++ surface.

#### Example

```c
HsBaParamStoreConn_t conn = {0};
conn.backend = HSBA_PARAM_BACKEND_SQLITE;
conn.sqlite_path = "params.db";

HsBaFdmPipelineConfig_t cfg = HsBaFdmConfigDefault();
cfg.layer_height = 0.2f;
cfg.model_name = "tough_template";

// Save (upsert by key)
HsBaParamStoreResult_t rw = HsBaSavePipelineParams(&conn, HSBA_PIPELINE_FDM, NULL, "tough_template", &cfg);
HsBaFreeParamStoreResult(&rw);

// Load (read back by key)
HsBaFdmPipelineConfig_t out = HsBaFdmConfigDefault();
HsBaParamStoreResult_t rd = HsBaLoadPipelineParams(&conn, HSBA_PIPELINE_FDM, NULL, "tough_template", &out);
if (rd.success) {
    // use out.layer_height / out.model_name ...
}
HsBaFreeLoadedPipelineConfig(HSBA_PIPELINE_FDM, &out);  // free the library-malloc'd strings
HsBaFreeParamStoreResult(&rd);
```

### Custom Lua Pipeline

Unlike FDM/SLA/SLS (whose stage order is fixed in C++ with optional per-stage Lua customization), the Custom pipeline delegates the **entire workflow to a Lua script**: the C++ side only builds the Lua environment, exposes every pipeline building block through the global `HsBa` table and calls the script's entry function. New processes can be added by editing a script, without rebuilding the library.

```c
HsBaCustomPipelineConfig_t HsBaCreateDefaultCustomConfig(void);

HsBaCustomPipelineResult_t HsBaRunCustomPipeline(const HsBaCustomPipelineConfig_t* config,
                                                 HsBaCustomProgressCallback callback, void* user_data);

void HsBaRunCustomPipelineAsync(const HsBaCustomPipelineConfig_t* config,
                                HsBaCustomProgressCallback callback, void* user_data,
                                HsBaCustomResultCallback result_callback, void* result_user_data);

void HsBaFreeCustomPipelineResult(HsBaCustomPipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `pipeline_lua_script` | NULL | Path to the pipeline Lua script |
| `pipeline_lua_source` | NULL | Inline Lua source, executed **before** the script file (parameter prelude) |
| `entry_func` | NULL | Entry function name, `run_pipeline` when NULL |
| `config_json` | NULL | Free-form JSON string, readable in Lua as `pipeline_config` |
| `model_name` / `model_path` | NULL | Model name / file path, readable as `model_name` / `model_path` |
| `output_path` | NULL | Default output path, readable as `output_path` |

> At least one of `pipeline_lua_script` / `pipeline_lua_source` must be set. All fields above can also be delivered as Proto bytes, see [Proto Serialization Conversion](#proto-serialization-conversion).

#### Script Environment

Injected globals: `HsBa` (operations table), `model_name`, `model_path`, `output_path`, `pipeline_config`, `pipeline_entry`. The pooled libraries (`PolygonOperations`, `Support`, `PolygonFill`, `PathOptimize`, `Zipper`, `Cipher`, `SQLiteAdapter`, ...) are available as well.

> If the host has tightened the process through [`lua_policy.h`](#lua-policy-with-preset-script-exemption), then `pipeline_lua_source` (inline text) and a `pipeline_lua_script` outside the preset directories run in a confined environment: some standard libraries, some file-flavoured `HsBa` operations and the database/loader registrations are absent or restricted. A host that never calls the policy API keeps the full environment, which is the historical behaviour of every single-machine DLL build.

`HsBa` operations (coordinates in mm):

| Group | Operations |
| --- | --- |
| Reporting | `progress(pct[, stage])`, `setLayers(n)`, `setOutputPath(path)` |
| Files | `readFile(path)`, `writeFile(path, content)` |
| Model | `loadModel(n, path)`, `buildCsgModel(n, script[, shape])`, `modelInfo(n)`, `translateModel`, `rotateModel`, `scaleModel`, `removeModel`, `modelNames` |
| Slicing | `layerCount(n, lh, flh)`, `layerZ(i, lh, flh)`, `slice(n, z)`, `sliceUnsafe(n, z)`, `toInt`, `toDouble` |
| Process | `fill(polys[, cfg])`, `fdmSupport(layers, cfg)`, `slaSupport(layers, cfg)`, `floor(bottom, cfg)` |
| Output | `toGcode(layers, cfg)`, `saveSlaPackage(tbl)`, `saveSlsPackage(tbl)`, `renderImage(polys, w, h, path)` |

Any truthy return value of the entry function means success (a string return is reported through `result_string`); returning `false`/`nil` or raising a Lua error means failure. `total_layers` and `output_path` are reported by the script via `HsBa.setLayers()` / `HsBa.setOutputPath()`.

#### Calling Via Protobuf

For cross-process / cross-language use there is no need to marshal every string field at the boundary: serialize the request as `custom_pipe_config` wire bytes, rebuild the C config struct on the receiving side with the C interface, run it as usual, and return the result as `custom_pipe_result` bytes.

```c
#include "pipeline_convert.h"

// 1. Receive custom_pipe_config bytes from the peer
HsBaCustomPipelineConfig_t cfg = HsBaCustomConfigDefault();
if (!HsBaCustomConfigFromProtoBytes(buf, size, &cfg)) { /* parse failure */ }

// 2. Identical to the plain call with directly assigned fields
HsBaCustomPipelineResult_t r = HsBaRunCustomPipeline(&cfg, OnProgress, NULL);

// 3. Release the deserialized strings and send the result back
HsBaFreeCustomConfigStrings(&cfg);
void* out_buf = NULL; int out_size = 0;
HsBaCustomResultToProtoBytes(&r, &out_buf, &out_size);  /* send out_buf[0, out_size) */
free(out_buf);
HsBaFreeCustomPipelineResult(&r);
```

The pipeline definition itself (stage order, operation combination) stays inside the Lua script — Proto only carries the script path / inline source plus the model and output inputs, which is why `custom_pipe_config` has far fewer fields than the FDM/SLA/SLS messages. The `pipeline_lua_source` field can ship a whole workflow, enabling file-free deployments.

### Subtractive Post-Processing Pipeline

Subtractive post-processing: the scan of the printed part is compared against the target CAD, the band of material that has to be ground away is derived, and a 2.5D tool path is generated level by level. The stage logic lives in `LibHsBaSlicer/Pipeline/machine_pipeline.hpp`; see **[machine_pipeline.md](./machine_pipeline.md)** for the full contract.

```c
HsBaMachinePipelineConfig_t HsBaCreateDefaultMachineConfig(void);

HsBaMachinePipelineResult_t HsBaRunMachinePipeline(const HsBaMachinePipelineConfig_t* config,
                                                   HsBaMachineProgressCallback callback, void* user_data);

void HsBaRunMachinePipelineAsync(const HsBaMachinePipelineConfig_t* config,
                                 HsBaMachineProgressCallback callback, void* user_data,
                                 HsBaMachineResultCallback result_callback, void* result_user_data);

void HsBaFreeMachinePipelineResult(HsBaMachinePipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `model_name` / `model_path` | NULL | Pool name / file of the target (finished) model; the pool name wins. `model_path` is also where a REST upload lands |
| `scan_name` / `scan_path` | NULL | Pool name / file (XYZ, VDB, PLY) of the measured point cloud; without it only the nominal allowance is ground |
| `stock_allowance` | 0.2 | Surface allowance left after grinding (mm) |
| `layer_height` | 0.3 | Cut depth per level (mm); grinding has no special first layer |
| `cutter_diameter` / `stepover` | 6.0 / 2.0 | Cutter diameter / stepover (mm); stepover is clamped to at most the tool radius |
| `strategy` | `HSBA_MACHINE_RING` | RING (inward offset contours) / ZIGZAG (45° raster) |
| `axis` | `HSBA_MACHINE_AXIS_Z` | Sectioning normal: Z / X / Y |
| `voxel_size` / `outlier_k` | 0.0 / 0 | Remesh voxel edge (0 = estimated) / neighbour count for outlier rejection (0 = none) |
| `output_path` | NULL | Tool-path file (.nc/.gcode); with NULL, `<model_name>_machine.nc` is used |
| `post_process_lua_script` | NULL | **Inline Lua source text** used to inject CAM semantics such as M3/M5/M6/G43 |

> `scan_point_count` / `removed_volume` in the result describe what this run planned, and `output_path` is the tool-path file (there is no `export_path`).
> Builds without a point-cloud backend (`HSBA_COPL=OFF` or no OpenVDB) can still serialize and submit; they only return a NotSupported-class error once a scan is actually supplied.

### Coating Post-Processing Pipeline

Non-subtractive post-processing: the part is partitioned by height, a conformal continuous gun path is generated, and per-level zone mask images can be written alongside. A zone may also name a colour, in which case the face colours of the colour source (.obj+MTL / .ply) are split into one mask stack per channel. The stage logic lives in `LibHsBaSlicer/Pipeline/coating_pipeline.hpp`; see **[coating_pipeline.md](./coating_pipeline.md)** for the full contract.

```c
HsBaCoatingPipelineConfig_t HsBaCreateDefaultCoatingConfig(void);

HsBaCoatingPipelineResult_t HsBaRunCoatingPipeline(const HsBaCoatingPipelineConfig_t* config,
                                                   HsBaCoatingProgressCallback callback, void* user_data);

void HsBaRunCoatingPipelineAsync(const HsBaCoatingPipelineConfig_t* config,
                                 HsBaCoatingProgressCallback callback, void* user_data,
                                 HsBaCoatingResultCallback result_callback, void* result_user_data);

void HsBaFreeCoatingPipelineResult(HsBaCoatingPipelineResult_t* result);
```

#### Configuration Fields

| Field | Default | Description |
| --- | --- | --- |
| `model_name` / `model_path` | NULL | Pool name / file of the part; the pool name wins |
| `mode` | `HSBA_COAT_PAINT` | PAINT (spray) / PLATING (contours grow with thickness) / INKJET_MASK (printing, masks forced on) |
| `coat_thickness` | 0.02 | Nominal coating thickness (mm) |
| `zones_json` | NULL | `[{"name":..,"offset":..,"z_from":..,"z_to":..,"color":..}]`; NULL = whole part, malformed entries are skipped |
| `color_source_path` | NULL | colour source (.obj with its .mtl, a coloured .ply, or a coloured .glb/.gltf where cgltf is installed); falls back to `model_path` when NULL |
| `spray_pitch` / `spray_standoff` | 4.0 / 20.0 | Gun-path level spacing / stand-off (mm) |
| `spray_axis` | `HSBA_MACHINE_AXIS_Z` | Gun approach axis: Z / X / Y |
| `samples_per_turn` | 64 | Resampled points per turn (>= 3) |
| `robot_brand` | NULL | `ABB` / `KUKA` / `FANUC` (case-insensitive); unrecognized values fall back to ABB |
| `output_path` | NULL | Robot program path; with NULL, `<model_name>_coating.txt` is used |
| `export_mask_images` | 1 | 1 = write `layer_%04d.png` per level into `<stem>_masks/` next to the program |
| `export_lua_script` | NULL | Lua export script **file path**; it must define `export_coating()` |

> The result's `zone_count` / `coat_volume` / `mask_dir` report the effective zone count, the coating volume budget and the mask directory; `mask_dir` is `NULL` when no masks were written. `color_channel_count` reports how many colour-channel stacks were written under `mask_dir` (0 for a colourless run).

### Proto Serialization Conversion

Bidirectional conversion between C structs and Protobuf serialized bytes, suitable for cross-process / cross-language communication. All output buffers are allocated with `malloc`; the caller is responsible for `free`.

```c
// FDM
int HsBaFdmConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaFdmPipelineConfig_t* config);
int HsBaFdmConfigToProtoBytes(const HsBaFdmPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaFdmResultFromProtoBytes(const void* proto_data, int proto_size, HsBaFdmPipelineResult_t* result);
int HsBaFdmResultToProtoBytes(const HsBaFdmPipelineResult_t* result, void** out_data, int* out_size);

// SLA
int HsBaSlaConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaSlaPipelineConfig_t* config);
int HsBaSlaConfigToProtoBytes(const HsBaSlaPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaSlaResultFromProtoBytes(const void* proto_data, int proto_size, HsBaSlaPipelineResult_t* result);
int HsBaSlaResultToProtoBytes(const HsBaSlaPipelineResult_t* result, void** out_data, int* out_size);

// SLS
int HsBaSlsConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaSlsPipelineConfig_t* config);
int HsBaSlsConfigToProtoBytes(const HsBaSlsPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaSlsResultFromProtoBytes(const void* proto_data, int proto_size, HsBaSlsPipelineResult_t* result);
int HsBaSlsResultToProtoBytes(const HsBaSlsPipelineResult_t* result, void** out_data, int* out_size);

// SLM
int HsBaSlmConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaSlmPipelineConfig_t* config);
int HsBaSlmConfigToProtoBytes(const HsBaSlmPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaSlmResultFromProtoBytes(const void* proto_data, int proto_size, HsBaSlmPipelineResult_t* result);
int HsBaSlmResultToProtoBytes(const HsBaSlmPipelineResult_t* result, void** out_data, int* out_size);

// LOM
int HsBaLomConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaLomPipelineConfig_t* config);
int HsBaLomConfigToProtoBytes(const HsBaLomPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaLomResultFromProtoBytes(const void* proto_data, int proto_size, HsBaLomPipelineResult_t* result);
int HsBaLomResultToProtoBytes(const HsBaLomPipelineResult_t* result, void** out_data, int* out_size);

// 3DP
int HsBaTdpConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaTdpPipelineConfig_t* config);
int HsBaTdpConfigToProtoBytes(const HsBaTdpPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaTdpResultFromProtoBytes(const void* proto_data, int proto_size, HsBaTdpPipelineResult_t* result);
int HsBaTdpResultToProtoBytes(const HsBaTdpPipelineResult_t* result, void** out_data, int* out_size);

// WAAM
int HsBaWaamConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaWaamPipelineConfig_t* config);
int HsBaWaamConfigToProtoBytes(const HsBaWaamPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaWaamResultFromProtoBytes(const void* proto_data, int proto_size, HsBaWaamPipelineResult_t* result);
int HsBaWaamResultToProtoBytes(const HsBaWaamPipelineResult_t* result, void** out_data, int* out_size);

// File Transfer
int HsBaFileTransferConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaFileTransferPipelineConfig_t* config);
int HsBaFileTransferConfigToProtoBytes(const HsBaFileTransferPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaFileTransferResultFromProtoBytes(const void* proto_data, int proto_size, HsBaFileTransferPipelineResult_t* result);
int HsBaFileTransferResultToProtoBytes(const HsBaFileTransferPipelineResult_t* result, void** out_data, int* out_size);

// Subtractive post-processing
int HsBaMachineConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaMachinePipelineConfig_t* config);
int HsBaMachineConfigToProtoBytes(const HsBaMachinePipelineConfig_t* config, void** out_data, int* out_size);
int HsBaMachineResultFromProtoBytes(const void* proto_data, int proto_size, HsBaMachinePipelineResult_t* result);
int HsBaMachineResultToProtoBytes(const HsBaMachinePipelineResult_t* result, void** out_data, int* out_size);

// Coating post-processing
int HsBaCoatingConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaCoatingPipelineConfig_t* config);
int HsBaCoatingConfigToProtoBytes(const HsBaCoatingPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaCoatingResultFromProtoBytes(const void* proto_data, int proto_size, HsBaCoatingPipelineResult_t* result);
int HsBaCoatingResultToProtoBytes(const HsBaCoatingPipelineResult_t* result, void** out_data, int* out_size);

// Custom Lua pipeline
int HsBaCustomConfigFromProtoBytes(const void* proto_data, int proto_size, HsBaCustomPipelineConfig_t* config);
int HsBaCustomConfigToProtoBytes(const HsBaCustomPipelineConfig_t* config, void** out_data, int* out_size);
int HsBaCustomResultFromProtoBytes(const void* proto_data, int proto_size, HsBaCustomPipelineResult_t* result);
int HsBaCustomResultToProtoBytes(const HsBaCustomPipelineResult_t* result, void** out_data, int* out_size);

// Memory cleanup
void HsBaFreeFdmConfigStrings(HsBaFdmPipelineConfig_t* config);
void HsBaFreeSlaConfigStrings(HsBaSlaPipelineConfig_t* config);
void HsBaFreeSlsConfigStrings(HsBaSlsPipelineConfig_t* config);
void HsBaFreeSlmConfigStrings(HsBaSlmPipelineConfig_t* config);
void HsBaFreeLomConfigStrings(HsBaLomPipelineConfig_t* config);
void HsBaFreeTdpConfigStrings(HsBaTdpPipelineConfig_t* config);
void HsBaFreeWaamConfigStrings(HsBaWaamPipelineConfig_t* config);
void HsBaFreeFileTransferConfigStrings(HsBaFileTransferPipelineConfig_t* config);
void HsBaFreeCustomConfigStrings(HsBaCustomPipelineConfig_t* config);
void HsBaFreeMachineConfigStrings(HsBaMachinePipelineConfig_t* config);
void HsBaFreeCoatingConfigStrings(HsBaCoatingPipelineConfig_t* config);
```

> Proto message definitions are in the `proto/` directory (`fdm_pipeline.proto`, `sla_pipeline.proto`, `sls_pipeline.proto`, `slm_pipeline.proto`, `lom_pipeline.proto`, `tdp_pipeline.proto`, `waam_pipeline.proto`, `file_transfer_pipeline.proto`, `custom_pipeline.proto`, `machine_pipeline.proto`, `coating_pipeline.proto`), with multi-language output support for C++/C#/Java/Python/PHP.
>
> The strings produced by `HsBaCustomResultFromProtoBytes` are `malloc`'d as well; release them with `HsBaFreeCustomPipelineResult()` (Custom has no separate ResultStrings helper).
>
> **Note for C++ callers**: `DllHsBaSlicer` already links a copy of `HsBaSlicerProto`. Do not link the generated `.pb.cc` into the same process as well, otherwise protobuf aborts at startup with a duplicate descriptor registration (`File already exists in database`). Pure C++ integrations should use the C structs directly, or go through the `LibHsBaSlicer` / `ModuleHsBaSlicer` layers; cross-language callers (C# / Python / Java, each with its own protobuf runtime) are unaffected, and example 4 of `samples/Custom/` shows the bytes-only approach by hand-encoding the wire format.

### Version Information

```c
char* HsBaGetVersionJson(void);   // free with HsBaFreeVersionString
char* HsBaGetVersionXml(void);
void  HsBaFreeVersionString(char* str);
```

### Lua Extension Function Registration

Register external Lua functions before running pipelines; they are automatically injected when each stage creates its Lua environment:

```c
typedef void (*HsBaLuaRegFn)(lua_State*);

void HsBaAdd2DFunction(HsBaLuaRegFn func);       // 2D (Support, Fill, SLA Output)
void HsBaAdd3DFunction(HsBaLuaRegFn func);       // 3D (Slice, Support)
void HsBaAddFileFunction(HsBaLuaRegFn func);     // File (SLS Output, SLA Output)
void HsBaAddEventCallback(const char* event_name, HsBaLuaRegFn func);  // Event callback
```

Example:

```c
#include "initialize.h"
#include "lua_register.h"
#include <lua.hpp>

static int my_custom_func(lua_State* L) {
    // custom implementation
    return 0;
}

static void register_my_functions(lua_State* L) {
    lua_register(L, "my_custom_func", my_custom_func);
}

int main(void) {
    initialize();
    HsBaAdd3DFunction(register_my_functions);  // Register for slice/support stages
    // ... run pipeline
    return 0;
}
```

### Lua Policy (with Preset Script Exemption)

A host whose scripts do not come from a trusted source (the REST server is the canonical one) can tighten the Lua environment at startup; a single-machine DLL consumer that never calls these functions keeps the previous behaviour, since the policy defaults to `HSBA_LUA_POLICY_NONE` = everything open. The policy is deliberately **not** a configuration field: it is absent from `HsBaCustomPipelineConfig_t`, no request body can influence it, and only the host process can set it.

```c
int         HsBaSetLuaPolicy(const char* policy, const char* preset_dirs);  /* 0 accepted, -1 unknown name */
void        HsBaAddLuaPresetDir(const char* dir);   /* append one trusted script directory */
void        HsBaAddLuaDeniedDir(const char* dir);   /* mark a directory as never trusted */
int         HsBaGetLuaPolicyFlags(void);            /* current flag bitmap */
const char* HsBaGetLuaPolicyName(void);             /* "open" / "standard" / "strict" / "custom" */
int         HsBaGetLuaPresetDirCount(void);         /* registered preset directories */
```

| Flag | Value | What it takes away from an untrusted script |
| --- | --- | --- |
| `HSBA_LUA_POLICY_STD` | 1 | `os`/`io`/`debug`/`package` stay closed; `load`/`loadfile`/`dofile` come from `base` and are nilled as well |
| `HSBA_LUA_POLICY_FS` | 2 | `HsBa.readFile`/`writeFile` confined to the directories registered for the run |
| `HSBA_LUA_POLICY_PACK` | 4 | The `AddFile`/`Save` of `Zipper`/`Bit7zZipper` confined to the same domain |
| `HSBA_LUA_POLICY_DB` | 8 | The SQLite/MySQL/PostgreSQL adapters and `ParamStore` are not registered |
| `HSBA_LUA_POLICY_DLL` | 16 | The runtime `DllLoader` is not registered (complements the compile-time `HSBA_NO_DLL_LOADER`) |

`policy` accepts `"open"`, `"standard"` (STD|FS|PACK, the REST default), `"strict"` (standard plus DB|DLL), or the decimal value of the bits above; NULL/"" leaves the bitmap untouched. `preset_dirs` is semicolon separated and **replaces** the list, NULL/"" keeps it — use `HsBaAddLuaPresetDir()` to append. On `-1` neither the policy nor the list changes, and callers should treat it as a configuration error rather than ignore it.

The policy only touches scripts whose origin cannot be trusted: a path inside a preset directory keeps full power, `pipeline_lua_source` is never trusted, and inline text shares one `lua_State` with the script path of the same run, so the weaker source decides. For the classification rules, the file-domain boundary and why this **is not a sandbox**, see [Lua policy in restapi/README.md](../restapi/README.md#lua-policy) and [The confined environment in lua_pipeline_api.md](../lua_pipeline_api.md#the-confined-environment).

> **Where the state lives**: the policy is stored in the binary image that creates `lua_State`. With the default `BUILD_SHARED_LIBS=ON` every Lua environment is built inside `LibHsBaSlicer.dll`, so this C ABI is a forwarding layer that writes into the `HsBa::Slicer::SetLuaPipelinePolicy()` bridges exported by `LibHsBaSlicer` (see the [LibHsBaSlicer module](../LibHsBaSlicer/README.md)); with `BUILD_SHARED_LIBS=OFF` the calls stay inside one image. Hosts need not care about the forwarding, but must set the policy in the same process **before** the first pipeline runs — a state that is already running does not pick up a new value.

```c
#include "initialize.h"
#include "lua_policy.h"

int main(void) {
    initialize();
    if (HsBaSetLuaPolicy("standard", "C:\\HsBa\\presets") != 0) { /* configuration error: stop */ }
    HsBaAddLuaDeniedDir("D:\\rest\\upload");   /* the upload pool is never a preset root */
    // ... run pipelines
    return 0;
}
```

### C++ Event Source Registration

Register C-style event callbacks for monitoring Zipper compression progress and database operation events (non-Lua, pure C callbacks):

```c
// Zipper event callback (progress percentage + stage description)
void HsBaAddZipperEventCallback(const char* event_name, void (*func)(double, const char*));

// Database event callback (key + value)
void HsBaAddDBEventCallback(const char* event_name, void (*func)(const char*, const char*));
```

Example:

```c
#include "initialize.h"
#include "event_source_register.h"

static void on_zip_progress(double percent, const char* stage) {
    // handle compression progress
}

static void on_db_event(const char* key, const char* value) {
    // handle database events
}

int main(void) {
    initialize();
    HsBaAddZipperEventCallback("zipper.on_progress", on_zip_progress);
    HsBaAddDBEventCallback("db.on_query", on_db_event);
    // ... run pipeline
    return 0;
}
```

### GUI Support Interfaces (Structured Progress / Layer Geometry / Job Cancellation)

Three headers aimed at graphical hosts. Full signatures, memory and threading contracts, and the
per-process-kind slot mapping are documented in **[GUI Support API](./gui_support_api.md)**; only the
entry points are listed here:

```c
/* progress_stage.h - classify progress text into a stable enum */
HsBaStage_t HsBaStageFromText(const char* stage);
const char* HsBaStageName(HsBaStage_t stage);   // snake_case identifiers such as "slicing.layer"
const char* HsBaStageLabel(HsBaStage_t stage);  // English display labels

/* job_control.h - genuinely non-blocking job handle */
HsBaJobHandle HsBaSubmitJob(HsBaPipelineKind kind, const void* config,
                            HsBaProgressCallbackEx on_progress, void* progress_user_data,
                            HsBaJobDoneCallback on_done, void* done_user_data);
int HsBaCancelJob(HsBaJobHandle job);
int HsBaWaitJob(HsBaJobHandle job, long long timeout_ms);
int HsBaJobGetProgress(HsBaJobHandle job, int* percent, HsBaStage_t* stage, char* text_out, int text_cap);
int HsBaJobCopyResult(HsBaJobHandle job, HsBaJobResultView_t* out);
void HsBaReleaseJob(HsBaJobHandle job);

/* geometry_export.h - per-layer geometry, readable once capture_geometry = 1 */
int HsBaGeometryLayerCount(long long geometry_id);
int HsBaGetLayerGeometry(long long geometry_id, int layer_index, HsBaLayerGeometry_t* out);
void HsBaFreeLayerGeometry(HsBaLayerGeometry_t* geom);
long long HsBaRetainGeometrySnapshot(long long geometry_id);
void HsBaReleaseGeometrySnapshot(long long geometry_id);
int HsBaGeometryPathPointCount(long long geometry_id);
int HsBaGetGeometryPath(long long geometry_id, HsBaGeometryPath_t* path);
void HsBaFreeGeometryPath(HsBaGeometryPath_t* path);
```

The config and result structs used by the sync/async entry points gained the trailing fields
`capture_geometry` / `cancel_flag` / `geometry_id` accordingly (**recompilation required**; these three
fields are not registered in the reflection table, so they never appear in config JSON / proto / the
parameter wide table).

## Callback & Threading Model

```c
typedef void (*HsBaProgressCallback)(int percent, const char* stage, void* user_data);
typedef void (*HsBaResultCallback)(HsBaFdmPipelineResult_t result, void* user_data);
```

- Progress and result callbacks fire on the **library's internal worker thread**, never on the caller's UI thread;
- Hosts (Qt/wxWidgets/Unity/UE) must marshal back to their UI/game thread before updating widgets;
- `stage` is a UTF-8 string valid only during the callback — copy it if you need to keep it; use `HsBaStageFromText(stage)` when you need stable semantics;
- The `config` pointer passed to async functions is read only during the call; it may be freed or reused after the call returns (the implementation deep-copies it, including all strings);
- **The legacy `HsBaRun*PipelineAsync` entries historically blocked the caller**: their coroutine executor joined before returning, so the calling thread was never freed. That behaviour is now fixed, and `HsBaSubmitJob` additionally offers handle-based, cancellable, pollable true async semantics. If your code relied on "Async actually blocks", switch to `HsBaWaitJob` or a result callback.

## Memory Management Rules

1. `HsBaCreateDefault*Config()` returns a **value-type** struct that needs no freeing; the caller guarantees the lifetime of memory referenced by its string fields;
2. `gcode_content` / `export_path` (`output_path` for WAAM) / `error_message` inside result structs are allocated by the library and **must** be released with the matching `HsBaFree*PipelineResult()`;
3. Version strings must be freed with `HsBaFreeVersionString()`;
4. Model handles (`void*` returned by `HsBaLoadModel` / `HsBaGetModel` / `HsBaBoolean*` / `HsBaThickSolidModel`) must be released with `HsBaReleaseModelHandle()`;
5. `pipeline_types.h` also provides DLL-independent inline initializers `HsBaFdmConfigDefault()` / `HsBaSlaConfigDefault()` / `HsBaSlsConfigDefault()` / `HsBaSlmConfigDefault()` / `HsBaLomConfigDefault()` / `HsBaTdpConfigDefault()` / `HsBaWaamConfigDefault()` / `HsBaFileTransferConfigDefault()` / `HsBaMachineConfigDefault()` / `HsBaCoatingConfigDefault()`, handy for header-only scenarios (e.g. mirroring structs for P/Invoke);
6. Proto deserialization (`*FromProtoBytes`) allocates string fields with `malloc`—release them with the matching `HsBaFree*ConfigStrings()` (for Custom results use `HsBaFreeCustomPipelineResult()`); `*ToProtoBytes` output buffers (`out_data`) must be `free`'d by the caller;
7. A submitted job handle (`HsBaJobHandle`) holds two references: the library reference is released automatically when the completion callback fires, and the caller **must** call `HsBaReleaseJob` once on its own reference; the three strings handed out by `HsBaJobCopyResult` are `malloc`-owned and released together via `HsBaFreeJobResultView()`;
8. `HsBaGetLayerGeometry` returns one single `malloc`'d block, so every ring/coordinate pointer inside refers to it: **never `free` them individually** — call `HsBaFreeLayerGeometry()` exactly once. Snapshots themselves are reclaimed by the pool under the `HSBA_GEOMETRY_POOL_MAX` cap (default 4); to keep a preview alive longer, manage it with paired `HsBaRetainGeometrySnapshot()` / `HsBaReleaseGeometrySnapshot()` calls.
9. `HsBaGetGeometryPath` follows the same contract: the polyline is one `malloc`'d block released by a single `HsBaFreeGeometryPath()` call, and the path lives in the same snapshot as the layers, so it shares their reference count, their pool cap and their reclamation. Reading it costs nothing when the run deposited no continuous line: `HsBaGeometryPathPointCount()` answers 0 and `HsBaGetGeometryPath()` returns 0 without touching the caller's struct beyond clearing it.

## Minimal Example (C/C++)

```c
#include "initialize.h"
#include "fdm_pipeline.h"

static void OnProgress(int percent, const char* stage, void* ud) { /* ... */ }

int main(void)
{
    initialize();

    HsBaFdmPipelineConfig_t cfg = HsBaCreateDefaultConfig();
    cfg.model_name  = "stanford_bunny";
    cfg.model_path  = "models/stanford_bunny.stl";
    cfg.output_path = "output/bunny.gcode";
    cfg.gcode_firmware = HSBA_GCODE_MARLIN;  // or: HSBA_GCODE_REPRAP, HSBA_GCODE_KLIPPER
    cfg.nozzle_temp = 210.0f;
    cfg.bed_temp    = 60.0f;

    HsBaFdmPipelineResult_t r = HsBaRunFdmPipeline(&cfg, OnProgress, NULL);
    if (r.success) { /* use r.gcode_content ... */ }
    HsBaFreePipelineResult(&r);
    return 0;
}
```

## Integration Guides

- **[Qt / wxWidgets Desktop Integration](./qt_wxwidgets_integration.md)** — CMake linking, worker threads, progress bars, signal-slot / CallAfter marshalling
- **[GUI Support API](./gui_support_api.md)** — structured progress stages, layer geometry snapshots, job handles and cancellation
- **[Unity / Unreal Engine Integration](./game_engine_integration.md)** — C# P/Invoke, UE ThirdParty module, Blueprint wrappers, per-platform packaging
- **[Subtractive Post-Processing Pipeline (MACHINE)](./machine_pipeline.md)** — stage sequence, tool-path geometry rules and the Lua post-process entry
- **[Coating Post-Processing Pipeline (COATING)](./coating_pipeline.md)** — zone table, gun-path geometry, mask images and the robot program

## Related Samples

- `samples/FDM/` — FDM sync/async, Lua custom support & infill full examples
- `samples/SLA/` — SLA pipeline with Lua custom floor/support/export examples
- `samples/SLS/` — SLS pipeline with Lua export example
- `samples/SLM/` — SLM metal powder-bed pipeline with Lua export example (basic / custom metal params / async)
- `samples/LOM/` — LOM laminated-object pipeline with Lua export example
- `samples/TDP/` — 3DP binder-jetting pipeline with Lua export example
- `samples/WAAM/` — WAAM arc-additive robot path export example
- `samples/Custom/` — Fully Lua-script-defined pipeline example (FDM / SLA / inline script / async / Protobuf bytes)
- `samples/CsgModel/` — Text CSG (OCCT DRAW) C ABI workflow: primitives, Tcl parameters, fuse/cut, handoff to the FDM pipeline and failure-reason probing
- `samples/Machine/` — Subtractive post-processing example: nominal-allowance tool path, strategy and axis choice, async, Lua-injected CAM codes
- `samples/Coating/` — Coating post-processing example: zone table, plating budget, robot brand, async and a custom export script
- `android/` — Android JNI sample project
- `ios/HsBaSlicerExample/` — iOS Swift bridging sample
