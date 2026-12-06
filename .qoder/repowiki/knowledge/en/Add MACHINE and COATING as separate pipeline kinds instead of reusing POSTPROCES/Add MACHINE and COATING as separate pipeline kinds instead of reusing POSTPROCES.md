---
kind: design
name: Add MACHINE and COATING as separate pipeline kinds instead of reusing POSTPROCESS
source: session
category: adr
---

# Add MACHINE and COATING as separate pipeline kinds instead of reusing POSTPROCESS

_Source: coding plans from commit period a3d91ca → abc7a79 — records intent at planning time; the implementation may lag or differ._

**Status:** accepted

## Context
The project needs two new post-processing workflows — subtractive machining (MACHINE) and coating/plating (COATING) — that share the same REST/serialization/job-control plumbing but have fundamentally different inputs, stages, and outputs. Reusing the existing single `POSTPROCESS` kind would force a shared config struct and risk polluting the parameter table schema.

## Decision drivers
- schema isolation per kind via `Utils::GetTypeInfo<CFG>()`
- no ABI breakage to existing clients
- follows established LOM / FILE_TRANSFER / waam_export templates

## Considered options
- **Reuse existing POSTPROCESS kind with discriminated fields** _(rejected)_ — pros: less wiring across job_control, param_store, proto, convert; cons: mixes unrelated configs in one TypeInfo; breaks `GetTypeInfo<CFG>()` uniqueness contract; forces broad switch sprawl
- **Append HSBA_PIPELINE_MACHINE=9 and HSBA_PIPELINE_COATING=10 at tail of `HsBaPipelineKind`, with KIND_COUNT updated** — pros: preserves wire layout for `KindTable()` index-based dispatch; keeps `static_assert` guards intact; each kind gets its own `HsBa*PipelineConfig_t`; cons: requires touching every switch/map in DllHsBaSlicer (job_control, param_store_pipeline, config_json_pipeline, pipeline_convert, progress_stage)

## Decision
Tail-append two new `HsBaPipelineKind` values (`HSBA_PIPELINE_MACHINE = 9`, `HSBA_PIPELINE_COATING = 10`) and give each its own C ABI config/result struct plus dedicated Kernel entry points in `LibHsBaSlicer`; `DllHsBaSlicer` only marshals.

## Consequences
Every place that switches on kind or maps it must be extended: `job_control.cpp` run-dispatch/deep-copy/result-build, `param_store_pipeline.cpp` and `config_json_pipeline.cpp` `ToLibKind()`, `pipeline_convert.{h,cpp}` (8 functions per kind), `progress_stage.cpp` text table, both `CMakeLists.txt` library blocks, and root `install(FILES)`. A missing entry silently zero-initializes `KindTable()` entries and crashes at runtime — tests cover this via `static_assert(HSBA_PIPELINE_* == N)` plus round-trip checks.