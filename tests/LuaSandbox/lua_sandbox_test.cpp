/** @file lua_sandbox_test.cpp
 * @brief Behaviour of the policy-aware standard-library opener and of the file-domain check, on real Lua
 *        states.
 * @author HsBa
 *
 * OpenStdLibs replaces 27 `luaL_openlibs` calls, so this is where the two halves of the design get their
 * evidence: that a confined state really is missing the libraries (not merely missing a wrapper around
 * them), and that nothing else changed. The dangerous part of the first claim is the bypass - `package`
 * alone can re-require `io` out of `_LOADED`, and `debug` alone can reach the registry and rewrite an
 * upvalue - which is why the kept set is asserted by name and the removed set by effect.
 *
 * The state is created exactly the way the pipeline sites create it (luaL_newstate, then OpenStdLibs with
 * a classification), so a regression in either the opener or the stamp the bindings later read shows up
 * here instead of inside a REST job.
 */
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#define BOOST_TEST_MODULE LuaSandboxTest
#include <boost/test/included/unit_test.hpp>

#include <lua.hpp>

#include "utils/LuaSandbox.hpp"

using namespace HsBa::Slicer;

namespace
{
/** @brief Save and restore the process policy: it is global, and these cases flip it constantly. */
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

/** @brief A fresh state with the policy applied for the given script origin. */
class State
{
public:
    explicit State(LuaTrust trust) : L_(luaL_newstate())
    {
        BOOST_TEST_REQUIRE(L_ != nullptr);
        OpenStdLibs(L_, trust);
    }

    /// @brief A state built without OpenStdLibs, i.e. one the policy never stamped.
    State() : L_(luaL_newstate()) { BOOST_TEST_REQUIRE(L_ != nullptr); }

    ~State()
    {
        if (L_ != nullptr)
        {
            lua_close(L_);
        }
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    lua_State* get() const { return L_; }

    /** @brief Run an expression that must succeed and hand back its first result as text. */
    std::string Eval(const std::string& expression)
    {
        const std::string code = "return (" + expression + ")";
        BOOST_TEST_REQUIRE(luaL_loadstring(L_, code.c_str()) == LUA_OK);
        if (lua_pcall(L_, 0, 1, 0) != LUA_OK)
        {
            const std::string err = lua_tostring(L_, -1) ? lua_tostring(L_, -1) : "unknown error";
            lua_pop(L_, 1);
            BOOST_FAIL("chunk failed: " << err << "  << " << expression);
        }
        std::string out;
        if (lua_isboolean(L_, -1))
        {
            out = lua_toboolean(L_, -1) ? "true" : "false";
        }
        else if (lua_isstring(L_, -1))
        {
            out = lua_tostring(L_, -1);
        }
        else if (lua_isnil(L_, -1))
        {
            out = "nil";
        }
        else
        {
            out = std::string(lua_typename(L_, lua_type(L_, -1)));
        }
        lua_pop(L_, 1);
        return out;
    }

    /** @brief Run a chunk and report whether it failed, capturing the message. */
    bool Fails(const std::string& chunk, std::string* error = nullptr)
    {
        const std::string code = "return (" + chunk + ")";
        if (luaL_loadstring(L_, code.c_str()) != LUA_OK)
        {
            Capture(error);
            lua_pop(L_, 1);
            return true;
        }
        if (lua_pcall(L_, 0, 0, 0) != LUA_OK)
        {
            Capture(error);
            lua_pop(L_, 1);
            return true;
        }
        return false;
    }

private:
    void Capture(std::string* error)
    {
        if (error != nullptr)
        {
            *error = lua_tostring(L_, -1) ? lua_tostring(L_, -1) : "";
        }
    }

    lua_State* L_ = nullptr;
};

/**
 * @brief One throwaway directory holding one file, so a case can name a directory that is not the shared
 *        temporary root.
 *
 * The domain checks compare against directories, so the fixtures must have distinct parents - two files
 * side by side in temp_directory_path() would make a preset root and a denied root the same path.
 */
class TempTree
{
public:
    explicit TempTree(const std::string& tag, const std::string& file_name = "payload.bin")
    {
        static int counter = 0;
        const auto dir =
            std::filesystem::temp_directory_path() / ("hsba_lua_sandbox_" + tag + "_" + std::to_string(counter++));
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir / "sub");
        const auto file = dir / file_name;
        std::ofstream(file) << "payload";
        dir_ = dir;
        file_ = file;
    }

    ~TempTree()
    {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }

    TempTree(const TempTree&) = delete;
    TempTree& operator=(const TempTree&) = delete;

    std::string dir() const { return dir_.string(); }
    std::string file() const { return file_.string(); }
    std::string nested() const { return (dir_ / "sub" / "deep.bin").string(); }
    std::string sibling_outside() const { return (dir_.parent_path() / "hsba_lua_sandbox_stranger.bin").string(); }

private:
    std::filesystem::path dir_;
    std::filesystem::path file_;
};
}  // namespace

BOOST_AUTO_TEST_SUITE(lua_sandbox)

// The default is the pre-policy behaviour, for both origins: a single machine consumer that never installs
// a policy must not notice that this header exists.
BOOST_AUTO_TEST_CASE(unrestricted_process_keeps_every_library_for_every_origin)
{
    PolicyFixture const restore;
    SetLuaPolicy(HSBA_LUA_R_NONE, std::vector<std::string>{});

    for (const LuaTrust trust : {LuaTrust::Trusted, LuaTrust::Untrusted})
    {
        State L(trust);
        for (const char* lib : {"os", "io", "debug", "package"})
        {
            BOOST_CHECK_EQUAL(L.Eval(std::string("type(") + lib + ")"), "table");
        }
        BOOST_CHECK_EQUAL(L.Eval("type(require)"), "function");
        BOOST_CHECK_EQUAL(L.Eval("type(load)"), "function");
        BOOST_CHECK_EQUAL(GetLuaStateFlags(L.get()), HSBA_LUA_R_NONE);
    }
}

// A confined state loses the four libraries and, with them, everything that hangs off them: `require`,
// `load` and `dofile` exist only because package's loader group puts them into _G.
BOOST_AUTO_TEST_CASE(restricted_untrusted_state_has_no_shell_or_file_access)
{
    PolicyFixture const restore;
    SetLuaPolicy(HSBA_LUA_R_STANDARD, std::vector<std::string>{});

    State L(LuaTrust::Untrusted);
    for (const char* lib : {"os", "io", "debug", "package"})
    {
        BOOST_CHECK_EQUAL(L.Eval(std::string("rawget(_G, '") + lib + "') == nil"), "true");
    }
    BOOST_CHECK_EQUAL(L.Eval("rawget(_G, 'require') == nil"), "true");
    BOOST_CHECK_EQUAL(L.Eval("rawget(_G, 'load') == nil"), "true");
    BOOST_CHECK_EQUAL(L.Eval("rawget(_G, 'loadstring') == nil"), "true");
    BOOST_CHECK_EQUAL(L.Eval("rawget(_G, 'dofile') == nil"), "true");

    // Asking for the removed library is an error and not a silent nil: there is no path back to io.open.
    std::string err;
    BOOST_CHECK(L.Fails("require('io')", &err));
    BOOST_CHECK(err.find("attempt to call a nil value") != std::string::npos);

    // The kept half is intact, so ordinary pipeline scripts keep working.
    BOOST_CHECK_EQUAL(L.Eval("type(table)"), "table");
    BOOST_CHECK_EQUAL(L.Eval("type(string)"), "table");
    BOOST_CHECK_EQUAL(L.Eval("type(math)"), "table");
    BOOST_CHECK_EQUAL(L.Eval("type(coroutine)"), "table");
    BOOST_CHECK_EQUAL(L.Eval("type(_G)"), "table");
    BOOST_CHECK_EQUAL(L.Eval("math.floor(2.7)"), "2");
    BOOST_CHECK_EQUAL(L.Eval("string.rep('ab', 2)"), "abab");
    BOOST_CHECK_EQUAL(L.Eval("select('#', pcall(function() return 1 end))"), "2");

    // The stamp is what a binding with only a lua_State* reads, and it must say "confined".
    BOOST_CHECK_EQUAL(GetLuaStateFlags(L.get()), HSBA_LUA_R_STANDARD);
    BOOST_CHECK(GetLuaStateTrust(L.get()) == LuaTrust::Untrusted);
}

// A trusted script in a restricted process is the exemption, not a hole in it: the state simply carries no
// flags, so every library and every binding behaves as it did before the policy existed.
BOOST_AUTO_TEST_CASE(restricted_trusted_state_is_the_unmodified_environment)
{
    PolicyFixture const restore;
    SetLuaPolicy(HSBA_LUA_R_STRICT, std::vector<std::string>{});

    State L(LuaTrust::Trusted);
    for (const char* lib : {"os", "io", "debug", "package", "coroutine", "utf8"})
    {
        BOOST_CHECK_EQUAL(L.Eval(std::string("type(") + lib + ")"), "table");
    }
    BOOST_CHECK_EQUAL(L.Eval("type(require)"), "function");
    BOOST_CHECK_EQUAL(GetLuaStateFlags(L.get()), HSBA_LUA_R_NONE);
    BOOST_CHECK(GetLuaStateTrust(L.get()) == LuaTrust::Trusted);

    // Reachable through the C API, invisible to the script: without debug the registry cannot be edited
    // from a confined chunk, so the confinement is not something a script can negotiate.
    State untrusted(LuaTrust::Untrusted);
    std::string err;
    BOOST_CHECK(untrusted.Fails("debug.getregistry()", &err));
    BOOST_CHECK(GetLuaStateFlags(untrusted.get()) == HSBA_LUA_R_STRICT);
}

// A state nobody stamped (created by host code outside the pipeline sites) is read as unrestricted, which
// is the direction that keeps an embedding application working.
BOOST_AUTO_TEST_CASE(unstamped_state_reads_as_unrestricted)
{
    PolicyFixture const restore;
    SetLuaPolicy(HSBA_LUA_R_STRICT, std::vector<std::string>{});

    State bare;
    BOOST_CHECK_EQUAL(GetLuaStateFlags(bare.get()), HSBA_LUA_R_NONE);
    BOOST_CHECK(GetLuaStateTrust(bare.get()) == LuaTrust::Trusted);
    // With no flags on the state, the file domain check lets everything through.
    TempTree const tree("unstamped");
    BOOST_CHECK(IsLuaPathAllowed(bare.get(), tree.sibling_outside(), true));
}

// The file domain is confined only while the state carries one of the two bits, and the directories the
// host registered for this run - never the script - are what it may reach.
BOOST_AUTO_TEST_CASE(file_domain_follows_the_registered_scopes)
{
    PolicyFixture const restore;
    TempTree const job("job");
    TempTree const stranger("stranger");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, std::vector<std::string>{});

    State L(LuaTrust::Untrusted);
    AddLuaFsScope(L.get(), job.dir());
    BOOST_CHECK(IsLuaPathAllowed(L.get(), job.file(), true));
    BOOST_CHECK(IsLuaPathAllowed(L.get(), job.file(), false));
    BOOST_CHECK(IsLuaPathAllowed(L.get(), job.nested(), true));  // subdirectories of a scope, not yet created
    BOOST_CHECK(!IsLuaPathAllowed(L.get(), stranger.file(), true));
    BOOST_CHECK(!IsLuaPathAllowed(L.get(), stranger.file(), false));
    BOOST_CHECK(!IsLuaPathAllowed(L.get(), "", false));
    BOOST_CHECK(!IsLuaPathAllowed(L.get(), "../escape.bin", true));

    // Without the FS/PACK bits the same state is unconstrained: the packaging stages keep their behaviour.
    SetLuaPolicy(HSBA_LUA_R_STD, std::vector<std::string>{});
    State std_only(LuaTrust::Untrusted);
    AddLuaFsScope(std_only.get(), job.dir());
    BOOST_CHECK(IsLuaPathAllowed(std_only.get(), stranger.file(), true));

    // PACK alone confines both halves: an archive entry staged from a host file is a read, the written
    // archive is a write, and a run holding either bit gets the same domain on both.
    SetLuaPolicy(HSBA_LUA_R_PACK, std::vector<std::string>{});
    State pack_only(LuaTrust::Untrusted);
    AddLuaFsScope(pack_only.get(), job.dir());
    BOOST_CHECK(!IsLuaPathAllowed(pack_only.get(), stranger.file(), false));
    BOOST_CHECK(!IsLuaPathAllowed(pack_only.get(), stranger.file(), true));
    BOOST_CHECK(IsLuaPathAllowed(pack_only.get(), job.file(), false));
}

// With no scope registered the process directory is the confinement, so a run cannot widen itself by
// simply never calling AddLuaFsScope.
BOOST_AUTO_TEST_CASE(absent_scopes_fall_back_to_the_working_directory)
{
    PolicyFixture const restore;
    TempTree const tree("cwd");
    SetLuaPolicy(HSBA_LUA_R_FS, std::vector<std::string>{});

    State L(LuaTrust::Untrusted);
    std::error_code ec;
    const auto cwd = std::filesystem::current_path(ec);
    BOOST_REQUIRE(!ec);
    const std::string inside = (cwd / "layer_output.bin").string();
    BOOST_CHECK(IsLuaPathAllowed(L.get(), inside, true));
    BOOST_CHECK(!IsLuaPathAllowed(L.get(), tree.file(), true));
    // A relative path is resolved against that same directory.
    BOOST_CHECK(IsLuaPathAllowed(L.get(), "layer_output.bin", true));
}

// Host preset directories are readable (that is what loading a preset module means) and never writable, so
// a confined run cannot replace a script the host will trust on the next launch. A directory the host
// registered for this job outranks a denial: it is the job's own layout.
BOOST_AUTO_TEST_CASE(preset_roots_are_read_only_and_registered_dirs_win)
{
    PolicyFixture const restore;
    TempTree const preset("preset", "host_script.lua");
    TempTree const upload("upload_pool");
    SetLuaPolicy(HSBA_LUA_R_STANDARD, preset.dir());
    AddLuaDeniedDir(upload.dir());

    // A denied directory the host registered for this run stays reachable: the job's own uploaded model and
    // its declared output are where the run was told to work, and refusing them would break the job.
    State L(LuaTrust::Untrusted);
    AddLuaFsScope(L.get(), upload.dir());
    BOOST_CHECK(IsLuaPathAllowed(L.get(), upload.file(), true));
    BOOST_CHECK(IsLuaPathAllowed(L.get(), upload.file(), false));

    // Without that registration the denial holds, and a preset root is readable but not writable.
    State bare(LuaTrust::Untrusted);
    BOOST_CHECK(!IsLuaPathAllowed(bare.get(), upload.file(), false));
    BOOST_CHECK(!IsLuaPathAllowed(bare.get(), upload.file(), true));
    BOOST_CHECK(IsLuaPathAllowed(bare.get(), preset.file(), false));
    BOOST_CHECK(!IsLuaPathAllowed(bare.get(), preset.file(), true));

    // A trusted state carries no flags, so the domain does not apply to it at all.
    State host(LuaTrust::Trusted);
    BOOST_CHECK(IsLuaPathAllowed(host.get(), upload.file(), true));
}

// A confined script can still do its job: the pipeline surface is the HsBa table the host registers, and
// what the policy takes away is the host process, not the work.
BOOST_AUTO_TEST_CASE(confined_script_runs_ordinary_lua)
{
    PolicyFixture const restore;
    SetLuaPolicy(HSBA_LUA_R_STRICT, std::vector<std::string>{});

    State L(LuaTrust::Untrusted);
    BOOST_CHECK_EQUAL(L.Eval("table.concat({ 'a', 'b' }, '')"), "ab");
    BOOST_CHECK_EQUAL(L.Eval("pcall(function() return 1 + 1 end)"), "true");
    BOOST_CHECK_EQUAL(L.Eval("(function() local t = {} for i = 1, 10 do t[i] = i end return #t end)()"), "10");
    std::string err;
    BOOST_CHECK(L.Fails("os.execute('echo x')", &err));
    BOOST_CHECK(err.find("os") != std::string::npos);
    BOOST_CHECK(L.Fails("io.open('x')", &err));
    BOOST_CHECK(L.Fails("load('return 1')", &err));
    BOOST_CHECK(L.Fails("package.loadlib('x', 'y')", &err));
}

BOOST_AUTO_TEST_SUITE_END()
