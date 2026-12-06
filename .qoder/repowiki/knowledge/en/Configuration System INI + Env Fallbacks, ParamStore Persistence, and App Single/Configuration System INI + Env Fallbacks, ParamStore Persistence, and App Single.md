---
kind: configuration_system
name: 'Configuration System: INI + Env Fallbacks, ParamStore Persistence, and App Singleton'
category: configuration_system
scope:
    - '**'
source_files:
    - restapi/server_config.hpp
    - restapi/server_config.cpp
    - restapi/restapi.ini
    - restapi/main.cpp
    - fileoperator/param_store.hpp
    - fileoperator/param_store.cpp
    - fileoperator/param_schema.hpp
    - fileoperator/param_schema.cpp
    - utils/app_config.hpp
    - utils/app_config.cpp
    - logger/logger.cpp
    - convert/Msg2PipelineConfig.cpp
    - convert/PipelineConfig2Msg.cpp
---

## Overview

HsBaSlicer does not use a single unified configuration framework. Instead it composes three small, independent mechanisms that each own one concern:

1. **Process-level runtime settings** — `restapi.ini` (INI) loaded into a plain `ServerConfig` struct, with environment variables as an override layer.
2. **Persisted pipeline parameters** — `ParamStore`, a reflection-driven SQL persistence layer backed by SQLite / MySQL / PostgreSQL, with optional AES-256-CBC at-rest encryption.
3. **Application-wide singleton state** — `AppConfigSingletone` in `utils/`, currently exposing only the 7-Zip executable path.

There is no `.env` file loader, no TOML/YAML application config, and no feature-flag registry beyond the Lua confinement policy string.

## Key files

| File | Role |
|------|------|
| `restapi/server_config.hpp` | Declares `ServerConfig` struct with built-in defaults for every `[server]`, `[auth]`, `[upload]`, `[lua]`, `[paramstore]` key. |
| `restapi/server_config.cpp` | `LoadServerConfig(path)` parses `restapi.ini` via `boost::property_tree`; `ApplyEnvFallbacks()` fills empty fields from `HSBA_REST_*` / `HSBA_LUA_*` env vars; `EffectiveLuaPolicy()` resolves the final policy name. |
| `restapi/restapi.ini` | Canonical default configuration (all keys documented inline). |
| `restapi/main.cpp` | CLI entry point: parses `--config <file>` (default `./restapi.ini`), calls `LoadServerConfig` then `ApplyEnvFallbacks`. |
| `fileoperator/param_store.hpp` + `.cpp` | `ParamStore` class: staged Save (`Validate → Reflect → Coerce → Upsert`), batch transactions, CRUD, progress callbacks, migration hook, crypto key. |
| `fileoperator/param_schema.cpp` + `.hpp` | `ParamSchema`: derives column names/kinds from `Utils::TypeInfo`, generates per-backend DDL, detects backend from `ISQLAdapter`. |
| `utils/app_config.hpp` + `.cpp` | `AppConfigSingletone` — thread-safe singleton holding `sevenZ_path_`. |
| `logger/logger.cpp` | Loads `logcfg.ini` from the process working directory. |
| `convert/Msg2PipelineConfig.cpp` + `PipelineConfig2Msg.cpp` | Proto ↔ PipelineConfig conversion used when configs travel over the REST API. |

## Architecture and conventions

### Layering of sources

The server configuration follows a strict precedence order, enforced in code rather than convention:

1. **Built-in defaults** — every member of `ServerConfig` is initialized in the struct definition (`host = "127.0.0.1"`, `port = 8080`, `default_format = "json"`, etc.). A missing or absent `restapi.ini` therefore yields a fully usable config.
2. **INI file** — parsed with `Config::from_ini(path)` (a thin wrapper around `boost::property_tree`). Missing keys fall back to the default via `pt.get<T>(key, cfg.key)`.
3. **Environment variables** — `ApplyEnvFallbacks()` only writes a field when the current value is still empty, so an explicit ini value always wins. The env vars are `HSBA_REST_AUTH_TOKEN`, `HSBA_REST_TLS_CERT`, `HSBA_REST_TLS_KEY`, `HSBA_LUA_POLICY`, `HSBA_LUA_PRESET_DIRS`. Setting `HSBA_REST_AUTH_TOKEN` also flips `auth_enabled = true`.
4. **Normalization pass** — after parsing, numeric values are clamped/floored (`port` to 8080 if invalid, `max_concurrent_jobs` ≥ 1, `upload_ttl_seconds` clamped to 0–2592000, `upload_max_file_mb` clamped to 1–4096, `upload_sweep_interval_seconds` clamped to 5–3600, `upload_max_files` floored at `HSBA_MODEL_POOL_SIZE`).

### Authorization and TLS rules

- When `host` is a loopback address (`127.0.0.1` / `::1`), authorization is skipped by design so local workflows and container health probes work without a token.
- On non-loopback bindings, an operator-supplied token enables auth automatically unless `[auth] enabled = false` is written explicitly.
- `require_tls = true` refuses to start without a `tls_cert`/`tls_key` pair.

### Lua confinement policy

The `[lua]` section controls request-supplied scripts. Accepted values are `open`, `standard`, `strict`, or a decimal flag value. If left empty, `EffectiveLuaPolicy()` returns `"standard"`. Environment variable `HSBA_LUA_POLICY` can supply a value but never widens the sandbox — the ini value outranks the env var.

### ParamStore as persistent configuration

`ParamStore` persists `PipelineConfig` structs (FDM, SLA, SLM, SLS, TDP, WAAM, LOM, Machine, Coating, FileTransfer, Custom) into one wide table per type. Columns are derived reflectively from `Utils::TypeInfo` via `ParamSchema::forConfig()`, which caches schemas per type. Each row carries metadata columns `param_id`, `param_key`, `schema_version`, `created_at`, `updated_at`, plus a `param_blob` column used when at-rest encryption is enabled.

- Table names come from `DefaultTableName(tag)` or are derived from the type name (`HsBaFdmPipelineConfig` → `fdm`).
- All user-supplied identifiers (table name, where-clause column names) are validated against `[A-Za-z_][A-Za-z0-9_]{0,63}` before being concatenated into SQL.
- `SaveBatch` wraps all inserts in a transaction (`BEGIN` / `COMMIT TRANSACTION` for SQLite/MySQL, `BEGIN` / `COMMIT` for PostgreSQL).
- `SetCryptoKey()` enables AES-256-CBC encryption of the field map into `param_blob`; metadata columns stay plaintext so rows remain queryable.
- Backend detection is automatic via `ParamSchema::DetectBackend(db)` using `dynamic_cast` against `SQLiteAdapter`, `MySQLAdapter`, `PostgreSQLAdapter`.

### Application singleton

`AppConfigSingletone` uses a static pointer plus `std::shared_mutex` for double-checked locking on construction and read access. It exposes `GetInstance()` / `DeleteInstance()` and `GetSevenZPath()`. This is the only global mutable application setting in the codebase.

### Logging configuration

`logger/logger.cpp` loads `logcfg.ini` from the process working directory, with sections `[log]` (`log_level`, `log_level_debug`, `use_log_file`, `log_file`) and `[log_format]` (`log_datatime_format`, `log_time_format`).

## Conventions and constraints

- **INI is the primary operator-facing format.** `restapi.ini` is the canonical source of truth; its header documents that all keys are optional and the shown values are built-in defaults.
- **Missing config file is not an error.** `LoadServerConfig` returns the default-initialized struct when the file does not exist.
- **Environment variables are fallback-only.** They never overwrite an explicit ini value, and nothing in `ApplyEnvFallbacks` is reachable from a request.
- **Numeric validation is defensive and normalized in-place.** Invalid ports, negative TTLs, out-of-range upload sizes, and unrecognized `evict_mode` values are silently corrected rather than rejected.
- **SQL identifiers are whitelisted.** Any identifier reaching the adapter must match `[A-Za-z_][A-Za-z0-9_]{0,63}`; otherwise `SQLAdapterInvalidArgumentError` is thrown.
- **Encryption is opt-in and key-bound.** Without `crypto_password`, columns are stored plaintext; with a key, the field map is encrypted into `param_blob` and existing rows require the same key to read.
- **Schema versioning is tracked per row.** `kSchemaVersion = 1` is persisted alongside each row; `EnsureSchema` creates tables only when they do not already exist.
- **Singleton access is thread-safe.** `AppConfigSingletone` guards both construction and reads with `std::shared_mutex`.
- **Proto messages carry pipeline configs across the C ABI.** `convert/Msg2PipelineConfig.cpp` and `PipelineConfig2Msg.cpp` bridge between protobuf definitions under `proto/` and the native `PipelineConfig` structs.