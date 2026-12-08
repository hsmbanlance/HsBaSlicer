# Subtractive Post-Processing Pipeline (MACHINE)

MACHINE is the **subtractive** post-processing pipeline: it scans a printed part, compares the
measurement against the target CAD, and emits a 2.5D tool path that cuts or grinds the difference
away. It produces no layer images and extrudes nothing, so it shares the C ABI contract of the
additive pipelines while owning a completely separate stage sequence.

| Item | Value |
| --- | --- |
| Kind enum / wire name | `HSBA_PIPELINE_MACHINE` (= 9) / `machine` |
| Stage logic | `LibHsBaSlicer/Pipeline/machine_pipeline.{hpp,cpp}` → `HsBa::Slicer::Kernel::RunMachine` |
| Tool-path writer | `LibHsBaSlicer/Path/machine_export.{hpp,cpp}` → `SaveMachinePath` |
| C ABI header | `DllHsBaSlicer/machine_pipeline.h` |
| Config / result structs | `HsBaMachinePipelineConfig_t` / `HsBaMachinePipelineResult_t` |
| Deliverable | one text tool-path file (`.nc` / `.gcode` / `.tap`); no zip archive |

## 1. Stage sequence

```mermaid
graph LR
    Load["LoadModel<br/>read the target CAD"] --> Align["Align<br/>centroid registration + axis rotation"]
    Align --> Remesh["Remesh<br/>rebuild the cloud as a mesh"]
    Remesh --> Stock["Stock<br/>derive the removal band"]
    Stock --> Toolpath["Toolpath<br/>per-level ring / zigzag passes"]
    Toolpath --> Write["WriteFile<br/>G-code plus Lua post-processor"]
```

| Stage | Progress | Reported texts | What happens |
| --- | --- | --- | --- |
| LoadModel | 0 → 5 | `Loading model...` / `Model loaded` | `model_name` wins when the pool holds it, otherwise `model_path` is loaded under the internal key `hsba_machine_target` |
| Align | 8 → 22 | `Aligning scan...` / `Scan aligned` | outlier filtering first (copy `hsba_machine_scan_f`), then the CAD is rotated onto +Z and shifted onto the cloud centroid |
| Remesh | 14 | `Remeshing scan...` | `PointCloudToMesh` rebuilds `hsba_machine_stock` at `voxel_size`; a build without a point-cloud backend fails here |
| Stock | 23 → 24 | `Computing machining stock...` / `Machining stock computed` | slice topologies are built and the level count is fixed at `ceil(height / layer_height)` |
| Toolpath | 25 → 78 | `Generating tool path...`, per-level `Generating tool path`, `Tool path generated` | levels run in parallel and each writes its own slot, which is why a single-thread and a multi-thread run produce the same file |
| WriteFile | 85 → 100 | `Writing G-code file...` / `Pipeline complete` | the plan is mapped back into the part frame and handed to `SaveMachinePath` |

`HsBaStageFromText` classifies these texts as `scan.align`, `scan.remesh`, `stock.compute` and
`toolpath.start` (see [GUI Support API](./gui_support_api.md)).

## 2. C ABI entries

```c
HsBaMachinePipelineConfig_t HsBaCreateDefaultMachineConfig(void);

HsBaMachinePipelineResult_t HsBaRunMachinePipeline(const HsBaMachinePipelineConfig_t* config,
                                                   HsBaMachineProgressCallback callback, void* user_data);

void HsBaRunMachinePipelineAsync(const HsBaMachinePipelineConfig_t* config,
                                 HsBaMachineProgressCallback callback, void* user_data,
                                 HsBaMachineResultCallback result_callback, void* result_user_data);

void HsBaFreeMachinePipelineResult(HsBaMachinePipelineResult_t* result);
```

`pipelinetypes/pipeline_types.h` additionally carries the DLL-free inline initializer
`HsBaMachineConfigDefault()`. All three entries are also reachable through the handle-based,
cancellable path `HsBaSubmitJob(HSBA_PIPELINE_MACHINE, ...)`.

`HsBaFreeMachinePipelineResult` applies to the value returned by `HsBaRunMachinePipeline` only. The
async completion callback receives a borrowed snapshot that the job releases once the callback
returns, so freeing it inside the callback would be a double free; the callback only reads fields.

## 3. Configuration fields

| Field | Default | Notes |
| --- | --- | --- |
| `model_name` | NULL | target (finished-part) pool name; wins over `model_path` |
| `model_path` | NULL | target model file; also the REST multipart binding field |
| `scan_name` | NULL | measured cloud pool name, must already be published via `HsBaPublishModel` |
| `scan_path` | NULL | measured cloud file (XYZ / VDB / PLY), loaded when `scan_name` misses |
| `stock_allowance` | 0.2 | surface left untouched after machining (mm); 0 = stop exactly at the CAD profile |
| `layer_height` | 0.3 | depth of cut per machining level (mm); grinding is uniform, there is no first-level case |
| `cutter_diameter` | 6.0 | cutter / grinding tool diameter (mm), must be positive |
| `stepover` | 2.0 | radial pass spacing (mm); clamped to `min(stepover, tool radius)` and never below 0.001 |
| `strategy` | `HSBA_MACHINE_RING` | RING = inward contour offsets (`OffsetFill`, round joins); ZIGZAG = 45° recip passes (`ZigzagFill`) |
| `axis` | `HSBA_MACHINE_AXIS_Z` | leveling axis Z / X / Y; a non-Z axis rotates a private copy instead of adding slicing planes |
| `voxel_size` | 0.0 | reconstruction voxel edge (mm); 0 = estimate from the bounding box |
| `outlier_k` | 0 | statistical outlier neighbour count; 0 = keep every point |
| `output_path` | NULL | tool-path file; NULL resolves to `<model_name or "machine">_machine.nc` |
| `post_process_lua_script` | NULL | **inline Lua source text** (not a file path) injecting CAM words such as M3 / M5 / M6 / G43 |
| `capture_geometry` | 0 | 1 = capture per-level contours, removal bands and cutter centres, see `geometry_id` |
| `cancel_flag` | NULL | address of a host-owned `std::atomic<bool>`; NULL = this run cannot be cancelled |

> `struct_size`, `capture_geometry` and `cancel_flag` are ABI guard fields and are **not registered in
> the reflection table**, so they never appear in the config JSON, the proto messages or the wide
> parameter tables.

## 4. Result fields

| Field | Meaning |
| --- | --- |
| `success` | 1 = success; failures and cancellations are both 0, told apart by the `error_message` prefix |
| `total_layers` | machining levels actually written; 0 when the measurement says nothing has to come off |
| `output_path` | the written tool path (`malloc`-owned, released by `HsBaFreeMachinePipelineResult`) |
| `error_message` | failure detail; cancellations start with `Cancelled: ` |
| `elapsed_seconds` | wall-clock duration of the whole run |
| `scan_point_count` | points that took part after filtering; 0 without a scan |
| `removed_volume` | planned removal volume (mm³), the per-level band areas summed times `layer_height` |
| `geometry_id` | layer-geometry snapshot id, 0 = not captured |

## 5. Tool-path geometry rules

1. **Removal band**: the target contour is first offset outward by `stock_allowance` to get the
   surface the tool must stop at; the band is `measured cross-section − keep`. When nothing was
   measured, or the measurement is already inside tolerance, the plan falls back to `keep − CAD
   section`, i.e. it only takes off the nominal allowance.
2. **Cutter centres**: the band is offset inward by one tool radius; a band too thin to offset keeps
   its own outline rather than cutting into the finished surface.
3. **Whole-level tiling**: every loop of a level is tiled as one set, and islands are never tiled on
   their own — doing so would refill the interior the band was carved out of, and the program would
   grind into the part.
4. **Motion order**: each level traverses at `G0` in the clearance plane, plunges onto the pass
   start, then feeds at `G1`; the entry move uses `plunge_feed` and in-material moves use
   `cut_feed`. Clearance is the highest level plus `rapid_height` (`max(1.0, 2 × layer_height)`), and
   the tool lifts before each level change.
5. **Motion words only**: `G21 / G90 / G17`, `G0`, `G1` and `F`. Spindle, coolant and tool changes are
   machine semantics and belong to the post-processor; `extrusion` is always 0.

## 6. Lua post-processor entry

`post_process_lua_script` is **script source text**, executed by `PointsPath::ToString` inside
`SaveMachinePath`:

```lua
-- global points: each entry carries type / p1 / center / velocity / extrusion
-- global startPoint: the entry point; units: the unit string
local out = {}
for _, g in ipairs(points) do
    if g.type == "G1" then out[#out + 1] = string.format("G1 X%.3f Y%.3f Z%.3f F%d", g.p1.x, g.p1.y, g.p1.z, g.velocity) end
end
return "M3 S12000\n" .. table.concat(out, "\n") .. "\nM5\n"   -- or assign the global result
```

A script that neither returns a string nor sets `result` does **not** produce an empty machine file:
the run fails with `failed to write the tool path: the post-process Lua script returned no program
text ...`.

## 7. Platform gating and error messages

With `HSBA_COPL=OFF` or without OpenVDB, config serialization, REST listing and submission still work;
only an actual scan hits the missing backend:

| Situation | `error_message` |
| --- | --- |
| neither a `model_name` hit nor a `model_path` | `Pipeline error: MACHINE needs a target: give model_name (model pool) or model_path (file)` |
| a scan was given but the build has no point-cloud backend | `Pipeline error: MACHINE was given a scan but this build has no point cloud backend` |
| model has no height or `layer_height <= 0` | `Pipeline error: MACHINE needs a model with height and a positive layer_height` |
| `cutter_diameter <= 0` | `Pipeline error: MACHINE needs a positive cutter_diameter` |
| the tool path could not be written | `Pipeline error: failed to write the tool path: <detail>` |
| cancel flag raised | `Cancelled: pipeline cancelled` |

## 8. Precision contract

Every length field is a `float`, matching the millimetre-float convention across `IModel`. Allowances
and depths of cut are meant to be used at the 0.05 mm level; **the library does not promise finer
accuracy**, and micron-level fit grinding stays on the machine tool with offsets. Compare two
`stock_allowance` results with a floating-point tolerance rather than bitwise equality.

## 9. REST and the web console

Submit with `POST /api/jobs/machine` (a JSON body, or `multipart/form-data` whose uploaded file is
written into `model_path`). `GET /api/pipelines` lists `machine` and
`GET /api/pipelines/machine/default-config` returns the reflected field table with defaults. The
result endpoint takes the file branch and the console appends `.nc` to the saved name for the
`machine` kind; with `?geometry=1`, `/api/jobs/{id}/geometry` and `/api/jobs/{id}/geometry/path`
expose the removal bands and the cutter-centre polyline.

## 10. Tests and samples

```
tests/GuiApi/machine_pipeline_test.cpp -> gui_machine_pipeline_test
    default_config_carries_the_documented_budget / a_run_without_any_input_reports_why
    plans_the_nominal_band_when_no_scan_is_given / zigzag_strategy_writes_a_different_program
    post_process_script_rewrites_the_program / cancel_flag_stops_the_plan_before_it_writes
    captured_snapshot_describes_every_level / a_deeper_cut_than_the_part_is_rejected
    a_scan_without_a_backend_says_so / repeated_runs_write_the_same_program
    entries_that_cannot_be_served_refuse_by_name
    async_entry_delivers_a_borrowed_result
gui_machine_pipeline_test_single_thread -> same binary, HSBA_PIPELINE_THREADS=1 (thread parity)
tests/RestApi/config_roundtrip_test.cpp -> JSON / proto round-trip of fields and enum spellings
tests/RestApi/upload_store_test.cpp     -> BindUploadedModel writes model_path for machine
tests/ParamStore/param_store_test.cpp   -> hsba_param_machine saves and loads 14 columns
samples/Machine/                        -> basic / custom parameters / async / Lua injection
```

## Integration guides

- **[DllHsBaSlicer module overview](./README.md)** — every pipeline entry and config field
- **[GUI Support API](./gui_support_api.md)** — stage classification table, job handles, layer geometry
- **[Coating post-processing pipeline (COATING)](./coating_pipeline.md)** — the non-subtractive twin

---

[中文版本](../../zh/DllHsBaSlicer/machine_pipeline.md)
