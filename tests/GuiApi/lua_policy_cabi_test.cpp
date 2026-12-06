/** @file lua_policy_cabi_test.cpp
 * @brief The Lua policy C ABI end to end: a policy set through HsBaSetLuaPolicy is what a pipeline run
 *        really sees, and host preset scripts keep their libraries while request style runs lose them.
 * @author HsBa
 *
 * This is the only case that can prove the state has one owner. The policy lives in the image that creates
 * the Lua states (LibHsBaSlicer, which has the static modules linked into it) and the C ABI of DllHsBaSlicer
 * forwards into it; HsBaSlicerUtils is statically linked into several images, so a header level write would
 * land in a copy nobody reads. The evidence therefore has to come from the other side of the boundary - a
 * run started through HsBaRunCustomPipeline asks its own interpreter what is there. If the write and the
 * read met different copies, the script below would still report a full environment and this case would fail.
 *
 * The three claims that matter for a network facing server are pinned separately: that inline Lua text is
 * confined, that a script under a registered preset directory is not, and that a run carrying both is
 * confined as a whole, because the two bodies execute in one interpreter. The last case is the file domain:
 * HsBa.writeFile outside the run's directories fails with a reason a caller can read, and the job publishes
 * no output path.
 */
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#define BOOST_TEST_MODULE GuiApiLuaPolicyCabiTest
#include <boost/test/included/unit_test.hpp>

#include "DllHsBaSlicer/custom_pipeline.h"
#include "DllHsBaSlicer/lua_policy.h"
#include "pipelinetypes/pipeline_types.h"

namespace
{
/**
 * @brief A pipeline script that reports what its own environment contains.
 *
 * Every value is a type name, so the script needs nothing beyond the base and string libraries and works
 * identically in a confined and in a full state.
 */
constexpr const char* kProbeScript = R"lua(
    function run_pipeline()
        return string.format(
            "os=%s;io=%s;debug=%s;package=%s;require=%s;hsba=%s;sqlite=%s;paramstore=%s;writefile=%s",
            type(os), type(io), type(debug), type(package), type(require),
            type(HsBa), type(SQLiteAdapter), type(ParamStore),
            type(HsBa and HsBa.writeFile))
    end
)lua";

/** @brief Remove every restriction, and remember how many preset roots were already registered.
 *
 * The ABI deliberately offers no way to empty the preset list ("" means "leave it alone", so a host cannot
 * lose its exemption by a typo), hence the cases compare against the baseline instead of clearing it.
 */
class PolicyGuard
{
public:
    PolicyGuard()
    {
        BOOST_TEST_REQUIRE(HsBaSetLuaPolicy("open", "") == 0);
        preset_baseline_ = HsBaGetLuaPresetDirCount();
    }

    ~PolicyGuard()
    {
        HsBaSetLuaPolicy("open", "");
    }

    PolicyGuard(const PolicyGuard&) = delete;
    PolicyGuard& operator=(const PolicyGuard&) = delete;

    int preset_baseline() const { return preset_baseline_; }

private:
    int preset_baseline_ = 0;
};

/** @brief Spell a native path inside a single quoted Lua string literal. */
std::string LuaPath(std::string path)
{
    // A backslash would be an escape sequence in the literal (and an invalid one in Lua 5.4); '/' works for
    // the file APIs on both platforms.
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

/** @brief A directory holding one Lua file, used as a stand-in for a host preset root. */
class TempScript
{
public:
    explicit TempScript(const std::string& tag)
    {
        static int counter = 0;
        const auto dir =
            std::filesystem::temp_directory_path() / ("hsba_lua_cabi_" + tag + "_" + std::to_string(counter++));
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        const auto file = dir / "preset_pipeline.lua";
        std::ofstream(file) << kProbeScript;
        dir_ = dir;
        file_ = file;
    }

    ~TempScript()
    {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }

    TempScript(const TempScript&) = delete;
    TempScript& operator=(const TempScript&) = delete;

    std::string dir() const { return dir_.string(); }
    std::string file() const { return file_.string(); }

private:
    std::filesystem::path dir_;
    std::filesystem::path file_;
};

/** @brief One custom pipeline run; frees the result buffers on the way out. */
class Run
{
public:
    Run(const char* script_file, const char* script_source, const char* output_path = nullptr)
    {
        cfg_ = HsBaCustomConfigDefault();
        cfg_.pipeline_lua_script = script_file;
        cfg_.pipeline_lua_source = script_source;
        cfg_.output_path = output_path;
        result_ = HsBaRunCustomPipeline(&cfg_, nullptr, nullptr);
    }

    ~Run()
    {
        HsBaFreeCustomPipelineResult(&result_);
    }

    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;

    bool succeeded() const { return result_.success == 1; }
    std::string error() const { return result_.error_message ? result_.error_message : ""; }
    std::string result() const { return result_.result_string ? result_.result_string : ""; }
    bool published_output() const { return result_.output_path != nullptr; }

    /// @brief The reported type of one global, "absent" when the probe never ran.
    std::string type_of(const std::string& name) const
    {
        const std::string key = name + "=";
        const std::string text = result();
        const size_t start = text.find(key);
        if (start == std::string::npos)
        {
            return "absent";
        }
        const size_t value = start + key.size();
        const size_t end = text.find(';', value);
        return text.substr(value, end == std::string::npos ? std::string::npos : end - value);
    }

private:
    HsBaCustomPipelineConfig_t cfg_ = HsBaCustomConfigDefault();
    HsBaCustomPipelineResult_t result_ = {};
};

/** @brief Every global the policy takes away has to report nil from inside a confined run. */
void RequireConfined(const Run& run)
{
    BOOST_TEST_REQUIRE(run.succeeded());
    for (const char* name : {"os", "io", "debug", "package", "require"})
    {
        BOOST_CHECK_EQUAL(run.type_of(name), "nil");
    }
    // The business surface survives: a confined job is still a job.
    BOOST_CHECK_EQUAL(run.type_of("hsba"), "table");
    BOOST_CHECK_EQUAL(run.type_of("writefile"), "function");
}

/** @brief The full pre-policy environment: every library present, nothing skipped. */
void RequireFull(const Run& run)
{
    BOOST_TEST_REQUIRE(run.succeeded());
    for (const char* name : {"os", "io", "debug", "package", "hsba"})
    {
        BOOST_CHECK_EQUAL(run.type_of(name), "table");
    }
    BOOST_CHECK_EQUAL(run.type_of("require"), "function");
    BOOST_CHECK_EQUAL(run.type_of("writefile"), "function");
}
}  // namespace

BOOST_AUTO_TEST_SUITE(lua_policy_cabi)

// An unset policy is the pre-policy build: the probe reports a full environment and the ABI says "open".
BOOST_AUTO_TEST_CASE(default_policy_leaves_the_environment_alone)
{
    PolicyGuard const guard;
    BOOST_CHECK_EQUAL(HsBaGetLuaPolicyFlags(), HSBA_LUA_POLICY_NONE);
    BOOST_CHECK_EQUAL(std::string(HsBaGetLuaPolicyName()), "open");
    BOOST_CHECK_EQUAL(HsBaGetLuaPresetDirCount(), guard.preset_baseline());

    RequireFull(Run(nullptr, kProbeScript));
}

// The single instance claim: the flags read back through the ABI and the environment seen by a pipeline run
// are decided by the same store, across the exported function boundary.
BOOST_AUTO_TEST_CASE(policy_set_through_the_abi_reaches_a_run)
{
    PolicyGuard const guard;
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("strict", nullptr), 0);
    BOOST_CHECK_EQUAL(HsBaGetLuaPolicyFlags(), HSBA_LUA_POLICY_STRICT);
    BOOST_CHECK_EQUAL(std::string(HsBaGetLuaPolicyName()), "strict");

    Run run(nullptr, kProbeScript);
    RequireConfined(run);
    // strict also skips the database surface, which standard leaves registered.
    BOOST_CHECK_EQUAL(run.type_of("sqlite"), "nil");
    BOOST_CHECK_EQUAL(run.type_of("paramstore"), "nil");

    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("standard", nullptr), 0);
    BOOST_CHECK_EQUAL(HsBaGetLuaPolicyFlags(), HSBA_LUA_POLICY_STANDARD);
    Run standard(nullptr, kProbeScript);
    RequireConfined(standard);
    BOOST_CHECK_EQUAL(standard.type_of("sqlite"), "table");
    BOOST_CHECK_EQUAL(standard.type_of("paramstore"), "table");
}

// A name that is not one of the three presets is refused without changing anything, so a typo in
// restapi.ini cannot quietly widen the sandbox.
BOOST_AUTO_TEST_CASE(unknown_policy_name_is_refused)
{
    PolicyGuard const guard;
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("standard", nullptr), 0);
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("everything_allowed", nullptr), -1);
    BOOST_CHECK_EQUAL(HsBaGetLuaPolicyFlags(), HSBA_LUA_POLICY_STANDARD);
    // NULL means "leave it as it is", which is what lets the server set the directories separately.
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy(nullptr, nullptr), 0);
    BOOST_CHECK_EQUAL(HsBaGetLuaPolicyFlags(), HSBA_LUA_POLICY_STANDARD);
    // The decimal spelling of the flag set is accepted for hosts that compute their own policy.
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("24", nullptr), 0);
    BOOST_CHECK_EQUAL(HsBaGetLuaPolicyFlags(), HSBA_LUA_POLICY_DB | HSBA_LUA_POLICY_DLL);
}

// The exemption, proven on the same interpreter: a script under a registered host directory keeps os, io,
// debug and package while the process stays restricted.
BOOST_AUTO_TEST_CASE(preset_script_keeps_full_access)
{
    PolicyGuard const guard;
    TempScript const preset("preset");
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("strict", nullptr), 0);
    HsBaAddLuaPresetDir(preset.dir().c_str());
    BOOST_CHECK_EQUAL(HsBaGetLuaPresetDirCount(), guard.preset_baseline() + 1);
    // Registering the same directory twice does not grow the list the health endpoint reports.
    HsBaAddLuaPresetDir(preset.dir().c_str());
    BOOST_CHECK_EQUAL(HsBaGetLuaPresetDirCount(), guard.preset_baseline() + 1);

    RequireFull(Run(preset.file().c_str(), nullptr));
    // Outside the preset tree the same submission is confined, and the job still runs.
    RequireConfined(Run(nullptr, kProbeScript));
}

// The weaker source decides for the whole state: a caller that pairs its own text with a host preset path
// does not buy itself the libraries the path would have earned.
BOOST_AUTO_TEST_CASE(inline_text_and_preset_path_share_one_verdict)
{
    PolicyGuard const guard;
    TempScript const preset("mixed");
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("strict", preset.dir().c_str()), 0);
    // A directory list handed to HsBaSetLuaPolicy replaces whatever was registered, so this case owns the
    // whole list rather than extending the one an earlier case left behind.
    BOOST_CHECK_EQUAL(HsBaGetLuaPresetDirCount(), 1);

    // The prelude runs before the file in one interpreter, so the file's privilege has to come down to the
    // level of the text beside it rather than the other way round.
    RequireConfined(Run(preset.file().c_str(), "sandbox_probe_marker = 1"));
    RequireFull(Run(preset.file().c_str(), nullptr));
}

// An uploaded script must not be promotable: the pool is denied before the preset list is consulted, so a
// caller that can write the directory cannot become the host.
BOOST_AUTO_TEST_CASE(denied_directory_outranks_the_preset_list)
{
    PolicyGuard const guard;
    TempScript const pool("upload_pool");
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("strict", pool.dir().c_str()), 0);
    HsBaAddLuaDeniedDir(pool.dir().c_str());

    // Named as a script file it would be inside a registered preset root, and it is still confined.
    RequireConfined(Run(pool.file().c_str(), nullptr));

    // A directory that is only denied (not listed as a preset) changes nothing about the rest of the list.
    TempScript const host("host_after_denial");
    HsBaAddLuaDeniedDir(host.dir().c_str());
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("strict", host.dir().c_str()), 0);
    RequireConfined(Run(host.file().c_str(), nullptr));
}

// The file domain: a confined run writes where its job was told to work, and nowhere else. The refusal is
// an error the caller can read, and a failed job publishes no output path.
BOOST_AUTO_TEST_CASE(write_file_outside_the_run_is_refused_with_a_reason)
{
    PolicyGuard const guard;
    TempScript const trees("fs_domain");
    const std::filesystem::path out_dir = std::filesystem::path(trees.dir()) / "out";
    std::filesystem::create_directories(out_dir);
    const std::string output_path = (out_dir / "job.gcode").string();
    const std::string escape_path = (std::filesystem::temp_directory_path() / "hsba_lua_cabi_escape.txt").string();
    std::filesystem::remove(escape_path);
    BOOST_CHECK_EQUAL(HsBaSetLuaPolicy("standard", nullptr), 0);

    const std::string outside =
        "function run_pipeline()\n  HsBa.writeFile('" + LuaPath(escape_path) + "', 'x')\n  return 'done'\nend\n";
    Run escaped(nullptr, outside.c_str(), output_path.c_str());
    BOOST_CHECK_EQUAL(escaped.succeeded(), false);
    BOOST_CHECK(escaped.error().find("writeFile blocked by the Lua policy") != std::string::npos);
    BOOST_CHECK(!escaped.published_output());
    std::error_code ec;
    BOOST_CHECK(!std::filesystem::exists(escape_path, ec));

    // The same call inside the run's output directory is exactly what the job already does from C++.
    const std::string inside = "function run_pipeline()\n  HsBa.writeFile('" + LuaPath((out_dir / "note.txt").string()) +
                               "', 'x')\n  return 'done'\nend\n";
    const Run allowed(nullptr, inside.c_str(), output_path.c_str());
    BOOST_CHECK_MESSAGE(allowed.succeeded(), "write inside the run's output directory failed: " << allowed.error());
    BOOST_CHECK(std::filesystem::exists(out_dir / "note.txt", ec));
    std::filesystem::remove(escape_path, ec);
}

BOOST_AUTO_TEST_SUITE_END()
