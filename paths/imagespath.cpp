/** @file imagespath.cpp
 * @brief Implementation of image-package path output and its Lua-driven save/serialize.
 * @author HsBa
 */
#include "imagespath.hpp"

#include <format>
#include <fstream>
#include <sstream>

#include "utils/LuaNewObject.hpp"
#include "utils/LuaSandbox.hpp"
#include <lua.hpp>

#include "base/encoding_convert.hpp"
#include "base/error.hpp"
#include "cipher/LuaAdapter.hpp"
#include "cipher/encoder.hpp"
#include "fileoperator/LuaAdapter.hpp"
#include "fileoperator/bit7z_zipper.hpp"
#include "fileoperator/zipper.hpp"

namespace HsBa::Slicer
{
ImagesPath::ImagesPath(std::string_view config_file, std::string_view config_str,
                       const std::vector<std::function<void(double, std::string_view)>>& callbacks)
    : config_{.path = std::string{config_file}, .configStr = std::string{config_str}}, callbacks_{callbacks}
{
}

void ImagesPath::AddImage(std::string_view path, std::string_view image_str)
{
    images_.emplace(std::string{path}, std::string{image_str});
}

void ImagesPath::Save(const std::filesystem::path& path) const
{
    Zipper zipper;
    for (const auto& callback : callbacks_)
    {
        zipper += callback;
    }
    zipper.AddByteFile(config_.path, config_.configStr);
    for (const auto& [path, image] : images_)
    {
        zipper.AddByteFile(path, image);
    }
    // Zipper::Save expects a UTF-8 archive path, so re-encode the native path as UTF-8 instead of
    // path.string() (the ANSI-code-page narrow form on Windows, which corrupts non-ASCII names).
    zipper.Save(path_to_utf8(path));
}

void ImagesPath::Save(const std::filesystem::path& path, std::string_view script,
                      const std::function<void(lua_State*)>& lua_reg) const
{
    auto L = MakeUniqueLuaState();
    if (!L)
    {
        throw RuntimeError("Lua init failed");
    }
    OpenStdLibs(L.get(), ClassifyLuaTrust({}, script));
    // The archive this call was asked to produce is the run's own output, so its directory belongs to the
    // confinement; a confined script may stage entries into it but not reach past it.
    AddLuaFsScope(L.get(), path_to_utf8(path.parent_path()));
    // register helpers
    RegisterLuaZipper(L.get());
    Cipher::RegisterLuaCipher(L.get());
#ifdef HSBA_USE_BIT7Z
    RegisterLuaBit7zZipper(L.get());
#endif
    // call user-provided registrar (if any)
    if (lua_reg)
    {
        lua_reg(L.get());
    }

    // push config global
    lua_newtable(L.get());
    lua_pushstring(L.get(), config_.path.c_str());
    lua_setfield(L.get(), -2, "path");
    lua_pushstring(L.get(), config_.configStr.c_str());
    lua_setfield(L.get(), -2, "configStr");
    lua_setglobal(L.get(), "config");

    // push images table
    lua_newtable(L.get());
    int idx = 1;
    for (const auto& [p, img] : images_)
    {
        lua_newtable(L.get());
        lua_pushstring(L.get(), p.c_str());
        lua_setfield(L.get(), -2, "path");
        lua_pushlstring(L.get(), img.data(), img.size());
        lua_setfield(L.get(), -2, "data");
        lua_rawseti(L.get(), -2, idx);
        ++idx;
    }
    lua_setglobal(L.get(), "images");

    // push output path (UTF-8, so a Lua Zipper.Save call receives a non-mangled path on Windows)
    lua_pushstring(L.get(), path_to_utf8(path).c_str());
    lua_setglobal(L.get(), "output_path");

    if (script.empty())
    {
        return;
    }

    int const loadStatus = luaL_loadbuffer(L.get(), script.data(), script.size(), "ImagesPathSaveScript");
    if (loadStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua load error: {}", err));
    }
    int const callStatus = lua_pcall(L.get(), 0, LUA_MULTRET, 0);
    if (callStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua runtime error: {}", err));
    }
    // if returned string, write to output_path
    int const nret = lua_gettop(L.get());
    if (nret > 0 && lua_isstring(L.get(), -1))
    {
        size_t len = 0;
        const char* s = lua_tolstring(L.get(), -1, &len);
        std::ofstream ofs(path, std::ios::binary);
        if (!ofs)
        {
            throw RuntimeError("Failed to open output file: " + path.string());
        }
        ofs.write(s, static_cast<std::streamsize>(len));
    }
}

void ImagesPath::Save(const std::filesystem::path& path, std::string_view script, std::string_view funcName,
                      const std::function<void(lua_State*)>& lua_reg) const
{
    std::string script_copy(script);
    // set funcName global and call same
    auto L = MakeUniqueLuaState();
    if (!L)
    {
        throw RuntimeError("Lua init failed");
    }
    OpenStdLibs(L.get(), ClassifyLuaTrust({}, script));
    // The archive this call was asked to produce is the run's own output, so its directory belongs to the
    // confinement, exactly as in the overload above.
    AddLuaFsScope(L.get(), path_to_utf8(path.parent_path()));
    RegisterLuaZipper(L.get());
    Cipher::RegisterLuaCipher(L.get());
#ifdef HSBA_USE_BIT7Z
    RegisterLuaBit7zZipper(L.get());
#endif
    if (lua_reg)
    {
        lua_reg(L.get());
    }

    // push config
    lua_newtable(L.get());
    lua_pushstring(L.get(), config_.path.c_str());
    lua_setfield(L.get(), -2, "path");
    lua_pushstring(L.get(), config_.configStr.c_str());
    lua_setfield(L.get(), -2, "configStr");
    lua_setglobal(L.get(), "config");
    // push images
    lua_newtable(L.get());
    int idx = 1;
    for (const auto& [p, img] : images_)
    {
        lua_newtable(L.get());
        lua_pushstring(L.get(), p.c_str());
        lua_setfield(L.get(), -2, "path");
        lua_pushlstring(L.get(), img.data(), img.size());
        lua_setfield(L.get(), -2, "data");
        lua_rawseti(L.get(), -2, idx);
        ++idx;
    }
    lua_setglobal(L.get(), "images");
    // push path and funcName
    lua_pushstring(L.get(), path_to_utf8(path).c_str());
    lua_setglobal(L.get(), "output_path");
    // expose funcName as a global, mirroring ToString(script, funcName, lua_reg)
    lua_pushlstring(L.get(), funcName.data(), funcName.size());
    lua_setglobal(L.get(), "funcName");

    int const loadStatus =
        luaL_loadbuffer(L.get(), script_copy.data(), script_copy.size(), "ImagesPathSaveScriptWithFunc");
    if (loadStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua load error: {}", err));
    }
    int const callStatus = lua_pcall(L.get(), 0, LUA_MULTRET, 0);
    if (callStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua runtime error: {}", err));
    }
    int const nret = lua_gettop(L.get());
    if (nret > 0 && lua_isstring(L.get(), -1))
    {
        size_t len = 0;
        const char* s = lua_tolstring(L.get(), -1, &len);
        std::ofstream ofs(path, std::ios::binary);
        if (!ofs)
        {
            throw RuntimeError("Failed to open output file: " + path.string());
        }
        ofs.write(s, static_cast<std::streamsize>(len));
    }
}

void ImagesPath::Save(const std::filesystem::path& path, const std::filesystem::path& script_file,
                      std::string_view funcName, const std::function<void(lua_State*)>& lua_reg) const
{
    // The text read below is handed to the inline overload, which is where the state is built; vouch for it
    // here so a host preset script keeps its full environment.
    const LuaPresetScope preset_scope(IsLuaPresetScript(script_file.string()));
    std::ifstream const ifs(script_file, std::ios::binary);
    if (!ifs)
    {
        throw RuntimeError("Failed to open Lua script file: " + script_file.string());
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    std::string const script = oss.str();
    Save(path, std::string_view{script}, funcName, lua_reg);
}

std::string ImagesPath::ToString(std::string_view script, const std::function<void(lua_State*)>& lua_reg) const
{
    if (script.empty())
    {
        return ToString();
    }

    auto L = MakeUniqueLuaState();
    if (!L)
    {
        throw RuntimeError("Lua init failed");
    }
    OpenStdLibs(L.get(), ClassifyLuaTrust({}, script));
    // register helpers
    Cipher::RegisterLuaCipher(L.get());
    if (lua_reg)
    {
        lua_reg(L.get());
    }

    // push config global
    lua_newtable(L.get());
    lua_pushstring(L.get(), config_.path.c_str());
    lua_setfield(L.get(), -2, "path");
    lua_pushstring(L.get(), config_.configStr.c_str());
    lua_setfield(L.get(), -2, "configStr");
    lua_setglobal(L.get(), "config");

    // push images table
    lua_newtable(L.get());
    int idx = 1;
    for (const auto& [p, img] : images_)
    {
        lua_newtable(L.get());
        lua_pushstring(L.get(), p.c_str());
        lua_setfield(L.get(), -2, "path");
        lua_pushlstring(L.get(), img.data(), img.size());
        lua_setfield(L.get(), -2, "data");
        lua_rawseti(L.get(), -2, idx);
        ++idx;
    }
    lua_setglobal(L.get(), "images");

    int const loadStatus = luaL_loadbuffer(L.get(), script.data(), script.size(), "ImagesPathToStringScript");
    if (loadStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua load error: {}", err));
    }
    int const callStatus = lua_pcall(L.get(), 0, LUA_MULTRET, 0);
    if (callStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua runtime error: {}", err));
    }
    int const nret = lua_gettop(L.get());
    if (nret > 0 && lua_isstring(L.get(), -1))
    {
        size_t len = 0;
        const char* s = lua_tolstring(L.get(), -1, &len);
        return std::string(s, len);
    }
    return ToString();
}

std::string ImagesPath::ToString(const std::string_view script, const std::string_view funcName,
                                 const std::function<void(lua_State*)>& lua_reg) const
{
    std::string script_copy(script);
    if (script_copy.empty())
    {
        return ToString();
    }

    auto L = MakeUniqueLuaState();
    if (!L)
    {
        throw RuntimeError("Lua init failed");
    }
    OpenStdLibs(L.get(), ClassifyLuaTrust({}, script));
    Cipher::RegisterLuaCipher(L.get());
    if (lua_reg)
    {
        lua_reg(L.get());
    }
    // push config
    lua_newtable(L.get());
    lua_pushstring(L.get(), config_.path.c_str());
    lua_setfield(L.get(), -2, "path");
    lua_pushstring(L.get(), config_.configStr.c_str());
    lua_setfield(L.get(), -2, "configStr");
    lua_setglobal(L.get(), "config");
    // push images
    lua_newtable(L.get());
    int idx = 1;
    for (const auto& [p, img] : images_)
    {
        lua_newtable(L.get());
        lua_pushstring(L.get(), p.c_str());
        lua_setfield(L.get(), -2, "path");
        lua_pushlstring(L.get(), img.data(), img.size());
        lua_setfield(L.get(), -2, "data");
        lua_rawseti(L.get(), -2, idx);
        ++idx;
    }
    lua_setglobal(L.get(), "images");
    // push funcName
    lua_pushlstring(L.get(), funcName.data(), funcName.size());
    lua_setglobal(L.get(), "funcName");

    int const loadStatus =
        luaL_loadbuffer(L.get(), script_copy.data(), script_copy.size(), "ImagesPathToStringScriptWithFunc");
    if (loadStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua load error: {}", err));
    }
    int const callStatus = lua_pcall(L.get(), 0, LUA_MULTRET, 0);
    if (callStatus != LUA_OK)
    {
        std::string err = lua_tostring(L.get(), -1);
        throw RuntimeError(std::format("-- Lua runtime error: {}", err));
    }
    int const nret = lua_gettop(L.get());
    if (nret > 0 && lua_isstring(L.get(), -1))
    {
        size_t len = 0;
        const char* s = lua_tolstring(L.get(), -1, &len);
        return std::string(s, len);
    }
    return ToString();
}

std::string ImagesPath::ToString(const std::filesystem::path& script_file, const std::string_view funcName,
                                 const std::function<void(lua_State*)>& lua_reg) const
{
    const LuaPresetScope preset_scope(IsLuaPresetScript(script_file.string()));
    std::ifstream const ifs(script_file, std::ios::binary);
    if (!ifs)
    {
        throw RuntimeError("Failed to open Lua script file: " + script_file.string());
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    std::string const script = oss.str();
    return ToString(std::string_view{script}, funcName, lua_reg);
}

std::string ImagesPath::ToString() const
{
    for (const auto& callback : callbacks_)
    {
        callback(0.0, "save as string, no use callback");
    }
    std::ostringstream oss;
    oss << "#" << config_.path << "\n";
    oss << config_.configStr << "\n";
    for (const auto& [path, image] : images_)
    {
        oss << "#" << path << "\n";
        oss << Cipher::Encoder::base64_decode_to_string(image) << "\n";
    }
    return oss.str();
}


}  // namespace HsBa::Slicer