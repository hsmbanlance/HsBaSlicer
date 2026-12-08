/** @file server_config.hpp
 * @brief Server/ParamStore settings loaded from restapi.ini for HsBaSlicerRestServer.
 * @author HsBa
 */
#pragma once
#ifndef HSBA_SLICER_RESTAPI_SERVER_CONFIG_HPP
#define HSBA_SLICER_RESTAPI_SERVER_CONFIG_HPP

#include <string>

#include "pipelinetypes/pipeline_types.h"

namespace HsBa::Slicer::RestApi
{
/**
 * @brief Runtime configuration for the REST server, populated from restapi.ini.
 *
 * All members carry their built-in defaults, so a partially filled (or entirely
 * missing) ini file still yields a usable configuration.
 */
struct ServerConfig
{
    /* [server] */
    std::string host = "127.0.0.1";       ///< Bind address.
    int port = 8080;                      ///< TCP port.
    std::string default_format = "json";  ///< Fallback response format ("json" or "xml").
    int max_concurrent_jobs = 2;          ///< Worker threads executing slicing jobs concurrently.
    int max_jobs = 128;                   ///< Upper bound on tracked jobs (429 when exceeded).
    int result_ttl_seconds = 3600;        ///< Retention time of a finished job result, seconds.
    std::string tls_cert;                 ///< [server] tls_cert: PEM certificate path (empty = plain HTTP).
    std::string tls_key;                  ///< [server] tls_key: PEM private key path (empty = plain HTTP).
    bool require_tls = false;             ///< Refuse to start unless a certificate/key pair is configured.

    /* [auth] */
    bool auth_enabled = false;  ///< Require a shared token on non-loopback bindings.
    std::string auth_token;     ///< The token checked against Authorization: Bearer / X-API-Key.

    /* [upload] */
    bool upload_enabled = false;                ///< True when [upload] dir names a writable root.
    std::string upload_dir;                     ///< Upload root (empty = multipart uploads disabled).
    int upload_max_files = 256;                 ///< Retained model files; never below HSBA_MODEL_POOL_SIZE.
    long long upload_ttl_seconds = 604800;      ///< Retention clock, counted from the job's terminal state.
    std::string upload_evict_mode = "both";     ///< ttl | count | both | manual.
    int upload_max_file_mb = 256;               ///< Per-file size cap.
    int upload_max_request_mb = 260;            ///< Whole-request body cap (multipart overhead included).
    long long upload_max_total_mb = 0;          ///< Directory-wide size cap (0 = unlimited).
    int upload_sweep_interval_seconds = 60;     ///< Background retention sweep period.

    /* [lua] */
    /// @brief Lua confinement for request-supplied scripts: open | standard | strict | a decimal flag value.
    ///
    /// Empty means "the ini did not say", which lets HSBA_LUA_POLICY apply; a value written here always
    /// outranks the environment. An unset policy is installed as "standard" by EffectiveLuaPolicy.
    std::string lua_policy;
    /// @brief ';' separated host directories whose Lua scripts keep full access (empty = no exemption).
    std::string lua_preset_dirs;

    /* [paramstore] */
    bool paramstore_enabled = false;                                       ///< True when a backend was configured.
    HsBaParamStoreBackend paramstore_backend = HSBA_PARAM_BACKEND_SQLITE;  ///< ParamStore backend.
    std::string paramstore_sqlite_path = "hsba_params.db";                 ///< SQLite file path.
    std::string paramstore_host;                                           ///< MySQL/PG host.
    std::string paramstore_user;                                           ///< MySQL/PG user.
    std::string paramstore_password;                                       ///< MySQL/PG password.
    std::string paramstore_database;                                       ///< MySQL/PG database.
    int paramstore_port = 0;                                               ///< MySQL/PG port (0 = adapter default).
    std::string paramstore_crypto_password;                                ///< Optional at-rest crypto password.
};

/**
 * @brief Load a ServerConfig from an ini file.
 *
 * When @p path does not exist, the built-in defaults are returned unchanged.
 * @param path Path to restapi.ini.
 * @return Populated configuration.
 * @throws boost::property_tree::file_parser_error when the file exists but is malformed.
 */
ServerConfig LoadServerConfig(const std::string& path);

/**
 * @brief Fill in the settings the ini left empty from the environment.
 *
 * A container image can keep restapi.ini token-free and inject the secret at run time; the same rule is
 * used for the Lua policy. An ini value always wins, and nothing here can be reached from a request.
 * @param cfg Configuration to update in place.
 */
void ApplyEnvFallbacks(ServerConfig& cfg);

/**
 * @brief The policy name to install for a configuration, defaults and environment already applied.
 * @param cfg Loaded configuration.
 * @return @p cfg.lua_policy when it was configured, "standard" otherwise (a network-facing server must not
 *         run request bodies with a full interpreter, so confinement is the default).
 */
std::string EffectiveLuaPolicy(const ServerConfig& cfg);

}  // namespace HsBa::Slicer::RestApi

#endif  // HSBA_SLICER_RESTAPI_SERVER_CONFIG_HPP
