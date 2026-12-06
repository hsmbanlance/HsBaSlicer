/** @file lua_policy_test.cpp
 * @brief Unit tests for the [lua] configuration section and the host-preset path classification the REST
 *        server relies on before it confines a request-supplied script.
 * @author HsBa
 *
 * Two things have to hold for the confinement to be worth anything, and both are decided here rather than
 * inside a Lua state. The policy must be expressible only by the operator (restapi.ini, then the
 * environment as a fallback) - a value that arrived in a request body has no way into these functions at
 * all. And the exemption for host preset scripts must be decided on resolved paths, because the check is
 * what stands between "our own pipeline scripts keep full power" and "any caller points at a file we
 * happen to trust". The last case is the one the whole design hangs on: an uploaded .lua file whose
 * absolute path is then named as pipeline_lua_script must stay untrusted, even when the upload directory
 * is listed as a preset root.
 */
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#define BOOST_TEST_MODULE RestApiLuaPolicyTest
#include <boost/test/included/unit_test.hpp>

#include "DllHsBaSlicer/lua_policy.h"
#include "utils/LuaSandbox.hpp"

#include "../../restapi/server_config.hpp"

using namespace HsBa::Slicer;
using namespace HsBa::Slicer::RestApi;

namespace
{
/**
 * @brief Save and restore the process policy around a case.
 *
 * The store is process wide by design (the server sets it once at startup), so a case that flips it has to
 * hand the previous value back. Denied directories have no removal API - nothing needs one at run time -
 * hence every case works inside its own throwaway root and cannot observe another case's entries.
 */
class PolicyFixture
{
public:
    PolicyFixture() : flags_(GetLuaPolicyFlags()), presets_(GetLuaPresetDirs()) {}
    ~PolicyFixture()
    {
        SetLuaPolicy(flags_, presets_);
    }

    PolicyFixture(const PolicyFixture&) = delete;
    PolicyFixture& operator=(const PolicyFixture&) = delete;

private:
    const int flags_;
    const std::vector<std::string> presets_;
};

/** @brief Write @p content to a throwaway ini file and return its path (the caller removes it). */
std::string WriteTempIni(const std::string& tag, const std::string& content)
{
    static int counter = 0;
    const std::string name = "hsba_restapi_lua_" + tag + "_" + std::to_string(counter++) + ".ini";
    const auto path = std::filesystem::temp_directory_path() / name;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
    out.close();
    return path.string();
}

/** @brief Drop a file written by WriteTempIni; a leftover ini in temp is noise, not a failure. */
void RemoveTempIni(const std::string& path)
{
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

/** @brief A throwaway directory that really exists, so canonical() resolves instead of guessing. */
class TempDir
{
public:
    explicit TempDir(const std::string& tag)
    {
        static int counter = 0;
        const auto path = std::filesystem::temp_directory_path() /
                          ("hsba_lua_policy_" + tag + "_" + std::to_string(counter++));
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
        path_ = path;
    }

    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    /// @brief A path below the root; subdirectories are created so the parent exists.
    std::string File(const std::string& relative) const
    {
        const auto full = path_ / relative;
        std::error_code ec;
        std::filesystem::create_directories(full.parent_path(), ec);
        return full.string();
    }

    const std::filesystem::path& path() const { return path_; }
    std::string str() const { return path_.string(); }

private:
    std::filesystem::path path_;
};

/** @brief Set an environment variable for one case, restoring whatever was there before. */
class ScopedEnv
{
public:
    ScopedEnv(const char* name, const char* value) : name_(name)
    {
        const char* const old = std::getenv(name);
        had_old_ = (old != nullptr && *old != '\0');
        if (had_old_)
        {
            previous_ = old;
        }
        Assign(value);
    }

    ~ScopedEnv()
    {
        if (had_old_)
        {
            Assign(previous_.c_str());
        }
        else
        {
            Assign("");
        }
    }

    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;

private:
    void Assign(const char* value)
    {
#ifdef _WIN32
        _putenv_s(name_.c_str(), value != nullptr ? value : "");
#else
        if (value != nullptr && *value != '\0')
        {
            setenv(name_.c_str(), value, 1);
        }
        else
        {
            unsetenv(name_.c_str());
        }
#endif
    }

    std::string name_;
    std::string previous_;
    bool had_old_ = false;
};
}  // namespace

BOOST_AUTO_TEST_SUITE(restapi_lua_policy)

// A server started from an ini without a [lua] section is still confined: "the operator said nothing" must
// not mean "run request bodies in a full interpreter".
BOOST_AUTO_TEST_CASE(missing_lua_section_still_defaults_to_standard)
{
    const std::string ini = WriteTempIni("default", "[server]\nhost = 127.0.0.1\nport = 8099\n");
    ScopedEnv const policy("HSBA_LUA_POLICY", "");
    ScopedEnv const dirs("HSBA_LUA_PRESET_DIRS", "");

    ServerConfig const cfg = LoadServerConfig(ini);
    BOOST_CHECK(cfg.lua_policy.empty());
    BOOST_CHECK(cfg.lua_preset_dirs.empty());
    BOOST_CHECK_EQUAL(EffectiveLuaPolicy(cfg), "standard");
    BOOST_CHECK_EQUAL(ParseLuaPolicyName(EffectiveLuaPolicy(cfg)), HSBA_LUA_R_STANDARD);
    RemoveTempIni(ini);
}

// The names are what the operator writes; the numbers are what /api/health reports. Both spellings have to
// survive the ini round trip, and an unknown name must be rejected rather than silently taken as "open".
BOOST_AUTO_TEST_CASE(policy_names_map_onto_flags_and_back)
{
    BOOST_CHECK_EQUAL(ParseLuaPolicyName("open"), HSBA_LUA_R_NONE);
    BOOST_CHECK_EQUAL(ParseLuaPolicyName("NONE"), HSBA_LUA_R_NONE);
    BOOST_CHECK_EQUAL(ParseLuaPolicyName("off"), HSBA_LUA_R_NONE);
    BOOST_CHECK_EQUAL(ParseLuaPolicyName("standard"), HSBA_LUA_R_STD | HSBA_LUA_R_FS | HSBA_LUA_R_PACK);
    BOOST_CHECK_EQUAL(ParseLuaPolicyName("Strict"), HSBA_LUA_R_STRICT);
    BOOST_CHECK_EQUAL(ParseLuaPolicyName("3"), 3);           // raw flag value, for the C ABI and tests
    BOOST_CHECK_EQUAL(ParseLuaPolicyName("nonsense"), -1);   // refused, the policy is left alone
    BOOST_CHECK_EQUAL(ParseLuaPolicyName(""), -1);

    BOOST_CHECK_EQUAL(std::string(LuaPolicyName(HSBA_LUA_R_NONE)), "open");
    BOOST_CHECK_EQUAL(std::string(LuaPolicyName(HSBA_LUA_R_STANDARD)), "standard");
    BOOST_CHECK_EQUAL(std::string(LuaPolicyName(HSBA_LUA_R_STRICT)), "strict");
    // A hand assembled flag set is still reportable, it just is not one of the three presets.
    BOOST_CHECK_EQUAL(std::string(LuaPolicyName(HSBA_LUA_R_STD)), "custom");
}

BOOST_AUTO_TEST_CASE(lua_section_is_parsed_trimmed_and_lower_cased)
{
    const std::string ini = WriteTempIni("parsed",
                                         "[server]\nhost = 127.0.0.1\n"
                                         "[lua]\npolicy =  STRICT \npreset_dirs =  C:\\Lua\\pipe ; D:/Lua/extra \n");
    ServerConfig const cfg = LoadServerConfig(ini);
    BOOST_CHECK_EQUAL(cfg.lua_policy, "strict");
    // preset_dirs keeps its separators: the split happens where the paths are resolved, not here.
    BOOST_CHECK_EQUAL(cfg.lua_preset_dirs, "C:\\Lua\\pipe ; D:/Lua/extra");
    BOOST_CHECK_EQUAL(EffectiveLuaPolicy(cfg), "strict");
    RemoveTempIni(ini);
}

// An ini written by the deployment always outranks the environment, and the environment only fills a value
// the ini left empty. Same rule as HSBA_REST_AUTH_TOKEN, and for the same reason: the operator who wrote it
// down means it.
BOOST_AUTO_TEST_CASE(environment_only_fills_what_the_ini_left_empty)
{
    const std::string empty_ini = WriteTempIni("env_empty", "[server]\nhost = 127.0.0.1\n");
    const std::string set_ini = WriteTempIni("env_set", "[lua]\npolicy = open\npreset_dirs = C:\\Lua\\pipe\n");
    ScopedEnv const policy("HSBA_LUA_POLICY", "STRICT");
    ScopedEnv const dirs("HSBA_LUA_PRESET_DIRS", "/opt/hsba/preset");

    ServerConfig from_empty = LoadServerConfig(empty_ini);
    ApplyEnvFallbacks(from_empty);
    BOOST_CHECK_EQUAL(from_empty.lua_policy, "strict");  // lower cased by the fallback, too
    BOOST_CHECK_EQUAL(from_empty.lua_preset_dirs, "/opt/hsba/preset");

    ServerConfig from_set = LoadServerConfig(set_ini);
    ApplyEnvFallbacks(from_set);
    BOOST_CHECK_EQUAL(from_set.lua_policy, "open");
    BOOST_CHECK_EQUAL(from_set.lua_preset_dirs, "C:\\Lua\\pipe");

    RemoveTempIni(empty_ini);
    RemoveTempIni(set_ini);
}

// Nothing here reads a request body, so a client cannot widen its own sandbox: the config struct that
// carries pipeline_lua_source has no policy field to set. This case pins the flag arithmetic that the C ABI
// mirrors, so a drift between the two headers breaks here instead of at run time.
BOOST_AUTO_TEST_CASE(policy_flag_presets_are_stable)
{
    BOOST_CHECK_EQUAL(HSBA_LUA_R_NONE, HSBA_LUA_POLICY_NONE);
    BOOST_CHECK_EQUAL(HSBA_LUA_R_STD, HSBA_LUA_POLICY_STD);
    BOOST_CHECK_EQUAL(HSBA_LUA_R_FS, HSBA_LUA_POLICY_FS);
    BOOST_CHECK_EQUAL(HSBA_LUA_R_PACK, HSBA_LUA_POLICY_PACK);
    BOOST_CHECK_EQUAL(HSBA_LUA_R_DB, HSBA_LUA_POLICY_DB);
    BOOST_CHECK_EQUAL(HSBA_LUA_R_DLL, HSBA_LUA_POLICY_DLL);
    BOOST_CHECK_EQUAL(HSBA_LUA_R_STANDARD, HSBA_LUA_POLICY_STANDARD);
    BOOST_CHECK_EQUAL(HSBA_LUA_R_STRICT, HSBA_LUA_POLICY_STRICT);
    // The confinement presets are a superset of each other, and none of them is "nothing restricted".
    BOOST_CHECK((HSBA_LUA_R_STANDARD & HSBA_LUA_R_STRICT) == HSBA_LUA_R_STANDARD);
    BOOST_CHECK(HSBA_LUA_R_STANDARD != 0);
}

// The exemption is a resolved path prefix, so the ordinary ways out of a directory have to fail: a name
// that only shares a prefix with the root, a `..` walk back out, and a path that is not under it at all.
BOOST_AUTO_TEST_CASE(preset_root_uses_resolved_containment)
{
    PolicyFixture const restore;
    TempDir const root("preset");
    TempDir const elsewhere("elsewhere");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, std::vector<std::string>{});
    AddLuaPresetDir(root.str());
    BOOST_REQUIRE_EQUAL(GetLuaPresetDirs().size(), 1u);

    BOOST_CHECK(IsLuaPresetScript(root.File("pipe/stage.lua")));
    BOOST_CHECK(IsLuaPresetScript(root.str() + "/deep/nested/inner.lua"));
    // The root itself names a directory, not a script inside another one: still the host's own tree.
    BOOST_CHECK(IsLuaPresetScript(root.str()));
    // A sibling whose name merely starts with the root text is a different directory.
    const std::string lookalike = root.str() + "Evil/evil.lua";
    BOOST_CHECK(!IsLuaPresetScript(lookalike));
    BOOST_CHECK(!IsLuaPresetScript(elsewhere.File("evil.lua")));
    // Escaping with `..` is resolved before the comparison, so it lands outside the root.
    BOOST_CHECK(!IsLuaPresetScript(root.File("..\\escape.lua")));
    BOOST_CHECK(!IsLuaPresetScript(root.str() + "/../../escape.lua"));
    // A path that does not exist yet (a stale config entry) is still classified by where it would live.
    BOOST_CHECK(!IsLuaPresetScript(elsewhere.str() + "/not/created/yet.lua"));
    BOOST_CHECK(!IsLuaPresetScript(""));
    // A relative entry is resolved against the process directory, not against the preset root: a caller
    // that guesses a script name must not land inside the host's tree by accident.
    BOOST_CHECK(!IsLuaPresetScript(root.path().filename().string()));
}

// Windows path comparison has to be insensitive to the two spellings the same directory admits: '/' vs
// '\\' and the case of the drive letter, which is exactly what a hand written ini gets wrong.
BOOST_AUTO_TEST_CASE(separators_and_drive_case_do_not_change_the_verdict)
{
    PolicyFixture const restore;
    TempDir const root("sep");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, std::vector<std::string>{});
    AddLuaPresetDir(root.str());

    std::string slashed = root.str();
    std::replace(slashed.begin(), slashed.end(), '\\', '/');
    std::string backslashed = slashed;
    std::replace(backslashed.begin(), backslashed.end(), '/', '\\');
    BOOST_CHECK(IsLuaPresetScript(slashed + "/pipe.lua"));
    BOOST_CHECK(IsLuaPresetScript(backslashed + "\\pipe.lua"));

#ifdef _WIN32
    BOOST_REQUIRE(slashed.size() > 2 && slashed[1] == ':');
    std::string lower_drive = slashed;
    lower_drive[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(lower_drive[0])));
    BOOST_CHECK(IsLuaPresetScript(lower_drive + "/pipe.lua"));
#endif
}

// The preset list is read as a ';'/':' separated list, and a Windows drive prefix must survive that split
// instead of turning "D:\LuaScripts" into "D" and "\LuaScripts".
BOOST_AUTO_TEST_CASE(preset_dir_lists_split_without_breaking_drive_prefixes)
{
    PolicyFixture const restore;
    TempDir const a("list_a");
    TempDir const b("list_b");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, a.str() + ";" + b.str());
    BOOST_CHECK_EQUAL(GetLuaPresetDirs().size(), 2u);
    BOOST_CHECK(IsLuaPresetScript(a.File("x.lua")));
    BOOST_CHECK(IsLuaPresetScript(b.File("y.lua")));

    // An empty list is the documented "no exemption at all", not "everything is a preset".
    SetLuaPolicy(HSBA_LUA_R_STANDARD, std::string_view{});
    BOOST_CHECK(GetLuaPresetDirs().empty());
    BOOST_CHECK(!IsLuaPresetScript(a.File("x.lua")));

#ifdef _WIN32
    SetLuaPolicy(HSBA_LUA_R_STANDARD, std::vector<std::string>{});
    AddLuaPresetDir(a.str());  // an existing "C:\..." directory, colon and all
    const std::string drive = a.str().substr(0, 2);
    SetLuaPolicy(HSBA_LUA_R_STANDARD, drive + ";x");
    BOOST_CHECK(!GetLuaPresetDirs().empty());
#endif
}

// The upload pool is writable by whoever can POST a model, so its bytes can never be promoted to a host
// preset script - not even by an operator who lists the directory as a preset root, and not even when a
// legitimate preset directory happens to sit inside it.
BOOST_AUTO_TEST_CASE(uploaded_scripts_are_never_preset_scripts)
{
    PolicyFixture const restore;
    TempDir const upload("upload");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, std::vector<std::string>{});
    AddLuaDeniedDir(upload.str());

    const std::string uploaded = upload.File("job1/stolen.lua");
    BOOST_CHECK(!IsLuaPresetScript(uploaded));

    // Listing the pool as a preset root changes nothing: the denial is checked first.
    SetLuaPolicy(HSBA_LUA_R_STANDARD, upload.str());
    BOOST_CHECK(!IsLuaPresetScript(uploaded));

    // A preset directory claimed from inside the pool is refused as well, because a caller that can write
    // the pool can write that directory too - so the nested root has to really sit under it.
    const std::string nested = upload.File("preset_root");
    std::filesystem::create_directories(nested);
    AddLuaPresetDir(nested);
    BOOST_CHECK(!IsLuaPresetScript((std::filesystem::path(nested) / "host.lua").string()));

    // Outside the pool the same exemption still works, so this is exclusion and not a dead switch.
    TempDir const elsewhere("preset_after_upload");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, elsewhere.str());
    BOOST_CHECK(IsLuaPresetScript(elsewhere.File("host.lua")));
}

// The trust decision itself, without a Lua state: inline text is always the weaker source, and an
// unrestricted process (the single machine DLL, the samples, every build before this policy) classifies
// everything as trusted so nothing changes.
BOOST_AUTO_TEST_CASE(trust_takes_the_weaker_of_two_sources_in_one_state)
{
    PolicyFixture const restore;
    TempDir const root("trust");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, root.str());

    BOOST_CHECK(ClassifyLuaTrust(root.File("pipe.lua")) == LuaTrust::Trusted);
    BOOST_CHECK(ClassifyLuaTrust(root.File("pipe.lua"), "print(1)") == LuaTrust::Untrusted);
    BOOST_CHECK(ClassifyLuaTrust("", "print(1)") == LuaTrust::Untrusted);
    BOOST_CHECK(ClassifyLuaTrust(  // a path outside every preset root
                    (std::filesystem::temp_directory_path() / "hsba_lua_policy_stranger.lua").string()) ==
                LuaTrust::Untrusted);
    // Only a path-only run of a preset script earns the exemption; whitespace is still caller text.
    BOOST_CHECK(ClassifyLuaTrust(root.File("pipe.lua"), "   ") == LuaTrust::Untrusted);

    SetLuaPolicy(HSBA_LUA_R_NONE, std::vector<std::string>{});
    BOOST_CHECK(ClassifyLuaTrust(root.File("pipe.lua"), "print(1)") == LuaTrust::Trusted);

    // Text an outer frame read out of a preset file keeps that file's trust across the inline overload.
    SetLuaPolicy(HSBA_LUA_R_STANDARD, root.str());
    BOOST_CHECK(ClassifyLuaTrust("", "print(1)") == LuaTrust::Untrusted);
    {
        LuaPresetScope const scope(IsLuaPresetScript(root.File("pipe.lua")));
        BOOST_CHECK(ClassifyLuaTrust("", "print(1)") == LuaTrust::Trusted);
    }
    BOOST_CHECK(ClassifyLuaTrust("", "print(1)") == LuaTrust::Untrusted);
}

BOOST_AUTO_TEST_SUITE_END()
