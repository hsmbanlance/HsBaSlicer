---
kind: error_handling
name: Exception-Based Error Handling with HsBa::Slicer RuntimeError Hierarchy
category: error_handling
scope:
    - '**'
source_files:
    - base/error.hpp
    - base/error.cpp
    - restapi/routes.cpp
    - restapi/job_manager.cpp
    - restapi/main.cpp
    - restapi/config_bridge.cpp
    - restapi/pipeline_executor.cpp
    - restapi/upload_store.cpp
    - 2D/FloatPolygons.cpp
    - 2D/ImageToPolygons.cpp
    - 2D/PolygonFill.cpp
---

## System Overview

HsBaSlicer uses **C++ exceptions** as its primary error propagation mechanism, built on a small custom hierarchy rooted at `std::runtime_error`. There is no `std::error_code`-based return-value convention for the slicing pipeline; instead, errors bubble up through call stacks and are caught at process boundaries (REST API routes and the job worker loop).

## Core Types — `base/error.hpp`

All custom error types live in namespace `HsBa::Slicer` and derive from `std::runtime_error`, inheriting `what()` and the standard constructors. The hierarchy is flat under `RuntimeError`:

- `RuntimeError` — base class for all application errors.
- `OutOfRangeError`, `InvalidArgumentError`, `IOError`, `NotImplementedError`, `NullValueError`, `NotSupportedError`, `NotFoundError`, `AlreadyExistsError`, `PermissionDeniedError`, `TimeoutError`, `InterruptedError`, `CancelledError`, `OutOfMemoryError` — semantic leaf types.

The header is self-contained (`#pragma once`, include guard); `base/error.cpp` exists only as a translation unit for the inline definitions.

## Where Errors Are Thrown

Errors are thrown throughout the engine layers using these types:

- `2D/FloatPolygons.cpp`, `2D/ImageToPolygons.cpp`, `2D/PolygonFill.cpp` — throw `RuntimeError` for Lua state creation failures, script load/exec failures, missing functions, and malformed Lua tables.
- `restapi/config_bridge.cpp` — throws `InvalidArgumentError` for null `TypeInfo` / null config, and `RuntimeError` for invalid JSON/XML bodies or unexpected reflection results.
- `restapi/pipeline_executor.cpp` — throws `InvalidArgumentError` for unsupported pipeline kinds and null configs, `RuntimeError` for proto parse/encode failures.
- `restapi/upload_store.cpp` — uses `std::error_code` via `std::filesystem` operations (not the custom hierarchy) for filesystem-level I/O.

## Catch Sites and Top-Level Boundaries

Two top-level catch sites convert exceptions into user-visible responses:

1. **REST route handlers** (`restapi/routes.cpp`) wrap config deserialization and model binding in `try { ... } catch (const std::exception& e)` blocks. They translate the exception message into an HTTP response via `ReplyError(res, 400, "invalid config body", e.what(), outfmt)`. Other routes use `ReplyError` directly for non-exceptional cases (e.g. 404 not found, 429 queue full, 503 storage failure). The `main.cpp` entry point catches `std::exception` when loading the server config and prints to stderr with exit code 1.

2. **Job worker loop** (`restapi/job_manager.cpp::Execute`) wraps the entire pipeline run in a single `try/catch(const std::exception&)` plus a `catch(...)` fallback that records `"unknown pipeline error"`. The captured message is stored in `job->thrown` and the job is marked terminal (failed), so the client can poll `/api/jobs/{id}` and read the error text without the worker thread crashing the process.

## Conventions Observed

- **Throw the specific subtype when the category is known** (`InvalidArgumentError` for bad arguments/kinds, `IOError`/`NotFoundError`/`AlreadyExistsError` for file-system semantics, `CancelledError` for cancellation). When the exact category is unknown, `RuntimeError` is used as a generic fallback.
- **Catch `std::exception` at boundaries**, not individual subtypes. Route handlers and the worker loop catch `std::exception` generically, which means any subclass of `std::runtime_error` (and therefore every custom type) is handled uniformly.
- **No `throw` inside hot inner loops without a surrounding try.** All throwing sites are in higher-level orchestration code (Lua adapter wrappers, config bridge, pipeline executor).
- **Cancellation is cooperative, not exceptional.** `JobManager::Cancel` sets an `std::atomic<bool>` flag; pipelines poll this flag at stage/layer checkpoints and transition to `Cancelled` state rather than throwing `CancelledError`.
- **Return values vs. exceptions are mixed by layer.** `JobManager::Status`, `Outcome`, `IsFinished`, `GeometryId`, `Exists`, `Remove`, `Cancel` return booleans or enum result codes (`RemoveResult`, `CancelResult`) for expected control flow, while genuine failures throw. This is consistent across the REST API's thin adapters over the C ABI.
- **`std::error_code` is reserved for low-level `std::filesystem` calls** (see `upload_store.cpp`), not for application-level error classification.

## Constraints Enforced by Structure

- Because every custom error derives from `std::runtime_error`, any `catch (const std::exception&)` block automatically handles them — there is no separate error-reporting path required for new error types.
- The `catch (...)` fallback in `JobManager::Execute` guarantees that even non-`std::exception` throws cannot escape the worker thread; the job is still recorded as failed with a safe default message.
- The REST API never re-throws: every handler either returns a `ReplyError` response or lets the exception be caught one level up, so HTTP responses always have a status code and a human-readable message.