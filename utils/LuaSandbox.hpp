/** @file LuaSandbox.hpp
 * @brief Process-level Lua security policy, script-source trust classification and the policy-aware
 *        standard-library opener shared by every Lua state creation site.
 * @author HsBa
 *
 * A pipeline run can receive its Lua from two very different places. The host application (the single
 * machine DLL/CLI/module consumer, the samples, the tests) hands over scripts it wrote itself; a network
 * facing service hands over script text and script paths that came from a request body. The first is
 * trusted code, the second is an attacker with the privileges of the server process, because the Lua
 * environment used to be `luaL_openlibs` all the way down (`os.execute`, `io`, `package.loadlib`).
 *
 * This header is the single seam between those two cases. It is deliberately header-only, like
 * LuaNewObject.hpp: the state-creation sites live in `2D/`, `meshmodel/`, `paths/`, `support/` and
 * `LibHsBaSlicer/`, and only some of them link HsBaSlicerUtils, so an out-of-line definition here would
 * add a dependency edge those modules must not take.
 *
 * Two levels decide what a state gets, and they are independent on purpose:
 *   - the process policy, set once by the host through the C ABI (HsBaSetLuaPolicy) and never readable
 *     from a config struct, because a config struct is exactly what a remote caller controls;
 *   - the trust of the script that is about to run in that state, classified from its origin at the
 *     place that creates the state (see ClassifyLuaTrust).
 * A trusted script keeps every library even in a restricted process, which is what lets a deployment keep
 * its own preset pipeline scripts working while request-supplied Lua is confined.
 */
#pragma once
#ifndef HSBA_LUASANDBOX_HPP
#define HSBA_LUASANDBOX_HPP

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <lua.hpp>

#include "base/encoding_convert.hpp"

namespace HsBa::Slicer
{

/**
 * @brief Bits of the Lua environment that a restricted process takes away from untrusted scripts.
 *
 * The values are mirrored by the C ABI (HsBaSetLuaPolicy) and by [lua] policy in restapi.ini, so they
 * stay plain ints rather than an enum class with bitwise operators.
 */
enum LuaPolicyFlags : int
{
    /// @brief Nothing is restricted: the behaviour of every build before this policy existed.
    HSBA_LUA_R_NONE = 0,
    /// @brief Do not open os/io/debug/package (and with them load, require, dofile, loadlib).
    HSBA_LUA_R_STD = 1 << 0,
    /// @brief Confine HsBa.readFile/writeFile to the run's working directories.
    HSBA_LUA_R_FS = 1 << 1,
    /// @brief Confine Zipper/Bit7z AddFile/Save to the run's working directories.
    HSBA_LUA_R_PACK = 1 << 2,
    /// @brief Do not register the SQL adapters or ParamStore into the environment.
    HSBA_LUA_R_DB = 1 << 3,
    /// @brief Do not register the runtime DLL loader (complements the compile time HSBA_NO_DLL_LOADER).
    HSBA_LUA_R_DLL = 1 << 4,
    /// @brief What a REST server uses by default: no shell, no host files, no archive escape.
    HSBA_LUA_R_STANDARD = HSBA_LUA_R_STD | HSBA_LUA_R_FS | HSBA_LUA_R_PACK,
    /// @brief Standard plus the database and plugin-loading surfaces.
    HSBA_LUA_R_STRICT = HSBA_LUA_R_STANDARD | HSBA_LUA_R_DB | HSBA_LUA_R_DLL,
};

/**
 * @brief Whether the Lua about to run in a state was written by the host or handed over by a caller.
 *
 * Ordering matters: Trusted < Untrusted is the "weaker wins" direction, so a run that mixes a preset
 * script file with an inline request body degrades to Untrusted instead of leaking full libraries into
 * the shared state.
 */
enum class LuaTrust : int
{
    Trusted = 0,    ///< Written by the host itself (preset script, sample, test, embedding application).
    Untrusted = 1,  ///< Text or path that arrived from outside the process.
};

/** @brief Absolute registry keys holding the per-state sandbox stamp (integer slots, as in lua_pipeline).
 *
 * They are only reachable from a script through debug.getregistry(), and debug is exactly what the STD
 * bit removes, so an untrusted script cannot rewrite its own confinement.
 */
constexpr int LUA_REG_TRUST = 900001;             ///< integer: LuaTrust of this state
constexpr int LUA_REG_FLAGS = LUA_REG_TRUST + 1;  ///< integer: policy flags that apply to this state
constexpr int LUA_REG_SCOPE = LUA_REG_TRUST + 2;  ///< table: allowed directories (array of strings)

namespace detail
{

/**
 * @brief The policy of one binary image: which bits are on and which directories hold host preset scripts.
 *
 * Written before the first job runs (REST: right after initialize()), read while building every Lua
 * environment. The mutex keeps a reconfiguration from racing a running job's reads.
 *
 * The state of this header is per image, not per process: an inline object here is duplicated into every
 * binary that links the static libraries underneath. In a shared build the copy every pipeline reads is
 * the one inside LibHsBaSlicer (all `lua_State` objects are created there), so a host living in another
 * image - DllHsBaSlicer's C ABI, the REST executable - reaches it through the exported bridge of
 * `LibHsBaSlicer/Extends/lua_pipeline.hpp` rather than configuring a copy nothing consults.
 */
struct LuaPolicyStore
{
    std::mutex mutex;
    int flags = HSBA_LUA_R_NONE;
    std::vector<std::string> preset_dirs;
    std::vector<std::string> denied_dirs;
};

inline LuaPolicyStore& LuaPolicyState()
{
    // NOLINTNEXTLINE(fuchsia-multiple-inheritance) one instance per image, see the header note
    static LuaPolicyStore store;
    return store;
}

/**
 * @brief Lower-case a path for comparison on the platforms whose file systems are case-insensitive.
 */
inline std::string LuaFoldCase(std::string_view text)
{
    std::string out(text);
#if defined(_WIN32)
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#else
    static_cast<void>(text);
#endif
    return out;
}

/**
 * @brief Replace every separator with '/' so a Windows path and a POSIX one compare alike.
 */
inline std::string LuaUniformSeparators(std::string_view text)
{
    std::string out(text);
    std::replace(out.begin(), out.end(), '\\', '/');
    return out;
}

/**
 * @brief Resolve a path for comparison without throwing.
 *
 * canonical() is preferred because it collapses `..` and follows the links that make "inside a
 * directory" a lie, but a path that does not exist yet (an output file, a stale config entry) has to
 * still be comparable, so weakly_canonical() is the fallback and the raw text the last one.
 *
 * Every script path in this project is UTF-8, and on Windows constructing std::filesystem::path from a
 * UTF-8 std::string re-parses it through the ANSI code page, which would both mangle non-ASCII names and
 * make two distinct paths compare equal. utf8_to_path/path_to_utf8 keep the comparison in Unicode.
 *
 * Backslash is uniformed to '/' *before* resolution on every platform, not only folded afterwards: a
 * request can carry a Windows spelling of a path ("preset\\..\\escape.lua") into a POSIX server, and an
 * unresolved backslash would make that name a single file inside the root and flip the containment
 * verdict between platforms. A caller cannot fabricate trust this way - a host file whose real name
 * contained a backslash would only lose its preset match by this normalization, never gain one.
 */
inline std::string LuaCanonForCompare(std::string_view path)
{
    std::error_code ec;
    const std::filesystem::path p = utf8_to_path(LuaUniformSeparators(path));
    auto r = std::filesystem::canonical(p, ec);
    if (ec)
    {
        ec.clear();
        r = std::filesystem::weakly_canonical(p, ec);
    }
    if (ec)
    {
        ec.clear();
        r = p;
    }
    if (r.empty())
    {
        return {};
    }
    // A bare name means "relative to where the process runs", which is the same fallback the domain check
    // uses, so resolve it here rather than leave a name to be compared against a rooted directory.
    // (Not every standard library makes weakly_canonical() absolute, and the two have to agree.)
    if (r.root_name().empty() && r.root_directory().empty())
    {
        const auto cwd = std::filesystem::current_path(ec);
        if (!ec)
        {
            r = cwd / r;
        }
    }
    return LuaUniformSeparators(path_to_utf8(r));
}

/**
 * @brief Copy a ';'/':' separated list of directories into normalized strings.
 *
 * ';' is the separator used by restapi.ini and HSBA_LUA_PRESET_DIRS; ':' is accepted as well because a
 * POSIX deployment tends to write it, and neither appears in a Windows drive prefix that survives
 * canonical() (which is what the entries are turned into before comparison).
 */
inline std::vector<std::string> LuaSplitDirs(std::string_view list)
{
    std::vector<std::string> out;
    std::string_view rest = list;
    while (!rest.empty())
    {
        const size_t pos = rest.find_first_of(";:");
        // A drive letter would be split here, so re-join a single-letter field followed by a bare
        // separator: "D:\LuaScripts" must survive as one entry.
        if (pos != std::string_view::npos && pos == 1 && rest.size() > 2 && (rest[2] == '\\' || rest[2] == '/'))
        {
            const size_t next = rest.find_first_of(";:", 2);
            const std::string_view item = rest.substr(0, next == std::string_view::npos ? rest.size() : next);
            const std::string canon = LuaCanonForCompare(item);
            if (!canon.empty())
            {
                out.push_back(canon);
            }
            rest = next == std::string_view::npos ? std::string_view{} : rest.substr(next + 1);
            continue;
        }
        const std::string_view item = rest.substr(0, pos == std::string_view::npos ? rest.size() : pos);
        const std::string canon = LuaCanonForCompare(item);
        if (!canon.empty())
        {
            out.push_back(canon);
        }
        rest = pos == std::string_view::npos ? std::string_view{} : rest.substr(pos + 1);
    }
    return out;
}

/**
 * @brief Whether `file` resolves to a location at or below `dir`.
 */
inline bool LuaPathWithin(std::string_view file, const std::string& dir)
{
    if (dir.empty())
    {
        return false;
    }
    const std::string f = LuaCanonForCompare(file);
    // Boundary matters: /LuaScriptsEvil must not pass as a child of /LuaScripts.
    if (f.size() < dir.size())
    {
        return false;
    }
    if (LuaFoldCase(std::string_view(f).substr(0, dir.size())) != LuaFoldCase(dir))
    {
        return false;
    }
    return f.size() == dir.size() || f[dir.size()] == '/';
}

/** @brief Snapshot of a directory list taken under the policy mutex. */
inline std::vector<std::string> LuaDirsSnapshot(bool preset)
{
    auto& store = detail::LuaPolicyState();
    std::lock_guard<std::mutex> const lock(store.mutex);
    return preset ? store.preset_dirs : store.denied_dirs;
}

}  // namespace detail

inline void SetLuaPolicy(int flags, const std::vector<std::string>& preset_dirs)
{
    auto& store = detail::LuaPolicyState();
    std::lock_guard<std::mutex> const lock(store.mutex);
    store.flags = flags;
    store.preset_dirs = preset_dirs;
}

/**
 * @brief Set the process-wide Lua policy.
 *
 * Only the host application calls this (the REST server does it once at startup through
 * HsBaSetLuaPolicy). Nothing derived from a request body may reach it: the pipeline config structs are
 * caller controlled and are therefore *not* a policy channel.
 *
 * The preset list is *replaced* by what @p preset_dirs parses to (empty clears it); a caller that only
 * wants to change the flags passes the current GetLuaPresetDirs() result to the other overload.
 *
 * @param flags Bitwise OR of LuaPolicyFlags; HSBA_LUA_R_NONE leaves every environment as it was.
 * @param preset_dirs Host directories whose scripts keep full access (';' separated entries accepted too).
 */
inline void SetLuaPolicy(int flags, std::string_view preset_dirs)
{
    SetLuaPolicy(flags, detail::LuaSplitDirs(preset_dirs));
}

/**
 * @brief Append one host preset directory without replacing the configured list.
 */
inline void AddLuaPresetDir(std::string_view dir)
{
    if (dir.empty())
    {
        return;
    }
    const std::string canon = detail::LuaCanonForCompare(dir);
    auto& store = detail::LuaPolicyState();
    std::lock_guard<std::mutex> const lock(store.mutex);
    if (std::find(store.preset_dirs.begin(), store.preset_dirs.end(), canon) == store.preset_dirs.end())
    {
        store.preset_dirs.push_back(canon);
    }
}

/**
 * @brief Mark a directory as never trusted, whatever the preset list says.
 *
 * The REST upload pool needs this: a client can upload a .lua file and then name its absolute path in
 * pipeline_lua_script, so a directory that only ever holds uploaded bytes must be excluded before the
 * preset check runs.
 */
inline void AddLuaDeniedDir(std::string_view dir)
{
    if (dir.empty())
    {
        return;
    }
    const std::string canon = detail::LuaCanonForCompare(dir);
    auto& store = detail::LuaPolicyState();
    std::lock_guard<std::mutex> const lock(store.mutex);
    if (std::find(store.denied_dirs.begin(), store.denied_dirs.end(), canon) == store.denied_dirs.end())
    {
        store.denied_dirs.push_back(canon);
    }
}

/**
 * @brief The flags currently in force for untrusted scripts.
 */
inline int GetLuaPolicyFlags()
{
    auto& store = detail::LuaPolicyState();
    std::lock_guard<std::mutex> const lock(store.mutex);
    return store.flags;
}

/**
 * @brief The preset directories currently registered.
 */
inline std::vector<std::string> GetLuaPresetDirs()
{
    return detail::LuaDirsSnapshot(true);
}

/**
 * @brief Map a policy name ("open", "standard", "strict", or a decimal flag value) onto flags.
 * @return The flag bits, or -1 when the text names nothing recognised.
 */
inline int ParseLuaPolicyName(std::string_view name)
{
    std::string lower;
    lower.reserve(name.size());
    for (char c : name)
    {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower == "open" || lower == "none" || lower == "off")
    {
        return HSBA_LUA_R_NONE;
    }
    if (lower == "standard" || lower == "default")
    {
        return HSBA_LUA_R_STANDARD;
    }
    if (lower == "strict")
    {
        return HSBA_LUA_R_STRICT;
    }
    if (!lower.empty() && std::all_of(lower.begin(), lower.end(),
                                      [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
    {
        return std::atoi(lower.c_str());
    }
    return -1;
}

/**
 * @brief The canonical name of a flag set, used by [lua] policy and GET /api/health.
 * @return Static literal, safe to keep as a C string.
 */
inline const char* LuaPolicyName(int flags)
{
    if (flags == HSBA_LUA_R_NONE)
    {
        return "open";
    }
    if (flags == HSBA_LUA_R_STRICT)
    {
        return "strict";
    }
    return flags == HSBA_LUA_R_STANDARD ? "standard" : "custom";
}

/**
 * @brief Whether a script path belongs to the host (a preset script) rather than to a caller.
 *
 * A denied directory (the upload pool) always loses, so an uploaded file cannot be promoted by naming it
 * in the preset list.
 */
inline bool IsLuaPresetScript(std::string_view path)
{
    if (path.empty())
    {
        return false;
    }
    for (const auto& denied : detail::LuaDirsSnapshot(false))
    {
        if (detail::LuaPathWithin(path, denied))
        {
            return false;
        }
    }
    for (const auto& dir : detail::LuaDirsSnapshot(true))
    {
        if (detail::LuaPathWithin(path, dir))
        {
            return true;
        }
    }
    return false;
}

/**
 * @brief The shared nesting counter of the preset scopes on the current thread.
 */
inline int& LuaPresetScopeDepth()
{
    // NOLINTNEXTLINE(concurrency-mt-unsafe) one counter per thread, which is the scope's whole meaning
    static thread_local int depth = 0;
    return depth;
}

/**
 * @brief Whether the current thread is inside a LuaPresetScope, i.e. loading text read from a preset file.
 */
inline bool LuaPresetScopeActive()
{
    return LuaPresetScopeDepth() > 0;
}

/**
 * @brief Vouch for Lua text that an outer frame just read out of a host preset file.
 *
 * The file-taking stage entry points (IPath::Save(path, script_file, ...), ImagesPath::Save, ...) read the
 * script themselves and then call the inline overload, which is where the state actually gets built. Without
 * this marker a preset script would be classified by its inline text and lose the exemption its path had
 * already earned. The scope is thread local and the nested call stays on the same thread, including inside
 * the per-layer worker pool, where the whole load-and-run happens in one task.
 */
class LuaPresetScope
{
public:
    /**
     * @brief Enter the scope when `trusted` is true, otherwise stay inert.
     * @param trusted Typically the result of IsLuaPresetScript on the file being read.
     */
    explicit LuaPresetScope(bool trusted) : trusted_(trusted)
    {
        if (trusted_)
        {
            LuaPresetScopeDepth() += 1;
        }
    }

    ~LuaPresetScope()
    {
        if (trusted_)
        {
            LuaPresetScopeDepth() -= 1;
        }
    }

    LuaPresetScope(const LuaPresetScope&) = delete;
    LuaPresetScope& operator=(const LuaPresetScope&) = delete;
    LuaPresetScope(LuaPresetScope&&) = delete;
    LuaPresetScope& operator=(LuaPresetScope&&) = delete;

private:
    bool trusted_ = false;
};

/**
 * @brief Classify the Lua that is about to run in a state, from the arguments the caller already has.
 *
 * Inline text always wins as the weaker source: the prelude and the script file execute in one state, so
 * a request body cannot buy itself full libraries by pairing with a preset path.
 *
 * @param script_path Path handed to the stage, empty when the stage takes inline text only.
 * @param inline_source Inline Lua text handed to the stage, empty when only a path was given.
 * @return LuaTrust::Trusted when the process is unrestricted, when an enclosing LuaPresetScope vouched for
 *         the text, or when the run is path-only and the path is a host preset script; Untrusted otherwise.
 */
inline LuaTrust ClassifyLuaTrust(std::string_view script_path, std::string_view inline_source = {})
{
    if (GetLuaPolicyFlags() == HSBA_LUA_R_NONE)
    {
        return LuaTrust::Trusted;
    }
    if (LuaPresetScopeActive())
    {
        return LuaTrust::Trusted;
    }
    if (!inline_source.empty())
    {
        return LuaTrust::Untrusted;
    }
    return IsLuaPresetScript(script_path) ? LuaTrust::Trusted : LuaTrust::Untrusted;
}

/**
 * @brief The flag bits that apply to one state of the given trust, i.e. what OpenStdLibs took away.
 */
inline int EffectiveLuaFlags(LuaTrust trust)
{
    return trust == LuaTrust::Trusted ? HSBA_LUA_R_NONE : GetLuaPolicyFlags();
}

/**
 * @brief Whether a capability is blocked for a state, for the registration sites that skip a library.
 */
inline bool LuaPolicyBlocked(int flag_bit, LuaTrust trust)
{
    return (EffectiveLuaFlags(trust) & flag_bit) != 0;
}

/**
 * @brief Open the Lua standard libraries that the policy allows for this state, and stamp the state.
 *
 * This is the replacement for luaL_openlibs at every state creation site. A trusted script, or any script
 * in an unrestricted process, gets luaL_openlibs and therefore the exact behaviour it had before.
 *
 * @param L Freshly created Lua state (luaL_newstate), before any binding is registered.
 * @param trust Origin of the script that will run in L.
 */
inline void OpenStdLibs(lua_State* L, LuaTrust trust)
{
    const int flags = EffectiveLuaFlags(trust);
    if ((flags & HSBA_LUA_R_STD) == 0)
    {
        luaL_openlibs(L);
    }
    else
    {
        // The kept half of luaL_openlibs (see linit.c): everything that cannot touch the process.
        // debug and package go with os and io on purpose - package alone can re-require the others out
        // of _LOADED, and debug alone can reach the registry and rewrite upvalues.
        struct LibEntry
        {
            const char* name;
            lua_CFunction opener;
        };
        static const LibEntry kept[] = {
            {"_G", luaopen_base},       {"coroutine", luaopen_coroutine}, {"table", luaopen_table},
            {"string", luaopen_string}, {"math", luaopen_math},
#if LUA_VERSION_NUM >= 503
            {"utf8", luaopen_utf8},
#endif
        };
        for (const auto& lib : kept)
        {
            luaL_requiref(L, lib.name, lib.opener, 1);
            lua_pop(L, 1);
        }
        // load/dofile/loadfile are globals of the base library, not of package, so dropping package alone
        // would leave a confined script able to compile a file the host holds. Taking them out with it is
        // what makes the documented "no load, no dofile, no require" true on every supported Lua.
        static const char* const dropped[] = {"load", "loadfile", "dofile", "loadstring"};
        for (const char* name : dropped)
        {
            lua_pushnil(L);
            lua_setglobal(L, name);
        }
    }

    // Stamp the state so the bindings that take a lua_State* (readFile/writeFile, Zipper) can ask what
    // they are running under without every call site threading a policy argument through their signatures.
    lua_pushinteger(L, static_cast<lua_Integer>(trust == LuaTrust::Untrusted ? 1 : 0));
    lua_seti(L, LUA_REGISTRYINDEX, LUA_REG_TRUST);
    lua_pushinteger(L, static_cast<lua_Integer>(flags));
    lua_seti(L, LUA_REGISTRYINDEX, LUA_REG_FLAGS);
}

/**
 * @brief The policy flags stamped on a state by OpenStdLibs (0 when the state was never stamped).
 */
inline int GetLuaStateFlags(lua_State* L)
{
    lua_geti(L, LUA_REGISTRYINDEX, LUA_REG_FLAGS);
    const int flags = lua_isinteger(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : 0;
    lua_pop(L, 1);
    return flags;
}

/**
 * @brief The trust stamped on a state by OpenStdLibs.
 */
inline LuaTrust GetLuaStateTrust(lua_State* L)
{
    lua_geti(L, LUA_REGISTRYINDEX, LUA_REG_TRUST);
    const bool untrusted = lua_isinteger(L, -1) && lua_tointeger(L, -1) != 0;
    lua_pop(L, 1);
    return untrusted ? LuaTrust::Untrusted : LuaTrust::Trusted;
}

/**
 * @brief Add one directory that files read or written by this state must stay inside.
 *
 * Called where the run actually knows its layout: the custom pipeline registers the parent of
 * output_path, of model_path and of its script file; the packaging stages register the package target.
 */
inline void AddLuaFsScope(lua_State* L, std::string_view dir)
{
    if (dir.empty())
    {
        return;
    }
    const std::string canon = detail::LuaCanonForCompare(dir);
    if (canon.empty())
    {
        return;
    }
    lua_geti(L, LUA_REGISTRYINDEX, LUA_REG_SCOPE);
    if (!lua_istable(L, -1))
    {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_seti(L, LUA_REGISTRYINDEX, LUA_REG_SCOPE);
    }
    const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, -1)) + 1;
    lua_pushstring(L, canon.c_str());
    lua_seti(L, -2, n);
    lua_pop(L, 1);
}

/**
 * @brief Whether a path a script asked to open stays inside the run's confinement.
 *
 * A directory the host registered for this run wins: it is the job's own layout (where its uploaded model
 * and its declared output live), so refusing it would break the run rather than protect the host. Outside
 * of those directories a denied one (the upload pool: it also holds other callers' jobs) is refused, and
 * preset directories are readable but not writable - a host script may be loaded, a run may not overwrite
 * one. With no scope registered at all the process working directory is the confinement, so a run cannot
 * widen itself by simply never calling AddLuaFsScope.
 *
 * Both FS and PACK confine reads and writes together: an archive entry staged from an arbitrary host file
 * is a read, and the archive written out is a write, so a run holding either bit gets the same domain on
 * both halves instead of escaping through the packaging API.
 *
 * @param L The state running the script.
 * @param path Path the script passed to a file-touching binding.
 * @param for_write True for a create/overwrite, false for a read.
 * @return True when the access is allowed.
 */
inline bool IsLuaPathAllowed(lua_State* L, std::string_view path, bool for_write)
{
    const int flags = GetLuaStateFlags(L);
    constexpr int relevant = HSBA_LUA_R_FS | HSBA_LUA_R_PACK;
    if ((flags & relevant) == 0)
    {
        return true;
    }
    if (path.empty())
    {
        return false;
    }
    std::vector<std::string> scopes;
    lua_geti(L, LUA_REGISTRYINDEX, LUA_REG_SCOPE);
    if (lua_istable(L, -1))
    {
        const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, -1));
        for (lua_Integer i = 1; i <= n; ++i)
        {
            lua_geti(L, -1, i);
            if (lua_isstring(L, -1))
            {
                scopes.emplace_back(lua_tostring(L, -1));
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    if (scopes.empty())
    {
        std::error_code ec;
        const auto cwd = std::filesystem::current_path(ec);
        if (!ec)
        {
            scopes.push_back(detail::LuaUniformSeparators(path_to_utf8(cwd)));
        }
    }
    for (const auto& dir : scopes)
    {
        if (detail::LuaPathWithin(path, dir))
        {
            return true;
        }
    }
    for (const auto& denied : detail::LuaDirsSnapshot(false))
    {
        if (detail::LuaPathWithin(path, denied))
        {
            return false;
        }
    }
    if (!for_write)
    {
        for (const auto& dir : detail::LuaDirsSnapshot(true))
        {
            if (detail::LuaPathWithin(path, dir))
            {
                return true;
            }
        }
    }
    return false;
}
}  // namespace HsBa::Slicer

#endif  // !HSBA_LUASANDBOX_HPP
