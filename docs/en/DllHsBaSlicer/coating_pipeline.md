# Coating Post-Processing Pipeline (COATING)

COATING is the **non-subtractive** post-processing pipeline: the part either grows by the coat
thickness (plating) or stays untouched (paint, inkjet colouring). It emits a spray-robot program plus,
optionally, one raster mask per coating level. It shares the C ABI contract with MACHINE but removes no
material.

| Item | Value |
| --- | --- |
| Kind enum / wire name | `HSBA_PIPELINE_COATING` (= 10) / `coating` |
| Stage logic | `LibHsBaSlicer/Pipeline/coating_pipeline.{hpp,cpp}` → `HsBa::Slicer::Kernel::RunCoating` |
| Program / mask writers | `LibHsBaSlicer/Path/coating_export.{hpp,cpp}` → `SaveCoatingProgram`, `WriteCoatingMasks`, `WriteCoatingChannelMasks` |
| Colour carrier | `meshmodel/ColoredMesh.{hpp,cpp}` → `ColoredMesh` (an **extra class**: only COATING consumes it, so it stays out of `IModel` and out of the geometry pool) |
| C ABI header | `DllHsBaSlicer/coating_pipeline.h` |
| Config / result structs | `HsBaCoatingPipelineConfig_t` / `HsBaCoatingPipelineResult_t` |
| Deliverables | robot program text + mask directory (`<output name>_masks/layer_0000.png`, …); a coloured run adds one sub-directory per ink channel plus `channels.json` |

## 1. Stage sequence

```mermaid
graph LR
    Load["LoadModel<br/>read the part"] --> Zone["Zone<br/>height-bounded partition"]
    Zone --> Slice["Slicing<br/>levels at the spray pitch"]
    Slice --> Spray["Spray<br/>conformal helix passes"]
    Spray --> Export["Export<br/>robot program + masks"]
```

| Stage | Progress | Reported texts | What happens |
| --- | --- | --- | --- |
| LoadModel | 0 → 6 | `Loading model...` / `Model loaded` | `model_name` wins, otherwise `model_path` is loaded under the internal key `hsba_coating_part` |
| Zone | 10 → 14 | `Partitioning zones...` / `Zones partitioned` | `zones_json` is parsed into height bands; an empty table falls back to one zone named `all`; only a zone that names a colour makes the run read a `ColoredMesh` and resolve its channel |
| Slicing | 18 → 30 | `Slicing coating levels...`, per-level `Slicing coating levels`, `Slicing complete` | `ceil(height / spray_pitch)` levels at each band midpoint; levels run in parallel |
| Spray | 32 → 60 | `Generating spray path...` / `Spray path generated` | one continuous rising gun path per zone; each level becomes one turn resampled to `samples_per_turn` equidistant points |
| Export | 70 → 95 | `Exporting robot program...`, `Exporting mask images...`, `Masks exported` | the program is written first; a mask failure keeps the file on disk but still fails the run |

`HsBaStageFromText` classifies these as `zone.partition` and `spray.start`, with the per-level callback
landing on `slicing.layer` (see [GUI Support API](./gui_support_api.md)).

## 2. C ABI entries

```c
HsBaCoatingPipelineConfig_t HsBaCreateDefaultCoatingConfig(void);

HsBaCoatingPipelineResult_t HsBaRunCoatingPipeline(const HsBaCoatingPipelineConfig_t* config,
                                                   HsBaCoatingProgressCallback callback, void* user_data);

void HsBaRunCoatingPipelineAsync(const HsBaCoatingPipelineConfig_t* config,
                                 HsBaCoatingProgressCallback callback, void* user_data,
                                 HsBaCoatingResultCallback result_callback, void* result_user_data);

void HsBaFreeCoatingPipelineResult(HsBaCoatingPipelineResult_t* result);
```

The DLL-free inline initializer `HsBaCoatingConfigDefault()` lives in
`pipelinetypes/pipeline_types.h`; the handle-based, cancellable route is
`HsBaSubmitJob(HSBA_PIPELINE_COATING, ...)`.

`HsBaFreeCoatingPipelineResult` (which releases `output_path`, `error_message` and `mask_dir`)
applies to the value returned by `HsBaRunCoatingPipeline` only. The async completion callback
receives a borrowed snapshot that the job releases once the callback returns, so freeing it inside
the callback would be a double free; the callback only reads fields.

## 3. Configuration fields

| Field | Default | Notes |
| --- | --- | --- |
| `model_name` | NULL | part pool name; wins over `model_path` |
| `model_path` | NULL | part model file; also the REST multipart binding field |
| `mode` | `HSBA_COAT_PAINT` | PAINT (spray) / PLATING (contours grow by the thickness) / INKJET_MASK (colouring, forces masks) |
| `coat_thickness` | 0.02 | nominal coat thickness (mm); also the fallback for a zone without `offset` |
| `zones_json` | NULL | zone table as a JSON array; NULL / empty = one zone spanning the part |
| `color_source_path` | NULL | colour source; only **.obj (with its .mtl beside it)**, **.ply (face or vertex colours)** and, where the optional `cgltf` dependency is installed, **.glb/.gltf (material colour, or COLOR_0 vertices)** carry colour. Falls back to `model_path`, and is never opened unless some zone names a colour |
| `spray_pitch` | 4.0 | height spacing between neighbouring gun passes (mm), and the coating level height; ≤0 is treated as 4.0 |
| `spray_standoff` | 20.0 | nozzle distance from the coated surface (mm), added to the path offset; ≤0 sprays along the envelope |
| `spray_axis` | `HSBA_MACHINE_AXIS_Z` | gun approach axis Z / X / Y, reusing `HsBaMachineAxis_t` |
| `samples_per_turn` | 64 | resampling density per turn, floored at 3 |
| `robot_brand` | NULL | controller language `ABB` / `KUKA` / `FANUC` (case-insensitive); unknown spellings fall back to ABB |
| `output_path` | NULL | robot program path; NULL resolves to `<model_name or "coating">_coating.txt` |
| `export_mask_images` | 1 | 1 = write per-level masks next to the program; `mode = INKJET_MASK` forces them on |
| `export_lua_script` | NULL | **Lua export script file path**, must define `export_coating()` |
| `capture_geometry` | 0 | 1 = capture per-level contours, coated areas and the gun polyline |
| `cancel_flag` | NULL | address of a host-owned `std::atomic<bool>`; NULL = this run cannot be cancelled |

### Keys of `zones_json`

```json
[
  {"name": "base",  "offset": 0.05, "z_from": 0.0,  "z_to": 12.0},
  {"name": "gloss", "offset": 0.02, "z_from": 12.0, "z_to": 60.0, "color": "red"},
  {"name": "trim",  "offset": 0.02, "z_from": 40.0, "z_to": 60.0, "color": [0.1, 0.1, 0.9], "tolerance": 0.2}
]
```

| Key | Fallback | Notes |
| --- | --- | --- |
| `name` | empty | bookkeeping only, it takes no part in the geometry |
| `offset` | `coat_thickness` | per-zone thickness (mm); a negative value makes the entry be skipped |
| `z_from` | bbox bottom | band lower bound along the current `spray_axis` |
| `z_to` | bbox top | band upper bound; entries with `z_to <= z_from` are skipped |
| `color` | none | which ink this zone lays: a **material name** from the colour source (case-insensitive), or a colour literal `"#rrggbb"` / `"r, g, b"` / `[r, g, b]` (components ≤ 1 read as floats, otherwise as 0-255); a PLY source has no material names, see "Per-channel masks" below. Leaving it out keeps the zone purely geometric, exactly as before colours existed |
| `tolerance` | 0.05 | largest per-component distance a colour literal may drift from the palette entry it matched; ignored for material names |

A document that is not an array is an error, but **a single malformed entry is only skipped**: one typo
in a hand-edited table still coats the part. An entry carrying `color` is the exception — a colour that
cannot be resolved is reported instead of being dropped in silence.

## 4. Result fields

| Field | Meaning |
| --- | --- |
| `success` | 1 = success; failures and cancellations are both 0 |
| `total_layers` | coating level count `ceil(height / spray_pitch)`, independent of how many levels produced a pass |
| `output_path` | the written robot program (`malloc`-owned) |
| `error_message` | failure detail; cancellations start with `Cancelled: ` |
| `elapsed_seconds` | wall-clock duration |
| `zone_count` | zones that actually took effect (always ≥ 1) |
| `coat_volume` | coat volume budget (mm³): per level `(coated area − part area) × spray_pitch`, summed |
| `mask_dir` | mask directory; `NULL` when masks were not exported (or the export failed) |
| `color_channel_count` | ink-channel stacks written under `mask_dir`; 0 = the run carried no colour (also always 0 when masks are off) |
| `geometry_id` | layer-geometry snapshot id, 0 = not captured |

## 5. Gun-path geometry rules

1. **Envelope**: each part cross-section is offset outward by the zone `offset`; for PLATING the preview
   puts that envelope into `outlines`, other modes put the part there and the coated area into `fills`.
2. **Nozzle track**: the coated contour is offset again by `spray_standoff` and the **largest-area** loop
   becomes that level's silhouette; inner holes are not sprayed separately.
3. **Continuous helix**: each turn is resampled to `samples_per_turn` equal-arc-length points whose height
   ramps linearly towards the next level, so consecutive levels join into one unbroken helix instead of a
   stack of isolated rings; the topmost level stays flat because there is nothing above to rise to.
4. **Speed tiers**: every pass opens with a `MoveJ` at `travel_velocity` (100) to reach its start, then
   point-by-point `MoveL` at `spray_velocity` (30); a segment shorter than two points is dropped rather
   than emitted as a jump.
5. **Frame**: with a non-Z `spray_axis` the planning happens on the rotated copy `hsba_coating_work` and
   the paths are mapped back with the inverse rotation before export, so the caller's model never moves.

## 6. Mask images

When `export_mask_images = 1` or `mode = HSBA_COAT_INKJET_MASK`, a directory named
`<program name without extension>_masks` is created next to the program and filled with
`layer_%04d.png` (the index is the level number, so heights stay alignable). A pixel covers 0.2 mm, one
side is capped at 8192 pixels, and the raster is white where the zone must be coloured and black where
it must not. A level with no zone geometry is skipped and the export continues; only a real render or
write failure aborts, naming the level index and its z in `error_message`.

### Per-channel masks

When a zone names a colour, the same `_masks` directory additionally gets **one sub-directory per ink
channel that was actually used**, holding the very same `layer_%04d.png` rule, plus a `channels.json`
manifest:

```
coat_masks/
├─ layer_0000.png …      # the total ink area of all zones (identical to a colourless run)
├─ ch00-red/layer_0000.png …
├─ ch01-blue/layer_0003.png …
└─ channels.json          # {"channels": [{"name", "dir", "rgb", "levels", "images"}…]}
```

A directory is `ch<two-digit index>-<sanitized channel name>` (letters, digits, `_`, `-` and non-ASCII
bytes survive, truncated at 48 bytes; a name with nothing usable left degrades to `ch<two-digit index>`).
Channel order follows the first zone that uses it, i.e. the order of the zone table.

With an **OBJ** source the channel name is the material name, so `red` yields `ch00-red`. A **PLY** has
no materials: each face colour becomes a channel named after itself in hex (`#ff0000`, hence
`ch00-ff0000`), in order of first appearance in the file. A zone selecting a PLY channel therefore has to
write that hex literal (or an `r, g, b` triplet) in `color` — a bare colour *word* is not a palette entry
there. Author PLY colour sources with **triangles, not quads**: the reader triangulates a polygonal face
while the colour table keeps one row per declared face, so a quad would pair its triangles with the wrong
ink.

A **glTF** source (`.glb`, or `.gltf` with the `.bin`/data-URI buffer it points at) is an authored model
again: the channel name is the **material name** and the channel colour is its `baseColorFactor`. A
primitive without a material but with `COLOR_0` vertices follows the PLY rule instead (the face takes the
average of its three corner colours, named after that colour in hex). glTF stores +Y as up, so the reader
rotates the source into the slicer's z-up space — the same part exported from the same scene lands at the
same heights whether it arrives as `.obj` or `.glb`. Non-triangle primitives (points, lines) contribute no
ink and are skipped. This reader is optional: in a build configured without `cgltf`, `.glb/.gltf` is
refused up front by the same error as `.stl`.

How much of a level a channel inks follows two rules, with the slab being `[z − pitch/2, z + pitch/2)`:

1. the colour has a **horizontal painted face** in the slab → the ink is the intersection of its
   projected coverage, that level's part cross-section and the zone's own contour;
2. the colour only **stands there as a vertical wall** (exactly the surface the gun paints) → the
   projection has no area, so the whole cross-section counts as that channel;
3. neither → that level produces no image for that channel and consumes no file index.

A single-head driver keeps reading the parent directory: with no `color` in `zones_json` the program
text and the parent image set are byte-for-byte what they were before colours existed, and
`color_channel_count` is 0. With `export_mask_images = 0` no channel directory and no `channels.json`
is written at all.

## 7. Lua export entry

`export_lua_script` is a **file path** (the SLA / SLS / LOM export convention, unlike MACHINE's inline
text). The executor is `RobotPath::Save(out, script_file, "export_coating")`, so the globals follow the
robot-path shape: `funcName` (always `"export_coating"`) and `points` (each entry carrying `end` /
`middle` / `velocity` / `type`, where `type` is `MoveJ` / `MoveL` / `MoveC`); there is no `startPoint`.
Running the chunk does not call your function for you, so the file has to close the loop itself:

```lua
function export_coating()
    local out = {"! PROJECTION= Spraying program"}
    for _, g in ipairs(points) do
        local p = g["end"]
        out[#out + 1] = string.format("%s {%.3f,%.3f,%.3f} V=%.0f", g.type, p.x, p.y, p.z, g.velocity)
    end
    return table.concat(out, "\n")
end

return export_coating()
```

A string returned by the chunk wins, otherwise the global `result` is read. The coating side keeps no
guard against empty text: a script that forgets to call itself still writes an empty program (MACHINE
reports an error and leaves no file), so validate the returned length yourself.

The wider operator list and stage-script conventions are in the [pipeline Lua API](../lua_pipeline_api.md).

## 8. Error messages

| Situation | `error_message` |
| --- | --- |
| neither a `model_name` hit nor a `model_path` | `Pipeline error: COATING needs a part: give model_name (model pool) or model_path (file)` |
| model has no height | `Pipeline error: COATING needs a model with height` |
| `zones_json` is not an array | `Pipeline error: zones_json must be a JSON array of zone objects` |
| every zone misses the part | `Pipeline error: no spray pass could be built: the zones cover no cross-section of the part` |
| a zone names a colour but no colour path is set | `Pipeline error: COATING zones name a colour but no colour source is set: give color_source_path (or model_path)` |
| the colour source cannot carry colour (.stl, .3mf, …) | `Pipeline error: the colour source must be a .obj with its .mtl library, a coloured .ply or a coloured .glb/.gltf: <path>` (the `.glb/.gltf` entry is dropped from the text in a build without cgltf, matching what is actually accepted) |
| the colour source is unreadable / colourless | `Pipeline error: failed to read the colour source: <path>` / `…: the colour source carries no colours: <path>` |
| a zone asks for a colour the source lacks | `Pipeline error: zone "<name>" asks for colour "<colour>" which the colour source does not contain` |
| the channel masks could not be written | `Pipeline error: failed to write the colour channel masks: <detail>` |
| the program could not be written | `Pipeline error: failed to write the spray program: <detail>` |
| the masks could not be written | `Pipeline error: failed to write the zone masks: <detail>` (the program stays on disk and `output_path` stays valid) |
| cancel flag raised | `Cancelled: pipeline cancelled` |

## 9. REST and the web console

Submit with `POST /api/jobs/coating` (a `multipart/form-data` upload lands in `model_path`); a coating
submit may carry a second part named `color`, stored beside the model under the same job and bound to
`color_source_path` — every other kind answers 400 for a `color` part.
`GET /api/pipelines/coating/default-config` returns the reflected field table with defaults. The program
is served as text and the console appends `.txt` to the saved name for the `coating` kind. The mask
directory (channel sub-directories included) sits next to the job output and has to be fetched through
`mask_dir` — REST does not archive it. The console enables the optional colour-file input only for the
`coating` kind. With `?geometry=1`, `/api/jobs/{id}/geometry/path` returns the gun polyline.

## 10. Tests and samples

```
tests/GuiApi/coating_pipeline_test.cpp -> gui_coating_pipeline_test
    default_config_carries_the_documented_budget / a_run_without_any_input_reports_why
    paint_mode_writes_a_program_and_one_mask_per_level / masks_are_opt_out
    robot_brand_selects_the_language / plating_mode_budgets_more_for_a_thicker_coat
    zone_table_entries_are_filtered_or_rejected / export_script_overrides_the_program_text
    cancel_flag_stops_the_run_before_it_writes / a_side_axis_still_coats_the_whole_part
    repeated_runs_write_the_same_package / coloured_zones_write_a_mask_stack_per_channel
    a_colour_the_source_lacks_is_reported / a_colour_zone_needs_a_colour_carrying_source
    colour_source_path_overrides_the_model_path / a_glb_colour_source_drives_the_same_channels
    colour_without_masks_writes_no_channel_dirs
    async_entry_delivers_a_borrowed_result
gui_coating_pipeline_test_single_thread -> same binary, HSBA_PIPELINE_THREADS=1 (thread parity)
tests/Models/colored_mesh_test.cpp       -> colored_mesh_test: OBJ+MTL / PLY / glTF colour parsing, channel lookup, slab coverage,
    transforms (the .glb/.gltf cases compile out when the build has no cgltf; the format-rejection case then asserts the opposite)
tests/RestApi/config_roundtrip_test.cpp -> JSON / proto round-trip including zones_json and color_source_path
tests/RestApi/upload_store_test.cpp     -> BindUploadedModel writes model_path, BindUploadedColorSource writes color_source_path, one job holding two files
tests/ParamStore/param_store_test.cpp   -> hsba_param_coating saves and loads 14 columns (long zones_json, color_source_path)
webui/test/server.test.js               -> offers the colour file only to the pipeline that reads one (the console gates the
    second upload on the kind), attaches a colour file to the coating submission and to no other (a real fake-DOM submission
    carries model + colour parts, and an orphan colour file is logged as not sent rather than silently dropped)
webui/test/e2e.test.js                  -> paints a coating run from an uploaded colour source: splits the ink by channel
    from a second uploaded file (box.stl + a coloured box.ply -> ch00-ff0000 / ch01-0000ff, one PNG per level each, plus
    channels.json), paints the same bands from an uploaded box.glb (materials red/blue -> ch00-red / ch01-blue, bytes checked
    against the container the test built) and refuses the same zones when no colour file came along; rejects a colour part for a
    pipeline kind that declares no colour field (fdm + colour part -> 400, both uploads removed again)
samples/Coating/                        -> paint / zones + plating / inkjet masks / custom export script / async (five examples)
```

## Integration guides

- **[DllHsBaSlicer module overview](./README.md)** — every pipeline entry and config field
- **[GUI Support API](./gui_support_api.md)** — stage classification table, job handles, layer geometry
- **[Subtractive post-processing pipeline (MACHINE)](./machine_pipeline.md)** — the scan-driven, cutting twin

---

[中文版本](../../zh/DllHsBaSlicer/coating_pipeline.md)
