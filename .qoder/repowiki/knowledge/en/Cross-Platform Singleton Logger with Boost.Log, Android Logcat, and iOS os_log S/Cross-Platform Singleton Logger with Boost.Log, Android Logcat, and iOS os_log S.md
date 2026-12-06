---
kind: logging_system
name: Cross-Platform Singleton Logger with Boost.Log, Android Logcat, and iOS os_log Sinks
category: logging_system
scope:
    - '**'
source_files:
    - logger/logger.hpp
    - logger/logger.cpp
    - logger/CMakeLists.txt
    - utils/logcfg.ini
---

## What system/approach is used

HsBaSlicer ships a **homegrown, cross-platform singleton logger** in the `logger/` module (`HsBa::Slicer::Log::LoggerSingletone`). It is a thin wrapper that:

- On **desktop / Linux / macOS (non-iOS)**: delegates to **Boost.Log** (`boost/log/trivial.hpp`, `text_file_backend`, `console`) via `BOOST_LOG_TRIVIAL(trace|debug|info|warning|error|fatal)`.
- On **Android**: forwards to the NDK `__android_log_print` API with priorities `VERBOSE/DEBUG/INFO/WARN/ERROR/FATAL`.
- On **iOS**: forwards to the Foundation `os_log` / `os_log_with_type` API with types `OS_LOG_TYPE_DEBUG/INFO/DEFAULT/ERROR/FAULT`.

The library is built as either `HsBaSlicerLog` STATIC or SHARED depending on `BUILD_SHARED_LIBS`, and links `HsBaSlicerBase` + `HsBaSlicerFileOperator` plus platform-specific dependencies (`Boost::log_setup`, `Boost::log`, `log`).

## Key files and packages

- `logger/logger.hpp` — public API: `LoggerSingletone` class, static `GetInstance()` / `CreateInstance()`, levelled methods `LogDebug/LogInfo/LogWarning/LogError`, raw `Log(message, log_lv, location)`, and fluent user-defined literals `_log_debug/_log_info/_log_warning/_log_error` returning a `LogState` object whose destructor invokes the sink.
- `logger/logger.cpp` — implementation: configuration loading from `logcfg.ini`, per-platform sink selection, source-location formatting, and the dispatch switch over integer log levels 0–5.
- `logger/CMakeLists.txt` — target wiring for desktop/Android/iOS variants.
- `utils/logcfg.ini` — default configuration file consumed by the constructor.
- `docs/en/logger/` and `docs/zh/logger/` — Doxygen documentation for the logger module.

## Architecture and conventions

### Level model
Log levels are plain integers:

| Level | Meaning | Desktop sink | Android priority | iOS type |
|-------|---------|--------------|------------------|----------|
| 0 | trace | `trace` | `ANDROID_LOG_VERBOSE` | `OS_LOG_TYPE_DEBUG` |
| 1 | debug | `debug` | `ANDROID_LOG_DEBUG` | `OS_LOG_TYPE_DEBUG` |
| 2 | info | `info` | `ANDROID_LOG_INFO` | `OS_LOG_TYPE_INFO` |
| 3 | warning | `warning` | `ANDROID_LOG_WARN` | `OS_LOG_TYPE_DEFAULT` |
| 4 | error | `error` | `ANDROID_LOG_ERROR` | `OS_LOG_TYPE_ERROR` |
| 5 | fatal | `fatal` | `ANDROID_LOG_FATAL` | `OS_LOG_TYPE_FAULT` |

Any other value falls through to `debug` in `_DEBUG` builds and `warning` otherwise.

### Configuration
On construction, the logger reads `<current_path>/logcfg.ini` via `Config::from_ini` (from `fileoperator/rw_ptree.hpp`). Keys read:

- `[log]` section: `log_level` (release), `log_level_debug` (debug build), `use_log_file`, `log_file` (relative path appended to current directory).
- `[log_format]` section: `log_datatime_format` (default `%Y-%m-%d %H:%M:%S`).

If the file does not exist or any key lookup throws `ptree_bad_path`, defaults apply: `log_path_ = <current_path>/log/log.txt`, `use_log_file_ = false`, `log_datatime_format_ = "%Y-%m-%d %H:%M:%S"`. Release builds default to level 3 (warning); debug builds default to level 1 (debug).

### Sink behavior
- **Desktop non-iOS**: both a console sink and an optional file sink are registered. The file sink uses `rotation_size = 50 MB` (`SIZE_50MB`) and time-based rotation at midnight; open mode is append. A global attribute `TimeStamp` is added using `local_clock()`. The core filter is set to `severity >= log_level_`.
- **Android**: no Boost.Log sinks are configured; instead the constructor emits a single `__android_log_print(ANDROID_LOG_WARN, ...)` warning stating it is using the kernel log. All subsequent calls go straight to `__android_log_print`.
- **iOS**: no Boost.Log sinks; the constructor creates `os_log_create("HsBaSlicer", "Log")` and all calls go through `os_log_with_type`.

### Source location enrichment
Every log call captures `std::source_location::current()` (C++20). The helper `GetSourceLocation` formats it as `[filename:line] function_name: ` and prefixes every message. This is emitted before the user message on all platforms.

### Thread safety
`LoggerSingletone` holds a static `std::shared_mutex mutex_` and a `std::once_flag instance_flag_`. `GetInstance()` uses `std::call_once` to lazily create the shared instance. `UseLogFile()` acquires a `std::shared_lock` before reading state. The `mutex_` member exists but is only used by `UseLogFile()`; the actual logging paths do not lock around each individual write.

### Fluent literal syntax
Callers can use either the static methods or the fluent literals:

```cpp
// Static method form
HsBa::Slicer::Log::LoggerSingletone::LogInfo("initializing");

// Fluent literal form
"initialization completed"_log_info();   // requires #include "logger.hpp"
```

The literals live in the inline namespace `HsBa::Slicer::Log::LogLiterals` and return a `LogState` whose `operator()` performs the actual log.

### Usage sites
The primary consumer observed is `HsBaSlicer/HsBaSlicer.cpp`, which calls `GetInstance()`, `UseLogFile()`, `LogInfo(...)`, and the `_log_info()` / `_log_warning()` literals during initialization.

## Conventions and constraints

- **Levels are integers 0–5**, not enums. Callers must pass one of these values when calling `Log(...)` directly; the four named helpers map fixed values (1=debug, 2=info, 3=warning, 4=error).
- **Configuration file name and location are fixed**: `<current_path>/logcfg.ini`, with keys exactly as listed above. Missing keys fall back to defaults rather than failing the application.
- **Default log file path** is `<current_path>/log/log.txt`; the `log_file` key is treated as a relative suffix appended to the current directory.
- **Release builds default to warning level (3)**, debug builds default to debug level (1). This is enforced in the constructor's `#if _DEBUG` branches.
- **Android and iOS bypass Boost.Log entirely** — on those targets the file/console sinks are never configured, and `UseLogFile()` returns `true` unconditionally.
- **Source location is always captured** via `std::source_location::current()`; there is no way to log without it.
- **The logger is a singleton** accessed through `GetInstance()` / `CreateInstance()`; direct construction is gated behind a private `Private` tag struct.
- **Export macro**: symbols are exported via `HSBA_SLICER_LOG_API` (defined in `logger/export.h`) so the logger can be consumed across DLL boundaries on Windows.