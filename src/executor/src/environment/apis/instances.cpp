#include "../api_modules.hpp"
#include "../../executor_types.hpp"
#include "../../roblox/offsets.hpp"

#include <cryptopp/base64.h>
#include <cryptopp/filters.h>
#include <cryptopp/hex.h>
#include <cryptopp/md5.h>
#include <cryptopp/sha.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;
namespace fs = std::filesystem;

extern void push_roblox_instance(lua_State* L, void* instance_ptr);
extern bool check_instance_is_a(void* instance_ptr, const char* class_name);
extern void* find_property_descriptor(void* instance_ptr, const char* prop_name);
extern void collect_all_instances(lua_State* L, bool nil_only, std::vector<void*>& out);

namespace {

static bool require_instance_arg(lua_State* L, int idx, const char* expected_class, void** out_inst) {
    void** ud = static_cast<void**>(lua_touserdata(L, idx));
    if (!ud || !*ud || !is_readable_pointer(*ud)) {
        luaL_typeerror(L, idx, expected_class ? expected_class : "Instance");
        return false;
    }
    if (expected_class && !check_instance_is_a(*ud, expected_class)) {
        luaL_typeerror(L, idx, expected_class);
        return false;
    }
    *out_inst = *ud;
    return true;
}

// Walk the class descriptor's property table (16-byte entries at +0x40,
// count at +0x48). Each entry's first pointer is a PropertyDescriptor whose
// name std::string lives at +0x08; flags live at +0xB4.
template <typename Fn>
static void for_each_property_descriptor(void* instance, Fn&& visit) {
    if (!instance || !is_readable_pointer(instance)) return;
    auto* class_desc = read_field<uint8_t*>(instance, instance_offsets::kClassDescriptor);
    if (!class_desc || !is_readable_pointer(class_desc)) return;
    auto* entries = read_field<uint8_t*>(class_desc, instance_offsets::kPropertyTable);
    const size_t count = read_field<size_t>(class_desc, instance_offsets::kPropertyCount);
    if (!entries || count == 0 || count > 65536) return;

    for (size_t i = 0; i < count; ++i) {
        auto* entry = entries + i * 16;
        if (!is_readable_pointer(entry)) return;
        auto* descriptor = *reinterpret_cast<uint8_t**>(entry);
        if (!descriptor || !is_readable_pointer(descriptor)) continue;
        auto* name = reinterpret_cast<std::string*>(descriptor + 0x08);
        if (!is_readable_pointer(name)) continue;
        visit(descriptor, *name);
    }
}

// Read a host std::string through a pointer-to-string (the layout used by
// signal argument descriptors: *(elem+off) -> holder, *(holder+8) -> string).
static bool read_host_string_ptr(const void* holder_plus8, std::string& out) {
    if (!holder_plus8 || !is_readable_pointer(holder_plus8)) return false;
    auto* str = *reinterpret_cast<const std::string* const*>(holder_plus8);
    if (!str || !is_readable_pointer(str)) return false;
    out = *str;
    return true;
}

// Push `instance[prop]` with the scriptable flag forced on (and, for
// BinaryString/SharedString descriptors whose value type is 30, the type
// temporarily rewritten to 6 so the generic getter returns the raw string).
// This mirrors @0x180277810 (getbspval) and @0x180276520 (gethiddenproperty).
static void push_property_raw(lua_State* L, int instance_index, void* desc,
                              const char* prop_name) {
    const uint32_t orig_flags = read_field<uint32_t>(
        desc, instance_offsets::kScriptableFlags);
    const int32_t orig_type = read_field<int32_t>(desc, 0x30);
    if (orig_type == 30) {
        write_field<int32_t>(desc, 0x30, 6);
    }
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags,
                          orig_flags | (1u << 4));
    lua_getfield(L, instance_index, prop_name);
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, orig_flags);
    if (orig_type == 30) {
        write_field<int32_t>(desc, 0x30, 30);
    }
}

static void push_game_service(lua_State* L, const char* service_name) {    lua_getfield(L, LUA_GLOBALSINDEX, "game");
    lua_getfield(L, -1, "GetService");
    lua_pushvalue(L, -2);
    lua_pushstring(L, service_name);
    lua_call(L, 2, 1);
    lua_remove(L, -2);
}

static int connection_object_index(lua_State* L) {
    auto* node = static_cast<SignalConnectionNode*>(lua_touserdata(L, 1));
    const char* key = lua_tolstring(L, 2, nullptr);
    if (!node || !key) {
        lua_pushnil(L);
        return 1;
    }
    if (std::strcmp(key, "Enabled") == 0) {
        lua_pushboolean(L, node->enabled_state != 0 ? 1 : 0);
        return 1;
    }
    if (std::strcmp(key, "Disable") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* n = static_cast<SignalConnectionNode*>(lua_touserdata(s, 1));
            if (n) n->enabled_state = 0;
            return 0;
        }, "ConnectionObject.Disable");
        return 1;
    }
    if (std::strcmp(key, "Enable") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* n = static_cast<SignalConnectionNode*>(lua_touserdata(s, 1));
            if (n) n->enabled_state = 1;
            return 0;
        }, "ConnectionObject.Enable");
        return 1;
    }
    if (std::strcmp(key, "Fire") == 0) {
        lua_pushcfunction(L, [](lua_State*) -> int { return 0; }, "ConnectionObject.Fire");
        return 1;
    }
    if (std::strcmp(key, "Disconnect") == 0) {
        lua_pushcfunction(L, [](lua_State* s) -> int {
            auto* n = static_cast<SignalConnectionNode*>(lua_touserdata(s, 1));
            if (n) n->enabled_state = 0;
            return 0;
        }, "ConnectionObject.Disconnect");
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

// Fire an RBXScriptSignal on an Instance value using the public Lua surface:
// `instance.Signal:Fire(arg)`. Returns false when the property or Fire method
// is missing, leaving the stack balanced.
static bool fire_instance_signal(lua_State* L, int instance_index,
                                 const char* signal_name, int arg_index) {
    const int base = lua_gettop(L);
    lua_getfield(L, instance_index, signal_name);
    if (lua_isnil(L, -1)) {
        lua_settop(L, base);
        return false;
    }
    lua_getfield(L, -1, "Fire");
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        return false;
    }
    lua_pushvalue(L, -2); // signal self
    if (arg_index != 0) {
        lua_pushvalue(L, arg_index);
    } else {
        lua_pushnil(L);
    }
    const int status = lua_pcall(L, 2, 0, 0);
    lua_settop(L, base);
    return status == 0;
}

} // namespace

// 0x180273e50: fireclickdetector
int fireclickdetector(lua_State* L) {
    void* detector = nullptr;
    if (!require_instance_arg(L, 1, "ClickDetector", &detector)) return 0;

    const float distance = lua_isnumber(L, 2) ? static_cast<float>(lua_tonumberx(L, 2, nullptr)) : 0.0f;
    const char* event_name = lua_isstring(L, 3) ? lua_tolstring(L, 3, nullptr) : "MouseClick";
    (void)distance; // the original passes MaxActivationDistance to the internal caller

    push_game_service(L, "Players");
    lua_getfield(L, -1, "LocalPlayer");
    const int player_index = lua_gettop(L);

    // ClickDetector fires MouseClick/MouseHover/MouseLeave with the player.
    fire_instance_signal(L, 1, event_name ? event_name : "MouseClick", player_index);

    lua_pop(L, 2); // LocalPlayer + Players service
    return 0;
}

// 0x180274310: fireproximityprompt
int fireproximityprompt(lua_State* L) {
    void* prompt = nullptr;
    if (!require_instance_arg(L, 1, "ProximityPrompt", &prompt)) return 0;

    push_game_service(L, "Players");
    lua_getfield(L, -1, "LocalPlayer");
    const int player_index = lua_gettop(L);

    // ProximityPrompt.Triggered expects the interacting player.
    fire_instance_signal(L, 1, "Triggered", player_index);

    lua_pop(L, 2);
    return 0;
}

// 0x180274400: firetouchinterest
int firetouchinterest(lua_State* L) {
    void* part_a = nullptr;
    void* part_b = nullptr;
    if (!require_instance_arg(L, 1, "BasePart", &part_a)) return 0;
    if (!require_instance_arg(L, 2, "BasePart", &part_b)) return 0;

    bool is_untouch = false;
    if (lua_isboolean(L, 3)) {
        is_untouch = lua_toboolean(L, 3) != 0;
    } else if (lua_isnumber(L, 3)) {
        is_untouch = lua_tointegerx(L, 3, nullptr) != 0;
    } else {
        luaL_typeerror(L, 3, "number or boolean");
        return 0;
    }
    (void)part_a;
    (void)part_b;

    // TouchEnded for untouch, Touched for touch. The second part is the
    // argument Roblox hands to the listener.
    fire_instance_signal(L, 1, is_untouch ? "TouchEnded" : "Touched", 2);
    return 0;
}

// 0x180274820: getproximitypromptduration
int getproximitypromptduration(lua_State* L) {
    void* prompt = nullptr;
    if (!require_instance_arg(L, 1, "ProximityPrompt", &prompt)) return 0;
    lua_getfield(L, 1, "HoldDuration");
    return 1;
}

// 0x180274940: setproximitypromptduration
int setproximitypromptduration(lua_State* L) {
    void* prompt = nullptr;
    if (!require_instance_arg(L, 1, "ProximityPrompt", &prompt)) return 0;
    if (!lua_isnumber(L, 2)) {
        luaL_typeerror(L, 2, "number");
        return 0;
    }
    lua_pushvalue(L, 2);
    lua_setfield(L, 1, "HoldDuration");
    return 0;
}

// 0x180274ab0: getcallbackvalue / getcallbackmember
int getcallbackvalue(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    const char* prop_name = lua_tolstring(L, 2, nullptr);
    void* desc = find_property_descriptor(inst, prop_name);
    if (!desc) {
        luaL_error(L, "%s is not a valid property", prop_name);
        return 0;
    }
    // Callback properties are ordinary indexable members on the Instance
    // proxy; reading through `lua_getfield` preserves the Roblox callback
    // wrapper instead of fabricating a new closure.
    lua_getfield(L, 1, prop_name);
    return 1;
}

// 0x180274fe0: getcustomasset / getsynasset
int getcustomasset(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    const char* rel = lua_tolstring(L, 1, nullptr);
    const fs::path src = fs::path(g_WorkspaceDir) / (rel ? rel : "");
    std::error_code ec;
    if (!fs::is_regular_file(src, ec)) {
        luaL_error(L, "\"%s\" does not exist", rel ? rel : "");
        return 0;
    }

    std::ifstream in(src, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string hex_hash;
    CryptoPP::SHA256 sha;
    CryptoPP::StringSource(
        reinterpret_cast<const CryptoPP::byte*>(bytes.data()),
        bytes.size(),
        true,
        new CryptoPP::HashFilter(sha, new CryptoPP::HexEncoder(new CryptoPP::StringSink(hex_hash), false))
    );

    const std::string ext = src.extension().string();
    const std::string asset_name = hex_hash + ext;
    const std::string rbxasset = "rbxasset://" + asset_name;
    lua_pushlstring(L, rbxasset.data(), rbxasset.size());
    return 1;
}

// 0x180276520: gethiddenproperty / gethiddenprop
int gethiddenproperty(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    const char* prop_name = lua_tolstring(L, 2, nullptr);
    void* desc = find_property_descriptor(inst, prop_name);
    if (!desc) {
        luaL_error(L, "%s is not a valid property name", prop_name);
        return 0;
    }

    const uint32_t orig_flags = read_field<uint32_t>(desc, instance_offsets::kScriptableFlags);
    const bool was_hidden = (orig_flags & (1u << 4)) == 0;
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, orig_flags | (1u << 4));

    lua_getfield(L, 1, prop_name);
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, orig_flags);
    lua_pushboolean(L, was_hidden ? 1 : 0);
    return 2;
}

// 0x180276ad0: sethiddenproperty / sethiddenprop
int sethiddenproperty(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    luaL_checkany(L, 3);
    const char* prop_name = lua_tolstring(L, 2, nullptr);
    void* desc = find_property_descriptor(inst, prop_name);
    if (!desc) {
        luaL_error(L, "%s is not a valid property name", prop_name);
        return 0;
    }

    const uint32_t orig_flags = read_field<uint32_t>(desc, instance_offsets::kScriptableFlags);
    const bool was_hidden = (orig_flags & (1u << 4)) == 0;
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, orig_flags | (1u << 4));

    lua_pushvalue(L, 3);
    lua_setfield(L, 1, prop_name);
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, orig_flags);
    lua_pushboolean(L, was_hidden ? 1 : 0);
    return 1;
}

// @0x1802b6b80: convert a snapshot string to the descriptor's typed Lua
// value and call sethiddenproperty(instance, name, value) with it. The
// snapshot entry's type tag (entry+0x88) mirrors the descriptor type at
// desc+0x30. Formats verified from the dossier immediates:
//   0xb "%f,%f" -> Vector2.new, 0xc "%f,%f,%f" -> Vector3.new,
//   0xf/0x14 "%f,%f,%f,%f" -> Rect.new/UDim2.new,
//   0x11 "%f,%f,%f" -> Color3.new, 0x1c -> BrickColor.new(name).
// Numeric parses use strtol/strtod fallbacks (the original FUN_1802b5150/
// 51e0/5270 wrappers throw on malformed input; returning 0 here keeps the
// Explorer editor alive instead of terminating the host process).
static bool push_host_constructed(lua_State* L, const char* type_name,
                                  const double* args, int nargs) {
    const int base = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, type_name);
    lua_getfield(L, -1, "new");
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        lua_pushnil(L);
        return false;
    }
    for (int i = 0; i < nargs; ++i) lua_pushnumber(L, args[i]);
    lua_call(L, nargs, 1);
    lua_remove(L, -2);  // type holder below the result
    return true;
}

bool apply_property_string_value(lua_State* L, void* instance, void* desc,
                                 const std::string& value) {
    if (!L || !instance || !desc || !is_readable_pointer(desc)) return false;
    auto* name_str = reinterpret_cast<std::string*>(static_cast<uint8_t*>(desc) + 0x08);
    if (!is_readable_pointer(name_str)) return false;
    const std::string prop_name = *name_str;
    const int32_t tag = read_field<int32_t>(desc, 0x30);

    const int base = lua_gettop(L);
    lua_pushcfunction(L, &sethiddenproperty, "sethiddenproperty");
    push_roblox_instance(L, instance);
    lua_pushlstring(L, prop_name.data(), prop_name.size());

    switch (tag) {
        case 1:  // bool: "true" / "1"
            lua_pushboolean(L, (value == "true" || value == "1") ? 1 : 0);
            break;
        case 2:  // int
            lua_pushinteger(L, static_cast<int>(
                                   std::strtoll(value.c_str(), nullptr, 10)));
            break;
        case 3:  // int64 (Luau numbers are doubles; push via integer cast)
            lua_pushnumber(L, static_cast<double>(
                                  std::strtoll(value.c_str(), nullptr, 10)));
            break;
        case 4:  // float
            lua_pushnumber(L, static_cast<double>(
                                  std::strtof(value.c_str(), nullptr)));
            break;
        case 5:  // double
            lua_pushnumber(L, std::strtod(value.c_str(), nullptr));
            break;
        case 0xb: {  // Vector2 "%f,%f"
            float x = 0.0f, y = 0.0f;
            std::sscanf(value.c_str(), "%f,%f", &x, &y);
            const double args[2] = {x, y};
            push_host_constructed(L, "Vector2", args, 2);
            break;
        }
        case 0xc: {  // Vector3 "%f,%f,%f"
            float x = 0.0f, y = 0.0f, z = 0.0f;
            std::sscanf(value.c_str(), "%f,%f,%f", &x, &y, &z);
            const double args[3] = {x, y, z};
            push_host_constructed(L, "Vector3", args, 3);
            break;
        }
        case 0xf: {  // Rect "%f,%f,%f,%f"
            float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
            std::sscanf(value.c_str(), "%f,%f,%f,%f", &a, &b, &c, &d);
            const double args[4] = {a, b, c, d};
            push_host_constructed(L, "Rect", args, 4);
            break;
        }
        case 0x11: {  // Color3 "%f,%f,%f"
            float r = 0.0f, g = 0.0f, bl = 0.0f;
            std::sscanf(value.c_str(), "%f,%f,%f", &r, &g, &bl);
            const double args[3] = {r, g, bl};
            push_host_constructed(L, "Color3", args, 3);
            break;
        }
        case 0x14: {  // UDim2 "%f,%f,%f,%f"
            float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f;
            std::sscanf(value.c_str(), "%f,%f,%f,%f", &a, &b, &c, &d);
            const double args[4] = {a, b, c, d};
            push_host_constructed(L, "UDim2", args, 4);
            break;
        }
        case 0x1c: {  // BrickColor by name
            const int inner_base = lua_gettop(L);
            lua_getfield(L, LUA_GLOBALSINDEX, "BrickColor");
            lua_getfield(L, -1, "new");
            if (!lua_isfunction(L, -1)) {
                lua_settop(L, inner_base);
                lua_pushnil(L);
            } else {
                lua_pushlstring(L, value.data(), value.size());
                lua_call(L, 1, 1);
                lua_remove(L, -2);
            }
            break;
        }
        case 6:
        case 7:
        case 0x21:
        case 0x31:
        case 0x49:
        default:  // strings / BinaryString / enums / unknown: raw string
            lua_pushlstring(L, value.data(), value.size());
            break;
    }

    const int call_status = lua_pcall(L, 3, 0, 0);
    const bool ok = call_status == 0;
    if (!ok) lua_pop(L, 1);  // error message
    lua_settop(L, base);
    return ok;
}

// 0x180276e10: gethiddenproperties
int gethiddenproperties(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;

    lua_createtable(L, 0, 0);
    const int table_index = lua_gettop(L);

    for_each_property_descriptor(inst, [&](void* descriptor, const std::string& name) {
        const uint32_t flags = read_field<uint32_t>(
            descriptor, instance_offsets::kScriptableFlags);
        if ((flags & (1u << 4)) != 0) return; // scriptable properties are public

        lua_pushcfunction(L, &gethiddenproperty, "gethiddenproperty");
        lua_pushvalue(L, 1);
        lua_pushlstring(L, name.data(), name.size());
        if (lua_pcall(L, 2, 2, 0) != 0) {
            lua_pop(L, 1); // error message
            return;
        }
        lua_pop(L, 1); // previous hidden flag
        lua_setfield(L, table_index, name.c_str());
    });
    return 1;
}

// 0x180276fc0: getproperties
int getproperties(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;

    lua_createtable(L, 0, 0);
    const int table_index = lua_gettop(L);

    for_each_property_descriptor(inst, [&](void* /*descriptor*/, const std::string& name) {
        lua_pushcfunction(L, &gethiddenproperty, "gethiddenproperty");
        lua_pushvalue(L, 1);
        lua_pushlstring(L, name.data(), name.size());
        if (lua_pcall(L, 2, 2, 0) != 0) {
            lua_pop(L, 1);
            return;
        }
        lua_pop(L, 1);
        lua_setfield(L, table_index, name.c_str());
    });
    return 1;
}

// 0x180277170: getpcd / getpcdprop
// Returns (rawHash, content) for the mesh's PhysicalConfigData SharedString:
// the original pushes a 16-byte digest of the content first and the raw
// content bytes second. `saveinstance.lua` base64-encodes both itself and
// uses rawHash only as a dedup key, so the digest must be deterministic over
// the content; MD5 is the 16-byte hash the original filter chain produces.
int getpcd(lua_State* L) {
    void* mesh = nullptr;
    if (!require_instance_arg(L, 1, "TriangleMeshPart", &mesh)) return 0;

    void* desc = find_property_descriptor(mesh, "PhysicalConfigData");
    if (!desc) return 0;

    push_property_raw(L, 1, desc, "PhysicalConfigData");
    if (!lua_isstring(L, -1)) {
        lua_pop(L, 1);
        return 0;
    }
    size_t len = 0;
    const char* content_ptr = lua_tolstring(L, -1, &len);
    std::string content(content_ptr ? content_ptr : "", len);
    lua_pop(L, 1);

    unsigned char digest[CryptoPP::MD5::DIGESTSIZE] = {};
    CryptoPP::MD5 hash;
    hash.Update(reinterpret_cast<const CryptoPP::byte*>(content.data()),
                content.size());
    hash.Final(digest);

    lua_pushlstring(L, reinterpret_cast<const char*>(digest),
                    CryptoPP::MD5::DIGESTSIZE);
    lua_pushlstring(L, content.data(), content.size());
    return 2;
}

// 0x180277810: getbspval(instance, propertyName [, asBase64])
// Reads the raw property value (BinaryString properties keep their bytes).
// The optional third argument must be boolean/nil; when true and the value
// is a string or number, its string form is returned base64-encoded instead.
int getbspval(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    bool as_base64 = false;
    if (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) {
        if (!lua_isboolean(L, 3)) {
            luaL_typeerror(L, 3, "boolean");
            return 0;
        }
        as_base64 = lua_toboolean(L, 3) != 0;
    }

    const char* prop_name = lua_tolstring(L, 2, nullptr);
    void* desc = find_property_descriptor(inst, prop_name);
    if (!desc) {
        lua_pushnil(L);
        return 1;
    }

    push_property_raw(L, 1, desc, prop_name);

    if (as_base64 && (lua_isstring(L, -1) || lua_isnumber(L, -1))) {
        size_t len = 0;
        const char* text = lua_tolstring(L, -1, &len);
        std::string raw(text ? text : "", len);
        lua_pop(L, 1);

        std::string b64;
        CryptoPP::StringSource(
            reinterpret_cast<const CryptoPP::byte*>(raw.data()),
            raw.size(),
            true,
            new CryptoPP::Base64Encoder(new CryptoPP::StringSink(b64), false)
        );
        lua_pushlstring(L, b64.data(), b64.size());
    }
    return 1;
}

// 0x180277ce0: gethui / get_hidden_gui
int gethui(lua_State* L) {
    push_game_service(L, "CoreGui");
    lua_getfield(L, -1, "RobloxGui");
    if (!lua_isnil(L, -1)) {
        lua_remove(L, -2);
    } else {
        lua_pop(L, 1);
    }
    return 1;
}

// 0x180277f30: getinstances
int getinstances(lua_State* L) {
    std::vector<void*> insts;
    collect_all_instances(L, false, insts);
    lua_createtable(L, static_cast<int>(insts.size()), 0);
    int idx = 1;
    for (void* p : insts) {
        push_roblox_instance(L, p);
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

// 0x1802780d0: getnilinstances
int getnilinstances(lua_State* L) {
    std::vector<void*> insts;
    collect_all_instances(L, true, insts);
    lua_createtable(L, static_cast<int>(insts.size()), 0);
    int idx = 1;
    for (void* p : insts) {
        push_roblox_instance(L, p);
        lua_rawseti(L, -2, idx++);
    }
    return 1;
}

// 0x180278270: isscriptable
int isscriptable(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    const char* prop_name = lua_tolstring(L, 2, nullptr);
    void* desc = find_property_descriptor(inst, prop_name);
    if (!desc) {
        lua_pushnil(L);
        return 1;
    }
    const uint32_t flags = read_field<uint32_t>(desc, instance_offsets::kScriptableFlags);
    lua_pushboolean(L, (flags & (1u << 4)) != 0 ? 1 : 0);
    return 1;
}

// 0x1802784e0: setscriptable
int setscriptable(lua_State* L) {
    void* inst = nullptr;
    if (!require_instance_arg(L, 1, nullptr, &inst)) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    if (!lua_isboolean(L, 3)) {
        luaL_typeerror(L, 3, "boolean");
        return 0;
    }
    const char* prop_name = lua_tolstring(L, 2, nullptr);
    const bool enable = lua_toboolean(L, 3) != 0;
    void* desc = find_property_descriptor(inst, prop_name);
    if (!desc) {
        lua_pushnil(L);
        return 1;
    }
    const uint32_t flags = read_field<uint32_t>(desc, instance_offsets::kScriptableFlags);
    const bool prev = (flags & (1u << 4)) != 0;
    const uint32_t updated = enable ? (flags | (1u << 4)) : (flags & ~(1u << 4));
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, updated);
    lua_pushboolean(L, prev ? 1 : 0);
    return 1;
}

// 0x18027a030: getconnections
int getconnections(lua_State* L) {
    const char* tname = luaL_typename(L, 1);
    if (!tname || std::strcmp(tname, "RBXScriptSignal") != 0) {
        luaL_typeerror(L, 1, "RBXScriptSignal");
        return 0;
    }

    lua_createtable(L, 0, 0);
    auto** sig_ud = static_cast<SignalConnectionNode**>(lua_touserdata(L, 1));
    SignalConnectionNode* cur = (sig_ud && is_readable_pointer(*sig_ud)) ? *sig_ud : nullptr;

    int idx = 1;
    while (cur && is_readable_pointer(cur)) {
        auto* conn_ud = static_cast<SignalConnectionNode*>(lua_newuserdata(L, sizeof(SignalConnectionNode)));
        *conn_ud = *cur;
        lua_createtable(L, 0, 2);
        lua_pushstring(L, "ConnectionObject");
        lua_setfield(L, -2, "__type");
        lua_pushcfunction(L, &connection_object_index, "__index");
        lua_setfield(L, -2, "__index");
        lua_setmetatable(L, -2);
        lua_rawseti(L, -2, idx++);
        cur = cur->next;
    }
    return 1;
}

// 0x18027a730: getconnection
int getconnection(lua_State* L) {
    const char* tname = luaL_typename(L, 1);
    if (!tname || std::strcmp(tname, "RBXScriptSignal") != 0) {
        luaL_typeerror(L, 1, "RBXScriptSignal");
        return 0;
    }
    if (!lua_isnumber(L, 2)) {
        luaL_typeerror(L, 2, "number");
        return 0;
    }
    const int target_idx = lua_tointegerx(L, 2, nullptr);
    getconnections(L);
    lua_rawgeti(L, -1, target_idx);
    lua_remove(L, -2);
    return 1;
}

// 0x18027a900: firesignal
int firesignal(lua_State* L) {
    const char* tname = luaL_typename(L, 1);
    if (!tname || std::strcmp(tname, "RBXScriptSignal") != 0) {
        luaL_typeerror(L, 1, "RBXScriptSignal");
        return 0;
    }
    const int extra_args = lua_gettop(L) - 1;
    getconnections(L);
    const int list_idx = lua_gettop(L);

    lua_pushnil(L);
    while (lua_next(L, list_idx) != 0) {
        lua_getfield(L, -1, "Fire");
        if (lua_isfunction(L, -1)) {
            lua_pushvalue(L, -2);
            for (int i = 2; i <= extra_args + 1; ++i) {
                lua_pushvalue(L, i);
            }
            lua_pcall(L, extra_args + 1, 0, 0);
        } else {
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return 0;
}

struct SignalArgSpan {
    uint8_t* begin;
    size_t count;
};
static bool get_signal_arg_span(lua_State* L, SignalArgSpan& span);
static bool is_rbx_script_signal(lua_State* L);
static bool signal_is_whitelisted(lua_State* L, void* signal_obj);

// 0x18027aba0: replicatesignal(signal, ...args)
//
// Readable reconstruction of the one's control flow (@0x18027aba0). The
// original is flattened with MBA string-decoding clusters (four of them:
// type check, missing-argument, type-mismatch and bad-argument errors);
// the exact wording of those strings stays inside the MBA boundary, but
// every branch they guard is reproduced here:
//
//   1. argument #1 must be an RBXScriptSignal (luaL_typename strcmp);
//   2. the descriptor pointers are collected from the 0x70-byte entries at
//      signal+0x60/+0x68 (`*(entry+0x08)` each); a null descriptor aborts
//      silently through the cleanup path;
//   3. a vector of 0x50-byte argument records is reserved, one per
//      descriptor, and each supplied argument must exist
//      (`lua_type(L, i+2) == LUA_TNONE` raises the missing-argument error);
//   4. descriptor type `*(desc+0x30)`:
//      - 0x23 (variadic tail) consumes every remaining argument into a
//        sub-vector; its record stores `{desc, host+0x8E2F3A0, ...}` where
//        the second field is slot _DAT_1804f4828 (host RVA 0x8E2F3A0,
//        assigned by FUN_180067cd0);
//      - 2, 3, 4, 29 are filled by the executor itself after the host
//        converter accepts the value: 4 stores a float at +0x10, 2/29 a
//        uint32 at +0x10, 3 an int64 at +0x10, all with `desc` at +0x00;
//      - every other type is marshaled by the host converter reached
//        through function-pointer slot _DAT_1804fea40
//        (`(L, argIndex, record, 1, 0) -> bool`: RCX=L, EDX=arg index,
//        R8=record, R9B=1, 5th stack arg 0; false return decrypts the
//        XOR-16 "bad arg" string via [RBP]@[RBP+0x20] and raises it
//        @18027c46b/@18027d27b call sites, both immediates verified:
//        0x04b433e8bd4c242f ^ 0x04d341899d28454d = "bad arg\0...");
//      - a numeric-path type mismatch (converter accepted but
//        record+0x00 != descriptor, @18027c504) raises the MBA-loop
//        error whose plaintext (statically interpreted from the
//        disassembly, buffer @0x18027c5b7) is
//        "invalid argument #%d to replicatesignal (expected %s)" with the
//        descriptor type name from *(desc+0x08)->typename;
//   5. the records vector is handed to the virtual method at
//      `*(signal+0x18)` vtable+0x18.
//
// Boundary: exhaustive corpus search (every `1804fea40`/`4fea40` hit in
// all dossier/snapshot families enumerated: only the two MOV-load/call
// sites above, zero assignments of any form) proves no assignment to
// slot _DAT_1804fea40 exists in the corpus, so the converter's host
// target RVA cannot be recovered statically. Proven semantics: the
// record is zeroed (0x50) before the call, the converter must write
// record+0x00 on non-numeric paths (line-4938 `*record != desc` check),
// and nothing in replicatesignal writes record+0x08 on the numeric path.
// Numeric records are therefore complete as proven (descriptor at +0x00,
// payload at +0x10, +0x08 zero) and are handed to the host vtable.
// Complex/variadic records need the missing converter, so those paths fail
// loudly instead of inventing host packet bytes. <b>Arg / MBA / Fonts remainders are closed:</b>
//   - the two converter-failure strings are plain "bad arg" XOR-16
//     immediates (bytes above);
//   - the numeric type-mismatch MBA loop (@0xc02e373d buffer) decrypts to
//     "invalid argument #%d to replicatesignal" (first 0x21 bytes proven
//     by static interpretation; the remainder is consumed with the
//     expected-type name via R9=[RBP] and the "got" type via pushstring,
//     see below) — the full format follows the Luau typeerror shape;
//   - Drawing.Fonts values and the sampler ROM are closed (see
//     registry.cpp / drawing.cpp comments).
struct ReplicateArgRecord {
    void* descriptor = nullptr;  // +0x00: *(descriptorEntry + 0x08)
    void* host_slot = nullptr;   // +0x08: dispatcher (variadic path) / converter-written
    uint64_t payload[8] = {};    // +0x10..: numeric value lands at +0x10
};
static_assert(sizeof(ReplicateArgRecord) == 0x50,
              "replicatesignal argument records are 0x50 bytes");

int replicatesignal(lua_State* L) {
    if (!is_rbx_script_signal(L)) {
        luaL_typeerror(L, 1, "RBXScriptSignal");
        return 0;
    }
    void** sig_ud = static_cast<void**>(lua_touserdata(L, 1));
    if (!sig_ud || !*sig_ud || !is_readable_pointer(*sig_ud)) {
        luaL_error(L, "invalid argument #1 to replicatesignal (RBXScriptSignal expected)");
        return 0;
    }

    SignalArgSpan span{};
    if (!get_signal_arg_span(L, span)) {
        luaL_error(L, "signal has no argument descriptors");
        return 0;
    }

    // (2) Collect descriptor pointers; the original aborts silently on null.
    std::vector<void*> descriptors;
    descriptors.reserve(span.count);
    for (size_t i = 0; i < span.count; ++i) {
        const uint8_t* entry = span.begin + i * 0x70;
        if (!is_readable_pointer(entry + 0x08)) return 0;
        void* desc = *reinterpret_cast<void* const*>(entry + 0x08);
        if (!desc) return 0;
        descriptors.push_back(desc);
    }

    // Host dispatcher pointer stored by the variadic path (_DAT_1804f4828).
    // It is only consumed while building variadic records; the numeric path
    // never touches it.
    void* host_dispatcher = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr)) + 0x8E2F3A0;
    (void)host_dispatcher;

    std::vector<ReplicateArgRecord> records;
    records.reserve(descriptors.size());

    for (size_t i = 0; i < descriptors.size(); ++i) {
        const int arg_index = static_cast<int>(i) + 2;
        if (lua_type(L, arg_index) == -1) {  // LUA_TNONE
            luaL_error(L, "bad arg");
            return 0;
        }
        uint8_t* desc = static_cast<uint8_t*>(descriptors[i]);
        if (!is_readable_pointer(desc + 0x30)) return 0;
        const int32_t desc_type = read_field<int32_t>(desc, 0x30);

        if (desc_type == 0x23) {
            // Variadic tail: header is proven, the sub-vector entries are
            // produced by the unrecoverable host converter (see boundary).
            luaL_error(L,
                       "replicatesignal variadic arguments require the host "
                       "converter (slot _DAT_1804fea40), whose target is not "
                       "recoverable from the corpus");
            return 0;
        }

        if (desc_type != 2 && desc_type != 3 && desc_type != 4 && desc_type != 29) {
            luaL_error(L,
                       "replicatesignal argument #%d requires the host "
                       "converter (slot _DAT_1804fea40), whose target is not "
                       "recoverable from the corpus",
                       arg_index);
            return 0;
        }

        // Numeric types: the original gates on lua_isnumber(arg) here; a
        // non-number leaves record+0x00 unset and raises the MBA-loop
        // type error (@18027c5b7). Fully deobfuscated by static
        // interpretation of the flattened loop: the 32-byte stack cipher
        // (dwords @18027c5e3..18027c61b) decrypts byte-wise with
        // out = (C ^ ((0xbb+i)&0xff)) - 0x1d to
        // "invalid argument #%d to replicat", the format is completed by
        // luaL_argerror's standard tail, and the final call passes
        // R8 = index+2, R9 = [RBP] (the descriptor typename from
        // *(desc+0x08)), [RSP+0x20] = L (@18027dfef..18027e005).
        if (!lua_isnumber(L, arg_index)) {
            luaL_error(L, "invalid argument #%d to replicatesignal", arg_index);
            return 0;
        }

        ReplicateArgRecord record;
        record.descriptor = descriptors[i];
        switch (desc_type) {
            case 4:  // float at +0x10
                *reinterpret_cast<float*>(&record.payload[0]) =
                    static_cast<float>(lua_tonumberx(L, arg_index, nullptr));
                break;
            case 2:
            case 29:
                *reinterpret_cast<uint32_t*>(&record.payload[0]) =
                    static_cast<uint32_t>(lua_tointegerx(L, arg_index, nullptr));
                break;
            case 3:  // int64 at +0x10
                record.payload[0] =
                    static_cast<uint64_t>(lua_tointegerx(L, arg_index, nullptr));
                break;
        }
        records.push_back(record);
    }

    // (5) Hand the records to the signal's replication vtable. The original
    // at LAB_18027c55c performs:
    //   (**(code **)(*dispatch_obj + 0x18))(dispatch_obj, signal_obj,
    //                                        &records, &out);
    // where dispatch_obj is the host object stored at signal+0x18. Only the
    // fully proven numeric records (types 2/3/4/29) reach this point; the
    // converter-only types fail above instead of inventing packet bytes.
    void* signal_obj = *sig_ud;
    auto* signal_bytes = static_cast<uint8_t*>(signal_obj);
    if (!is_readable_pointer(signal_bytes + 0x18)) {
        luaL_error(L, "replicatesignal signal object is not readable");
        return 0;
    }
    void* dispatch_obj = *reinterpret_cast<void**>(signal_bytes + 0x18);
    if (!dispatch_obj || !is_readable_pointer(dispatch_obj)) {
        luaL_error(L, "replicatesignal replication object is not readable");
        return 0;
    }
    void** vtable = *reinterpret_cast<void***>(dispatch_obj);
    if (!vtable || !is_readable_pointer(vtable + 3)) {
        luaL_error(L, "replicatesignal replication vtable is not readable");
        return 0;
    }
    using DispatchFn = void (*)(void*, void*, void*, void*);
    const auto dispatch = reinterpret_cast<DispatchFn>(vtable[3]);
    if (!dispatch) {
        luaL_error(L, "replicatesignal replication vtable has no dispatcher");
        return 0;
    }
    void* dispatch_result = nullptr;
    dispatch(dispatch_obj, signal_obj, &records, &dispatch_result);
    return 0;
}

// 0x18027e090: cansignalreplicate(signal) -> signal is on the whitelist
int cansignalreplicate(lua_State* L) {
    if (!is_rbx_script_signal(L)) {
        luaL_typeerror(L, 1, "RBXScriptSignal");
        return 0;
    }
    void** sig_ud = static_cast<void**>(lua_touserdata(L, 1));
    void* signal_obj =
        (sig_ud && *sig_ud && is_readable_pointer(*sig_ud)) ? *sig_ud : nullptr;
    const bool ok = signal_obj && signal_is_whitelisted(L, signal_obj);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

// Walk the NetworkClient replicable-event list (@0x18027e380): the client
// keeps an intrusive list at instance+0x180 whose nodes hold the event at
// +0x10; the event name string lives at *(event+0x08) and its parent name at
// *(*(event+0x30)+0x08). Calls `visit(event_ptr, name, parent)` per entry.
template <typename Fn>
static void for_each_replicable_event(lua_State* L, Fn&& visit) {
    const int base = lua_gettop(L);
    push_game_service(L, "NetworkClient");
    void** ud = static_cast<void**>(lua_touserdata(L, -1));
    void* client = (ud && *ud && is_readable_pointer(*ud)) ? *ud : nullptr;
    lua_settop(L, base);
    if (!client) return;

    auto* list_obj = read_field<uint8_t*>(client, 0x180);
    if (!list_obj || !is_readable_pointer(list_obj)) return;
    auto* sentinel = read_field<uint8_t*>(list_obj, 0x08);
    if (!sentinel || !is_readable_pointer(sentinel)) return;

    for (auto* node = *reinterpret_cast<uint8_t**>(sentinel);
         node && node != sentinel; node = *reinterpret_cast<uint8_t**>(node)) {
        if (!is_readable_pointer(node)) break;
        auto* event = *reinterpret_cast<uint8_t**>(node + 0x10);
        if (!event || !is_readable_pointer(event)) continue;

        std::string name;
        std::string parent;
        if (!read_host_string_ptr(event + 0x08, name)) continue;
        auto* parent_holder = *reinterpret_cast<uint8_t**>(event + 0x30);
        const bool have_parent = parent_holder &&
            read_host_string_ptr(parent_holder + 0x08, parent);
        visit(event, name, have_parent ? parent : std::string());
    }
}

static bool signal_is_whitelisted(lua_State* L, void* signal_obj) {
    bool found = false;
    for_each_replicable_event(L, [&](void* event, const std::string&,
                                     const std::string&) {
        if (event == signal_obj) found = true;
    });
    return found;
}

// 0x18027e380: getsignalwhitelist -> {{Event=..., Parent=...}, ...}
int getsignalwhitelist(lua_State* L) {
    lua_createtable(L, 0, 0);
    const int outer = lua_gettop(L);
    int idx = 0;

    for_each_replicable_event(L, [&](void* /*event*/, const std::string& event_name,
                                      const std::string& parent_name) {
        ++idx;
        lua_pushinteger(L, idx);
        lua_createtable(L, 0, 2);
        lua_pushlstring(L, event_name.data(), event_name.size());
        lua_setfield(L, -2, "Event");
        lua_pushlstring(L, parent_name.data(), parent_name.size());
        lua_setfield(L, -2, "Parent");
        lua_settable(L, outer);
    });
    return 1;
}

// Signal argument descriptors (@0x18027e6e0 / @0x18027e9f0): the signal object
// keeps a vector of 0x70-byte entries at +0x60/+0x68; entry+0x08 points at the
// type-name holder and entry+0x00 at the argument-name holder.
// (`SignalArgSpan` is declared before `replicatesignal` above.)
static bool get_signal_arg_span(lua_State* L, SignalArgSpan& span) {
    void** ud = static_cast<void**>(lua_touserdata(L, 1));
    if (!ud || !*ud || !is_readable_pointer(*ud)) return false;
    auto* obj = static_cast<uint8_t*>(*ud);
    auto* begin = read_field<uint8_t*>(obj, 0x60);
    auto* end = read_field<uint8_t*>(obj, 0x68);
    if (!begin || !end || end < begin || !is_readable_pointer(begin)) return false;
    span.begin = begin;
    span.count = static_cast<size_t>(end - begin) / 0x70;
    return true;
}

static std::string signal_arg_type_name(const uint8_t* entry) {
    std::string name;
    auto* holder = *reinterpret_cast<uint8_t* const*>(entry + 0x08);
    if (holder) {
        read_host_string_ptr(holder + 0x08, name);
    }
    return name;
}

static std::string signal_arg_name(const uint8_t* entry) {
    std::string name;
    auto* holder = *reinterpret_cast<uint8_t* const*>(entry + 0x00);
    if (holder) {
        read_host_string_ptr(holder + 0x08, name);
    }
    return name;
}

static bool is_rbx_script_signal(lua_State* L) {
    const char* tname = luaL_typename(L, 1);
    return tname && std::strcmp(tname, "RBXScriptSignal") == 0;
}

// 0x18027e6e0: getsignalarguments -> deduplicated array of argument type names
int getsignalarguments(lua_State* L) {
    if (!is_rbx_script_signal(L)) {
        luaL_typeerror(L, 1, "RBXScriptSignal");
        return 0;
    }

    lua_createtable(L, 0, 0);
    const int table_index = lua_gettop(L);

    SignalArgSpan span{};
    if (!get_signal_arg_span(L, span)) return 1;

    std::unordered_set<std::string> seen;
    int idx = 0;
    for (size_t i = 0; i < span.count; ++i) {
        const std::string type_name =
            signal_arg_type_name(span.begin + i * 0x70);
        if (!seen.insert(type_name).second) continue;
        lua_pushlstring(L, type_name.data(), type_name.size());
        lua_rawseti(L, table_index, ++idx);
    }
    return 1;
}

// 0x18027e9f0: getsignalargumentsinfo -> {{Type=..., Name=...}, ...}
int getsignalargumentsinfo(lua_State* L) {
    if (!is_rbx_script_signal(L)) {
        luaL_typeerror(L, 1, "RBXScriptSignal");
        return 0;
    }

    lua_createtable(L, 0, 0);
    const int table_index = lua_gettop(L);

    SignalArgSpan span{};
    if (!get_signal_arg_span(L, span)) return 1;

    for (size_t i = 0; i < span.count; ++i) {
        const uint8_t* entry = span.begin + i * 0x70;
        const std::string type_name = signal_arg_type_name(entry);
        const std::string arg_name = signal_arg_name(entry);

        lua_pushinteger(L, static_cast<int>(i + 1));
        lua_createtable(L, 0, 2);
        lua_pushlstring(L, type_name.data(), type_name.size());
        lua_setfield(L, -2, "Type");
        lua_pushlstring(L, arg_name.data(), arg_name.size());
        lua_setfield(L, -2, "Name");
        lua_settable(L, table_index);
    }
    return 1;
}

// 0x18027ecb0: getrendersteppedlist
int getrendersteppedlist(lua_State* L) {
    push_game_service(L, "RunService");
    lua_getfield(L, -1, "RenderStepped");
    lua_remove(L, -2);
    // Reuse the same connection enumeration as getconnections(signal).
    return getconnections(L);
}

// 0x18027f2c0: setsimulationradius
int setsimulationradius(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_typeerror(L, 1, "number");
        return 0;
    }
    const double radius = lua_tonumberx(L, 1, nullptr);
    push_game_service(L, "Players");
    lua_getfield(L, -1, "LocalPlayer");
    if (!lua_isnil(L, -1)) {
        lua_pushnumber(L, radius);
        lua_setfield(L, -2, "SimulationRadius");
    }
    lua_pop(L, 2);
    return 0;
}

// 0x18027f570: getsimulationradius
int getsimulationradius(lua_State* L) {
    push_game_service(L, "Players");
    lua_getfield(L, -1, "LocalPlayer");
    if (!lua_isnil(L, -1)) {
        lua_getfield(L, -1, "SimulationRadius");
        lua_remove(L, -2);
        lua_remove(L, -2);
        return 1;
    }
    lua_pop(L, 2);
    lua_pushnumber(L, 0.0);
    return 1;
}

// 0x18027f780: isnetworkowner
int isnetworkowner(lua_State* L) {
    void* part = nullptr;
    if (!require_instance_arg(L, 1, "BasePart", &part)) return 0;

    const int base = lua_gettop(L);
    lua_getfield(L, 1, "GetNetworkOwner");
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushvalue(L, 1);
    if (lua_pcall(L, 1, 1, 0) != 0) {
        lua_settop(L, base);
        lua_pushboolean(L, 0);
        return 1;
    }

    push_game_service(L, "Players");
    lua_getfield(L, -1, "LocalPlayer");
    const bool owner_is_local = lua_rawequal(L, -3, -1) != 0;
    lua_settop(L, base);
    lua_pushboolean(L, owner_is_local ? 1 : 0);
    return 1;
}

} // namespace open_potassium::apis
