#include "../api_modules.hpp"
#include "../../executor_types.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;
namespace fs = std::filesystem;

namespace {

static const char* const kBlockedExtensions[] = {
    ".exe", ".scr", ".bat", ".com", ".csh", ".msi", ".vb", ".vbs", ".vbe",
    ".ws", ".wsf", ".wsh", ".ps1", ".py", ".dll", ".cmd", ".lnk", ".pif",
    ".hta", ".jar", ".js", ".jse", ".msc", ".reg", ".inf", ".cpl", ".scf"
};

static const char* const kReservedDeviceNames[] = {
    "CON", "PRN", "AUX", "NUL",
    "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
    "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
};

static std::string to_lower_ascii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

static std::string to_upper_ascii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

static bool is_reserved_or_blocked(const fs::path& rel_path, bool check_ext) {
    const std::string ext = to_lower_ascii(rel_path.extension().string());
    if (check_ext && !ext.empty()) {
        for (const char* bad : kBlockedExtensions) {
            if (ext == bad) {
                return true;
            }
        }
    }

    const std::string stem = to_upper_ascii(rel_path.stem().string());
    for (const char* dev : kReservedDeviceNames) {
        if (stem == dev) {
            return true;
        }
    }

    for (const auto& part : rel_path) {
        if (part == L"..") {
            return true;
        }
    }
    return false;
}

static fs::path workspace_root() {
    if (!g_WorkspaceDir.empty()) {
        return fs::path(g_WorkspaceDir);
    }
    const char* local_app = std::getenv("LOCALAPPDATA");
    return fs::path(local_app ? local_app : ".") / "Potassium" / "workspace";
}

static bool resolve_sandbox_path(lua_State* L, const char* raw_rel, fs::path& out_path, bool check_ext) {
    if (!raw_rel) {
        luaL_error(L, "invalid path");
        return false;
    }

    std::string rel_str(raw_rel);
    if (rel_str.find("..") != std::string::npos || rel_str.find(':') != std::string::npos) {
        luaL_error(L, "attempt to escape workspace directory");
        return false;
    }

    const fs::path root = fs::weakly_canonical(workspace_root());
    std::error_code ec;
    fs::create_directories(root, ec);

    const fs::path rel(rel_str);
    if (rel.is_absolute() || is_reserved_or_blocked(rel, check_ext)) {
        luaL_error(L, "disallowed file path or extension");
        return false;
    }

    const fs::path candidate = fs::weakly_canonical(root / rel, ec);
    const std::wstring root_w = root.wstring();
    const std::wstring cand_w = candidate.wstring();
    if (cand_w.size() < root_w.size() ||
        _wcsnicmp(cand_w.c_str(), root_w.c_str(), root_w.size()) != 0) {
        luaL_error(L, "attempt to escape workspace directory");
        return false;
    }

    out_path = candidate;
    return true;
}

} // namespace

extern int compile_and_load_source(lua_State* L, const std::string& src, const char* chunkname); // 0x18029d0a0
extern void tag_proto_as_executor(void* proto); // 0x1802d0060
extern const char* get_embedded_saveinstance_lua(); // src/lua/saveinstance.lua

// 0x180269110: readfile
int fs_readfile(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, false)) {
        return 0;
    }

    std::ifstream in(target, std::ios::binary);
    if (!in.is_open()) {
        luaL_error(L, "file does not exist");
        return 0;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string content = ss.str();
    lua_pushlstring(L, content.data(), content.size());
    return 1;
}

// 0x18026a100: listfiles
int fs_listfiles(lua_State* L) {
    const char* rel = lua_isstring(L, 1) ? lua_tolstring(L, 1, nullptr) : "";
    fs::path dir;
    if (!resolve_sandbox_path(L, rel, dir, false)) {
        return 0;
    }
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        luaL_error(L, "directory does not exist");
        return 0;
    }

    const fs::path root = fs::weakly_canonical(workspace_root(), ec);
    lua_createtable(L, 0, 0);
    int idx = 1;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        const fs::path rel_entry = fs::relative(entry.path(), root, ec);
        const std::string s = rel_entry.generic_string();
        lua_pushlstring(L, s.data(), s.size());
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

// 0x18026b230: writefile
int fs_writefile(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }

    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, true)) {
        return 0;
    }

    size_t len = 0;
    const char* data = lua_tolstring(L, 2, &len);
    std::error_code ec;
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
    }

    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        luaL_error(L, "failed to open file for writing");
        return 0;
    }
    out.write(data, static_cast<std::streamsize>(len));
    return 0;
}

// 0x18026bfd0: makefolder
int fs_makefolder(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    fs::path dir;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), dir, false)) {
        return 0;
    }
    std::error_code ec;
    if (!fs::create_directories(dir, ec) && !fs::is_directory(dir, ec)) {
        luaL_error(L, "couldn't create directory");
        return 0;
    }
    return 0;
}

// 0x18026c500: appendfile
int fs_appendfile(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }

    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, true)) {
        return 0;
    }
    size_t len = 0;
    const char* data = lua_tolstring(L, 2, &len);
    std::ofstream out(target, std::ios::binary | std::ios::app);
    if (!out.is_open()) {
        luaL_error(L, "failed to open file for appending");
        return 0;
    }
    out.write(data, static_cast<std::streamsize>(len));
    return 0;
}

// 0x18026d400: isfile
int fs_isfile(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, false)) {
        return 0;
    }
    std::error_code ec;
    lua_pushboolean(L, fs::is_regular_file(target, ec) ? 1 : 0);
    return 1;
}

// 0x18026dfc0: isfolder
int fs_isfolder(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, false)) {
        return 0;
    }
    std::error_code ec;
    lua_pushboolean(L, fs::is_directory(target, ec) ? 1 : 0);
    return 1;
}

// 0x18026eb80: delfile
int fs_delfile(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, false)) {
        return 0;
    }
    std::error_code ec;
    if (!fs::is_regular_file(target, ec) || !fs::remove(target, ec)) {
        luaL_error(L, "failed to delete file");
        return 0;
    }
    return 0;
}

// 0x18026f820: delfolder
int fs_delfolder(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, false)) {
        return 0;
    }
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(workspace_root(), ec);
    if (target == root || !fs::is_directory(target, ec)) {
        luaL_error(L, "failed to delete folder");
        return 0;
    }
    fs::remove_all(target, ec);
    return 0;
}

// 0x180270590: loadfile
int fs_loadfile(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    fs::path target;
    if (!resolve_sandbox_path(L, lua_tolstring(L, 1, nullptr), target, false)) {
        return 0;
    }

    std::ifstream in(target, std::ios::binary);
    if (!in.is_open()) {
        luaL_error(L, "file does not exist");
        return 0;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string src = ss.str();

    std::string chunkname;
    if (lua_isstring(L, 2)) {
        chunkname = lua_tolstring(L, 2, nullptr);
    } else {
        chunkname = "@" + target.filename().string();
    }

    if (compile_and_load_source(L, src, chunkname.c_str()) != 0) {
        const char* err = lua_tolstring(L, -1, nullptr);
        std::string err_copy = err ? err : "failed to load file";
        lua_pop(L, 1);
        lua_pushnil(L);
        lua_pushlstring(L, err_copy.data(), err_copy.size());
        return 2;
    }
    return 1;
}

// 0x180271820: dofile
int fs_dofile(lua_State* L) {
    const int loaded = fs_loadfile(L);
    if (loaded == 1 && lua_isfunction(L, -1)) {
        lua_call(L, 0, LUA_MULTRET);
        return lua_gettop(L) - 1;
    }
    if (loaded == 2 && lua_isstring(L, -1)) {
        const char* err = lua_tolstring(L, -1, nullptr);
        luaL_error(L, "%s", err ? err : "dofile failed");
    }
    return 0;
}

// 0x180272850: saveinstance
int fs_saveinstance(lua_State* L) {
    const char* embedded_src = get_embedded_saveinstance_lua();
    if (!embedded_src || !*embedded_src) {
        luaL_error(L, "saveinstance payload unavailable");
        return 0;
    }

    const int argc = lua_gettop(L);
    if (compile_and_load_source(L, embedded_src, "@saveinstance") != 0) {
        const char* err = lua_tolstring(L, -1, nullptr);
        luaL_error(L, "%s", err ? err : "failed to compile saveinstance");
        return 0;
    }

    // Spawn via Roblox task.spawn(closure, ...)
    lua_getfield(L, LUA_GLOBALSINDEX, "task");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "spawn");
        lua_remove(L, -2);
        lua_insert(L, argc + 1);
        for (int i = 1; i <= argc; ++i) {
            lua_pushvalue(L, i);
        }
        lua_call(L, argc + 1, 0);
    } else {
        lua_pop(L, 1);
        for (int i = 1; i <= argc; ++i) {
            lua_pushvalue(L, i);
        }
        lua_call(L, argc, 0);
    }
    return 0;
}

} // namespace open_potassium::apis
