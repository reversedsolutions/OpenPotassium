#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

#include <cstdint>
#include <cstring>
#include <string>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

// Tagged userdata tag for ProtoProxy ('m' = 0x6D, verified @0x18024e960 / @0x18024b780)
constexpr int kProtoProxyTag = 0x6D;

// Lua internal upvalue TValue type tag (`LUA_TUPVAL = 15 = 0x0F`, verified @0x18024fcc0 / @0x1802515c0)
constexpr int kLuauTypeUpval = 0x0F;

// CallInfo stride in Roblox Luau 0.747 is 0x30 bytes (verified `(ci - base_ci) / 0x30` @0x18024c340)
constexpr size_t kCallInfoSize = 0x30;

struct ProtoProxyUserdata {
    void*    proto;     // +0x00 (Proto*)
    uint32_t code_hash; // +0x08 (FNV-1a 32-bit over code[0..sizecode-1])
};

inline LuauTValue* stack_slot_or_null(lua_State* L, int arg_idx) noexcept {
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    auto* top  = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    LuauTValue* slot = base + (arg_idx - 1);
    return (slot < top) ? slot : nullptr;
}

inline void* extract_gc_or_userdata_ptr(const LuauTValue* tv) noexcept {
    if (!tv) return nullptr;
    if (tv->tt == LUA_TUSERDATA) {
        return static_cast<uint8_t*>(tv->value.gc) + 0x10;
    }
    if (tv->tt == LUA_TLIGHTUSERDATA || tv->tt > 4) {
        return tv->value.gc;
    }
    return nullptr;
}

inline bool is_proto_proxy(const LuauTValue* tv) noexcept {
    return tv && tv->tt == LUA_TUSERDATA &&
           read_field<uint8_t>(tv->value.gc, 0x03) == static_cast<uint8_t>(kProtoProxyTag);
}

inline void* extract_proto_from_proxy(const LuauTValue* tv) noexcept {
    if (!is_proto_proxy(tv)) return nullptr;
    auto* ud = reinterpret_cast<ProtoProxyUserdata*>(static_cast<uint8_t*>(tv->value.gc) + 0x10);
    return ud ? ud->proto : nullptr;
}

inline bool is_numeric_slot(const LuauTValue* tv) noexcept {
    if (!tv) return false;
    if (tv->tt == LUA_TNUMBER) return true;
    if (tv->tt == LUA_TSTRING) {
        double dummy = 0.0;
        const char* s = static_cast<const char*>(tv->value.gc) + 0x18;
        return luaO_str2d(s, &dummy) != 0;
    }
    return false;
}

inline int64_t callstack_depth(lua_State* L) noexcept {
    const auto ci      = read_field<uintptr_t>(L, lua_state_offsets::kCallInfo);
    const auto base_ci = read_field<uintptr_t>(L, lua_state_offsets::kBaseCi);
    return static_cast<int64_t>(ci - base_ci) / static_cast<int64_t>(kCallInfoSize);
}

inline uint8_t* callinfo_at_level(lua_State* L, int level) noexcept {
    auto* ci = read_field<uint8_t*>(L, lua_state_offsets::kCallInfo);
    return ci - static_cast<ptrdiff_t>(level) * static_cast<ptrdiff_t>(kCallInfoSize);
}

inline void* decode_proto_tstring(void* proto, size_t field_off) noexcept {
    const auto field_addr = reinterpret_cast<uintptr_t>(static_cast<uint8_t*>(proto) + field_off);
    const auto stored     = read_field<uintptr_t>(proto, field_off);
    const uintptr_t ptr   = field_addr - stored;
    return reinterpret_cast<void*>(ptr);
}

inline void encode_proto_tstring(void* proto, size_t field_off, void* tstr) noexcept {
    const auto field_addr = reinterpret_cast<uintptr_t>(static_cast<uint8_t*>(proto) + field_off);
    write_field<uintptr_t>(proto, field_off, field_addr - reinterpret_cast<uintptr_t>(tstr));
}

// Compute 32-bit FNV-1a over Proto bytecode buffer (@0x18024e960 / @0x18024f2e0)
uint32_t compute_proto_code_hash(void* proto) noexcept {
    const int32_t sizecode = read_field<int32_t>(proto, 0xAC);
    const auto* code_bytes = read_field<const uint8_t*>(proto, 0x78);
    const size_t nbytes = static_cast<size_t>(sizecode) * 4;
    uint32_t hash = 0x811C9DC5U;
    for (size_t i = 0; i < nbytes; ++i) {
        hash = (hash ^ code_bytes[i]) * 0x01000193U;
    }
    return hash;
}

void push_proto_proxy(lua_State* L, void* proto) {
    auto* ud = static_cast<ProtoProxyUserdata*>(lua_newuserdatatagged(L, sizeof(ProtoProxyUserdata), kProtoProxyTag));
    ud->proto     = proto;
    ud->code_hash = compute_proto_code_hash(proto);
    lua_getfield(L, LUA_REGISTRYINDEX, "ProtoProxy");
    lua_setmetatable(L, -2);
}

// Helper @0x18024b780: pops/reads top of stack as ProtoProxy or LClosure and returns Proto*
void* get_proto_from_stack_top(lua_State* L) {
    auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    const LuauTValue* tv = top - 1;
    if (is_proto_proxy(tv)) {
        if (void* p = extract_proto_from_proxy(tv)) {
            return p;
        }
    }
    void* cl = extract_gc_or_userdata_ptr(tv);
    if (cl && read_field<uint8_t>(cl, closure_offsets::kIsC) == 0) {
        return read_field<void*>(cl, closure_offsets::kCFuncOrProto);
    }
    luaL_argerror(L, 1, "lua closure expected");
}

// Helper to resolve arg 1 as stack level (pushing closure via lua_getinfo "f") or pushing arg 1 directly.
void resolve_level_or_push_arg1(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (is_numeric_slot(arg1)) {
        const int level = lua_tointegerx(L, 1, nullptr);
        if (level < 1) {
            luaL_argerror(L, 1, "invalid level");
        }
        lua_Debug ar{};
        if (!lua_getinfo(L, level, "f", &ar)) {
            luaL_argerror(L, 1, "invalid level");
        }
    } else {
        lua_pushvalue(L, 1);
    }
}

// Fill lua_Debug from a raw Proto* (used when ProtoProxy is passed to debug.info / debug.getinfo)
void fill_debug_from_proto(void* proto, lua_Debug& ar) noexcept {
    void* src_tstr = decode_proto_tstring(proto, 0x08);
    ar.source      = src_tstr ? (static_cast<const char*>(src_tstr) + 0x18) : nullptr;
    ar.what        = "Lua";
    ar.linedefined = read_field<int32_t>(proto, 0xB4);
    ar.currentline = ar.linedefined;
    ar.short_src   = luaO_chunkid(ar.ssbuf, ar.source ? ar.source : "", ar.source ? std::strlen(ar.source) : 0);
    ar.isvararg    = read_field<char>(proto, 0x04);
    ar.nparams     = read_field<uint8_t>(proto, 0x05);
    ar.nupvals     = read_field<uint8_t>(proto, 0x06);
    void* dbg_tstr = decode_proto_tstring(proto, 0x40);
    ar.name        = dbg_tstr ? (static_cast<const char*>(dbg_tstr) + 0x18) : nullptr;
}

// GC visitor callback for debug.getproto(..., active=true) (@0x18024f1e0)
struct ActiveProtoVisitCtx {
    lua_State* L;
    void*      target_proto;
    int32_t    count;
};

bool visit_active_proto_closures(void* raw_ctx, void* /*page*/, void* gco) {
    auto* ctx = static_cast<ActiveProtoVisitCtx*>(raw_ctx);
    auto* hdr = static_cast<uint8_t*>(gco);

    // Check object is alive (white bits vs global->currentwhite at +0x44), type == LUA_TFUNCTION (7),
    // isC == 0 (Lua closure), and closure->l.p == target_proto.
    void* global_state = read_field<void*>(ctx->L, lua_state_offsets::kGlobalState);
    const uint8_t current_white = read_field<uint8_t>(global_state, 0x44);
    const uint8_t dead_mask     = static_cast<uint8_t>(current_white ^ 3);
    if (((hdr[0] ^ 3) & dead_mask) == 0) return false;
    if (hdr[1] != LUA_TFUNCTION) return false;
    if (hdr[3] != 0) return false;
    if (read_field<void*>(hdr, closure_offsets::kCFuncOrProto) != ctx->target_proto) return false;

    LuauTValue tv{};
    tv.value.gc = gco;
    tv.extra    = 0;
    tv.tt       = LUA_TFUNCTION;
    lua_push_tvalue(ctx->L, &tv);
    ctx->count += 1;
    lua_rawseti(ctx->L, -2, ctx->count);
    return false;
}

} // namespace

// 0x18024b8d0
int debug_info(lua_State* L) {
    lua_State* origin = resolve_hooked_origin_thread(L);

    lua_State* target = L;
    int target_arg_idx = 1;
    int what_arg_idx   = 2;
    bool has_thread    = false;

    const LuauTValue* slot1 = stack_slot_or_null(L, 1);
    if (slot1 && slot1->tt == LUA_TTHREAD) {
        target         = static_cast<lua_State*>(slot1->value.gc);
        target_arg_idx = 2;
        what_arg_idx   = 3;
        has_thread     = true;
    }

    target = resolve_hooked_origin_thread(target);

    int saved_target_top = 0;
    if (origin != target) {
        lua_rawcheckstack(target, 1);
        saved_target_top = lua_gettop(target);
    }

    const LuauTValue* target_slot = stack_slot_or_null(L, target_arg_idx);
    int level = 0;
    void* proto_proxy = nullptr;

    if (is_numeric_slot(target_slot)) {
        level = lua_tointegerx(L, target_arg_idx, nullptr);
        if (level < 0) {
            luaL_argerror(L, target_arg_idx, "level can't be negative");
        }
    } else {
        if (has_thread) {
            luaL_argerror(L, target_arg_idx, "function or level expected");
        }
        if (is_proto_proxy(slot1)) {
            proto_proxy = extract_proto_from_proxy(slot1);
            level = 0;
        } else if (slot1 && slot1->tt == LUA_TFUNCTION) {
            level = -lua_gettop(L);
        } else {
            luaL_argerror(L, target_arg_idx, "function or level expected");
        }
    }

    const char* what = lua_tolstring(L, what_arg_idx, nullptr);
    if (!what) {
        luaL_typeerrorL(L, what_arg_idx, LUA_TSTRING);
    }

    lua_Debug ar{};
    if (!proto_proxy) {
        if (!lua_getinfo(target, level, what, &ar)) {
            return 0;
        }
    } else {
        fill_debug_from_proto(proto_proxy, ar);
    }

    bool seen[26] = {};
    int nresults = 0;
    for (const char* p = what; *p != '\0'; ++p) {
        const char opt = *p;
        if (opt >= 'a' && opt <= 'z') {
            if (seen[opt - 'a']) {
                if (origin != target) lua_settop(target, saved_target_top);
                luaL_argerror(L, what_arg_idx, "duplicate option");
            }
            seen[opt - 'a'] = true;
        }

        if (opt == 'a') {
            lua_pushinteger(L, ar.nparams);
            lua_pushboolean(L, ar.isvararg != 0 ? 1 : 0);
            nresults += 2;
        } else if (opt == 'f') {
            if (!proto_proxy) {
                if (target == origin) {
                    lua_pushvalue(L, -nresults - 1);
                } else {
                    lua_xmove(target, L, 1);
                }
            } else {
                lua_pushvalue(L, 1);
            }
            nresults += 1;
        } else if (opt == 'l') {
            lua_pushinteger(L, ar.currentline);
            nresults += 1;
        } else if (opt == 'n') {
            const char* name = ar.name ? ar.name : "";
            lua_pushlstring(L, name, std::strlen(name));
            nresults += 1;
        } else if (opt == 's') {
            if (ar.short_src) {
                lua_pushlstring(L, ar.short_src, std::strlen(ar.short_src));
            } else {
                lua_pushnil(L);
            }
            nresults += 1;
        } else {
            if (L != target) lua_settop(target, saved_target_top);
            luaL_argerror(L, what_arg_idx, "invalid option");
        }
    }

    return nresults;
}

// 0x18024c340
int debug_getcallstack(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    int level = (!arg1 || arg1->tt <= LUA_TNIL) ? 1 : luaL_checkinteger(L, 1);

    if (level < 0 || static_cast<int64_t>(level) >= callstack_depth(L)) {
        luaL_argerror(L, 1, "level out of range");
    }

    lua_createtable(L, 0, 0);
    int out_idx = 0;

    for (;;) {
        lua_Debug ar{};
        if (!lua_getinfo(L, level, "alfnsu", &ar)) {
            break;
        }

        auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
        void* func_cl = extract_gc_or_userdata_ptr(top - 1);
        lua_pop(L, 1);

        lua_createtable(L, 0, 0);

        if (ar.name) lua_pushlstring(L, ar.name, std::strlen(ar.name));
        else lua_pushnil(L);
        lua_setfield(L, -2, "name");

        if (ar.source) lua_pushlstring(L, ar.source, std::strlen(ar.source));
        else lua_pushnil(L);
        lua_setfield(L, -2, "source");

        lua_pushinteger(L, ar.currentline);
        lua_setfield(L, -2, "line");

        lua_pushinteger(L, ar.currentline);
        lua_setfield(L, -2, "currentline");

        LuauTValue fn_tv{};
        fn_tv.value.gc = func_cl;
        fn_tv.extra    = 0;
        fn_tv.tt       = LUA_TFUNCTION;
        lua_push_tvalue(L, &fn_tv);
        lua_setfield(L, -2, "func");

        ++level;
        ++out_idx;
        lua_rawseti(L, -2, out_idx);
    }

    return 1;
}

// 0x18024c8c0
int debug_getconstant(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (arg1->tt != LUA_TFUNCTION && !is_numeric_slot(arg1) && !is_proto_proxy(arg1))) {
        luaL_argerror(L, 1, "function/number/ProtoProxy expected");
    }

    const int index = luaL_checkinteger(L, 2);
    resolve_level_or_push_arg1(L);

    void* proto = get_proto_from_stack_top(L);
    if (index < 1) {
        luaL_argerror(L, 2, "index starts at 1");
    }
    const int32_t sizek = read_field<int32_t>(proto, 0xA8);
    if (index > sizek) {
        luaL_argerror(L, 2, "out of range index");
    }

    const auto* constants = read_field<const LuauTValue*>(proto, 0x70);
    const LuauTValue& k = constants[index - 1];
    // Hide table (6) and function (7) constants as nil (@0x18024cb3a)
    if (k.tt == LUA_TTABLE || k.tt == LUA_TFUNCTION) {
        lua_pushnil(L);
    } else {
        lua_push_tvalue(L, &k);
    }
    return 1;
}

// 0x18024cee0
int debug_getconstants(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (arg1->tt != LUA_TFUNCTION && !is_numeric_slot(arg1) && !is_proto_proxy(arg1))) {
        luaL_argerror(L, 1, "function or number expected");
    }

    resolve_level_or_push_arg1(L);

    void* proto = get_proto_from_stack_top(L);
    const int32_t sizek = read_field<int32_t>(proto, 0xA8);
    const auto* constants = read_field<const LuauTValue*>(proto, 0x70);

    lua_createtable(L, 0, 0);
    for (int32_t i = 0; i < sizek; ++i) {
        const LuauTValue& k = constants[i];
        if (k.tt == LUA_TFUNCTION) {
            lua_pushnil(L);
        } else {
            lua_push_tvalue(L, &k);
        }
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

// 0x18024d360
int debug_getinfo(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (!is_numeric_slot(arg1) && arg1->tt != LUA_TFUNCTION && !is_proto_proxy(arg1))) {
        luaL_typeerror(L, 1, "function or level");
    }

    void* proto_proxy = nullptr;
    void* target_closure = nullptr;
    bool has_thread = false;

    if (is_proto_proxy(arg1)) {
        proto_proxy = extract_proto_from_proxy(arg1);
    } else {
        lua_State* origin = resolve_hooked_origin_thread(L);
        lua_State* target = origin;
        int level_arg_idx = 1;

        const LuauTValue* origin_arg1 = stack_slot_or_null(origin, 1);
        if (origin_arg1 && origin_arg1->tt == LUA_TTHREAD) {
            target = static_cast<lua_State*>(origin_arg1->value.gc);
            level_arg_idx = 2;
            has_thread = true;
        }

        if (!target ||
            read_field<void*>(target, lua_state_offsets::kGlobalState) !=
            read_field<void*>(origin, lua_state_offsets::kGlobalState)) {
            luaL_argerror(L, 1, "thread belongs to another vm");
        }

        if (origin != target) {
            lua_rawcheckstack(target, 1);
        }

        const LuauTValue* level_slot = stack_slot_or_null(L, level_arg_idx);
        int level = 0;
        if (is_numeric_slot(level_slot)) {
            level = lua_tointegerx(L, level_arg_idx, nullptr);
            if (level < 0) {
                luaL_argerror(L, level_arg_idx, "invalid level");
            }
        } else {
            if (has_thread || !arg1 || arg1->tt != LUA_TFUNCTION) {
                luaL_error(L, "function or level expected");
            }
            level = -lua_gettop(L);
        }

        lua_Debug tmp_ar{};
        if (!lua_getinfo(target, level, "f", &tmp_ar)) {
            luaL_error(L, "failed to get function");
        }
        if (target != origin) {
            lua_xmove(target, L, 1);
        }
        auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
        target_closure = extract_gc_or_userdata_ptr(top - 1);
    }

    // Optional what string at arg 2 (or arg 3 if thread was provided); default "alfnsu".
    const int what_idx = has_thread ? 3 : 2;
    const LuauTValue* what_slot = stack_slot_or_null(L, what_idx);
    std::string what = "alfnsu";
    if (what_slot && what_slot->tt == LUA_TSTRING) {
        what = lua_tolstring(L, what_idx, nullptr);
    }

    lua_Debug ar{};
    if (proto_proxy) {
        fill_debug_from_proto(proto_proxy, ar);
    } else {
        LuauTValue fn_tv{};
        fn_tv.value.gc = target_closure;
        fn_tv.extra    = 0;
        fn_tv.tt       = LUA_TFUNCTION;
        lua_push_tvalue(L, &fn_tv);

        if (!target_closure) {
            luaL_error(L, "failed to get function info");
        }
        void* pushed_fn = lua_auxgetinfo(L, what.c_str(), &ar, target_closure, nullptr);
        if (pushed_fn) {
            LuauTValue extra_fn{};
            extra_fn.value.gc = pushed_fn;
            extra_fn.extra    = 0;
            extra_fn.tt       = LUA_TFUNCTION;
            lua_push_tvalue(L, &extra_fn);
        }
        lua_pop(L, 1);
    }

    lua_createtable(L, 0, 0);

    if (what.find('s') != std::string::npos) {
        lua_pushlstring(L, "source", 6);
        if (ar.source) lua_pushlstring(L, ar.source, std::strlen(ar.source));
        else lua_pushnil(L);
        lua_settable(L, -3);

        lua_pushlstring(L, "short_src", 9);
        if (ar.short_src) lua_pushlstring(L, ar.short_src, std::strlen(ar.short_src));
        else lua_pushnil(L);
        lua_settable(L, -3);

        lua_pushlstring(L, "what", 4);
        if (ar.what) lua_pushlstring(L, ar.what, std::strlen(ar.what));
        else lua_pushnil(L);
        lua_settable(L, -3);
    }

    if (what.find('l') != std::string::npos) {
        lua_pushlstring(L, "currentline", 11);
        lua_pushinteger(L, ar.currentline);
        lua_settable(L, -3);
    }

    if (what.find('n') != std::string::npos) {
        lua_pushlstring(L, "name", 4);
        const char* name = ar.name ? ar.name : "";
        lua_pushlstring(L, name, std::strlen(name));
        lua_settable(L, -3);
    }

    if (what.find('u') != std::string::npos) {
        lua_pushlstring(L, "nups", 4);
        lua_pushinteger(L, ar.nupvals);
        lua_settable(L, -3);
    }

    if (what.find('a') != std::string::npos) {
        lua_pushlstring(L, "is_vararg", 9);
        lua_pushinteger(L, ar.isvararg);
        lua_settable(L, -3);

        lua_pushlstring(L, "numparams", 9);
        lua_pushinteger(L, ar.nparams);
        lua_settable(L, -3);
    }

    if (what.find('f') != std::string::npos) {
        lua_pushlstring(L, "func", 4);
        if (!proto_proxy) {
            LuauTValue fn_tv{};
            fn_tv.value.gc = target_closure;
            fn_tv.extra    = 0;
            fn_tv.tt       = LUA_TFUNCTION;
            lua_push_tvalue(L, &fn_tv);
        } else {
            lua_pushvalue(L, 1);
        }
        lua_settable(L, -3);
    }

    return 1;
}

// 0x18024e960
int debug_getproto(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (!is_numeric_slot(arg1) && arg1->tt != LUA_TFUNCTION && !is_proto_proxy(arg1))) {
        luaL_typeerror(L, 1, "function or level");
    }

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TNUMBER) {
        luaL_typeerrorL(L, 2, LUA_TNUMBER);
    }

    bool active = false;
    const LuauTValue* arg3 = stack_slot_or_null(L, 3);
    if (arg3 && arg3->tt > LUA_TNIL) {
        if (arg3->tt != LUA_TBOOLEAN) {
            luaL_typeerrorL(L, 3, LUA_TBOOLEAN);
        }
        active = (arg3->value.b != 0);
    }

    if (is_numeric_slot(arg1)) {
        const int level = lua_tointegerx(L, 1, nullptr);
        if (level < 0 || static_cast<int64_t>(level) >= callstack_depth(L)) {
            luaL_argerror(L, 1, "invalid level");
        }
        lua_Debug ar{};
        lua_getinfo(L, level, "f", &ar);
        uint8_t* ci = callinfo_at_level(L, level);
        auto* func_tv = read_field<LuauTValue*>(ci, 0x08);
        if (read_field<uint8_t>(func_tv->value.gc, closure_offsets::kIsC) != 0) {
            luaL_argerror(L, 1, "lua closure expected");
        }
    } else {
        if (!is_proto_proxy(arg1)) {
            void* cl = extract_gc_or_userdata_ptr(arg1);
            if (!cl || read_field<uint8_t>(cl, closure_offsets::kIsC) != 0) {
                luaL_argerror(L, 1, "lua closure expected");
            }
        }
        lua_pushvalue(L, 1);
    }

    void* proto = get_proto_from_stack_top(L);
    const int index = lua_tointegerx(L, 2, nullptr);
    const int32_t sizep = read_field<int32_t>(proto, 0xA4);
    if (index < 1 || index > sizep) {
        luaL_argerror(L, 2, "index out of range");
    }

    auto** sub_protos = read_field<void**>(proto, 0x48);
    void* sub = sub_protos[index - 1];

    if (active) {
        lua_createtable(L, 0, 0);
        ActiveProtoVisitCtx ctx{L, sub, 0};
        luaM_visitgco(L, &ctx, &visit_active_proto_closures);
    } else {
        push_proto_proxy(L, sub);
    }
    return 1;
}

// 0x18024f2e0
int debug_getprotos(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (!is_numeric_slot(arg1) && arg1->tt != LUA_TFUNCTION && !is_proto_proxy(arg1))) {
        luaL_typeerror(L, 1, "function or level");
    }

    resolve_level_or_push_arg1(L);

    void* proto = get_proto_from_stack_top(L);
    const int32_t sizep = read_field<int32_t>(proto, 0xA4);
    auto** sub_protos = read_field<void**>(proto, 0x48);

    lua_createtable(L, 0, 0);
    for (int32_t i = 0; i < sizep; ++i) {
        push_proto_proxy(L, sub_protos[i]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

// 0x18024f830
int debug_getstack(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TNUMBER) {
        luaL_typeerrorL(L, 1, LUA_TNUMBER);
    }

    const int level = luaL_checkinteger(L, 1);
    if (level < 0 || static_cast<int64_t>(level) >= callstack_depth(L)) {
        luaL_argerror(L, 1, "level out of range");
    }

    uint8_t* ci = callinfo_at_level(L, level);
    auto* frame_base = read_field<LuauTValue*>(ci, 0x18);
    LuauTValue* frame_top = (level == 0)
        ? read_field<LuauTValue*>(L, lua_state_offsets::kStackTop)
        : read_field<LuauTValue*>(ci + kCallInfoSize, 0x08);

    int64_t nslots = frame_top - frame_base;
    if (nslots < 0) nslots = 0;

    auto* func_tv = read_field<LuauTValue*>(ci, 0x08);
    if (read_field<uint8_t>(func_tv->value.gc, closure_offsets::kIsC) != 0) {
        luaL_argerror(L, 1, "level points to cclosure");
    }

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (arg2 && arg2->tt != -1 && arg2->tt != LUA_TNIL) {
        const int idx = static_cast<int>(luaL_checknumber(L, 2));
        if (idx < 1 || idx > nslots) {
            luaL_argerror(L, 2, "index out of range");
        }
        lua_push_tvalue(L, frame_base + (idx - 1));
        return 1;
    }

    lua_createtable(L, 0, 0);
    for (int64_t i = 0; i < nslots; ++i) {
        lua_push_tvalue(L, frame_base + i);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

// 0x18024fcc0
int debug_getupvalue(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (arg1->tt != LUA_TFUNCTION && !is_numeric_slot(arg1))) {
        luaL_typeerror(L, 1, "function or level");
    }

    resolve_level_or_push_arg1(L);

    auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    auto* cl = static_cast<uint8_t*>(extract_gc_or_userdata_ptr(top - 1));

    const int index = lua_tointegerx(L, 2, nullptr);
    const uint8_t nups = cl[6];
    if (index < 1 || index > static_cast<int>(nups)) {
        luaL_error(L, "index out of range");
    }

    const size_t base_off = (cl[3] == 0) ? 0x20 : 0x30;
    auto* upval = reinterpret_cast<const LuauTValue*>(cl + base_off + static_cast<size_t>(index - 1) * sizeof(LuauTValue));
    if (upval->tt == kLuauTypeUpval) {
        // Dereference UpVal::v at offset +0x08
        upval = read_field<const LuauTValue*>(upval->value.gc, 0x08);
    }

    if (upval->tt == LUA_TNIL) {
        lua_pushnil(L);
    } else {
        lua_push_tvalue(L, upval);
    }
    return 1;
}

// 0x1802501b0
int debug_getupvalues(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (arg1->tt != LUA_TFUNCTION && !is_numeric_slot(arg1))) {
        luaL_typeerror(L, 1, "function or level");
    }

    resolve_level_or_push_arg1(L);

    auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    auto* cl = static_cast<uint8_t*>(extract_gc_or_userdata_ptr(top - 1));
    const uint8_t nups = cl[6];

    lua_createtable(L, nups, 0);
    const size_t base_off = (cl[3] == 0) ? 0x20 : 0x30;

    for (uint8_t i = 0; i < nups; ++i) {
        auto* upval = reinterpret_cast<const LuauTValue*>(cl + base_off + static_cast<size_t>(i) * sizeof(LuauTValue));
        if (upval->tt == kLuauTypeUpval) {
            upval = read_field<const LuauTValue*>(upval->value.gc, 0x08);
        }
        if (upval->tt == LUA_TNIL) {
            lua_pushnil(L);
        } else {
            lua_push_tvalue(L, upval);
        }
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

// 0x1802506a0
int debug_setconstant(lua_State* L) {
    luaL_checkany(L, 3);

    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (arg1->tt != LUA_TFUNCTION && !is_numeric_slot(arg1) && !is_proto_proxy(arg1))) {
        luaL_typeerror(L, 1, "function, level or ProtoProxy");
    }

    const int index = luaL_checkinteger(L, 2);
    resolve_level_or_push_arg1(L);

    void* proto = get_proto_from_stack_top(L);
    const int32_t sizek = read_field<int32_t>(proto, 0xA8);
    if (index - 1 < 0 || index - 1 >= sizek || sizek == 0) {
        luaL_error(L, "out of bounds write");
    }

    auto* constants = read_field<LuauTValue*>(proto, 0x70);
    LuauTValue& dst = constants[index - 1];
    const LuauTValue* val = stack_slot_or_null(L, 3);
    if (!val || dst.tt != val->tt) {
        luaL_argerror(L, 3, "type mismatch");
    }

    dst.tt    = val->tt;
    dst.value = val->value;
    return 0;
}

// 0x180250c10
int debug_setstack(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TNUMBER) luaL_typeerrorL(L, 1, LUA_TNUMBER);

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TNUMBER) luaL_typeerrorL(L, 2, LUA_TNUMBER);

    luaL_checkany(L, 3);

    const int level = lua_tointegerx(L, 1, nullptr);
    const int index = lua_tointegerx(L, 2, nullptr);

    if (level < 0 || static_cast<int64_t>(level) >= callstack_depth(L)) {
        luaL_argerror(L, 1, "level out of range");
    }

    uint8_t* ci = callinfo_at_level(L, level);
    auto* func_tv = read_field<LuauTValue*>(ci, 0x08);
    if (read_field<uint8_t>(func_tv->value.gc, closure_offsets::kIsC) != 0) {
        luaL_argerror(L, 1, "lua closure expected");
    }

    auto* frame_base = read_field<LuauTValue*>(ci, 0x18);
    auto* frame_top  = read_field<LuauTValue*>(ci, 0x10);
    const int64_t nslots = frame_top - frame_base;

    if (index < 1 || index > nslots) {
        luaL_argerror(L, 2, "invalid stack index");
    }

    const LuauTValue* val = stack_slot_or_null(L, 3);
    LuauTValue& dst = frame_base[index - 1];
    if (!val || val->tt != dst.tt) {
        luaL_argerror(L, 3, "type mismatch");
    }

    dst = *val;
    return 0;
}

// 0x180251080
int debug_setinfo(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) luaL_typeerrorL(L, 1, LUA_TFUNCTION);

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TTABLE) luaL_typeerrorL(L, 2, LUA_TTABLE);

    auto* cl = static_cast<uint8_t*>(extract_gc_or_userdata_ptr(arg1));
    const bool is_c = (cl[3] != 0);

    // 1. "name"
    lua_getfield(L, 2, "name");
    {
        auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
        const LuauTValue* tv = top - 1;
        if (tv->tt == LUA_TSTRING || tv->tt == LUA_TNUMBER) {
            if (!is_c) {
                void* proto = read_field<void*>(cl, closure_offsets::kCFuncOrProto);
                const char* s = lua_tolstring(L, -1, nullptr);
                void* ts = luaS_newlstr(L, s, std::strlen(s));
                encode_proto_tstring(proto, 0x40, ts);
            } else {
                size_t len = 0;
                if (tv->tt == LUA_TSTRING) {
                    len = read_field<uint32_t>(tv->value.gc, 0x14);
                } else if (tv->tt == LUA_TTABLE) {
                    len = static_cast<size_t>(luaH_getn(tv->value.gc));
                } else if (tv->tt == LUA_TUSERDATA || tv->tt == LUA_TBUFFER) {
                    len = read_field<uint32_t>(tv->value.gc, 0x04);
                }
                const char* s = lua_tolstring(L, -1, nullptr);
                void* ts = luaS_newlstr(L, s, len);
                write_field<void*>(cl, 0x28, ts);
            }
        }
    }
    lua_pop(L, 1);

    if (!is_c) {
        void* proto = read_field<void*>(cl, closure_offsets::kCFuncOrProto);

        // 2. "source"
        lua_getfield(L, 2, "source");
        {
            auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
            const LuauTValue* tv = top - 1;
            if (tv->tt == LUA_TSTRING || tv->tt == LUA_TNUMBER) {
                const char* s = lua_tolstring(L, -1, nullptr);
                void* ts = luaS_newlstr(L, s, std::strlen(s));
                encode_proto_tstring(proto, 0x08, ts);
            }
        }
        lua_pop(L, 1);

        // 3. "short_src" -> stored as "=" + short_src into Proto::source (+0x08)
        lua_getfield(L, 2, "short_src");
        {
            auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
            const LuauTValue* tv = top - 1;
            if (tv->tt == LUA_TSTRING || tv->tt == LUA_TNUMBER) {
                std::string prefixed = "=";
                prefixed.append(lua_tolstring(L, -1, nullptr));
                void* ts = luaS_newlstr(L, prefixed.c_str(), prefixed.size());
                encode_proto_tstring(proto, 0x08, ts);
            }
        }
        lua_pop(L, 1);

        // 4. "currentline" -> Proto::linedefined (+0xB4)
        lua_getfield(L, 2, "currentline");
        {
            auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
            if (is_numeric_slot(top - 1)) {
                const int32_t line = lua_tointegerx(L, -1, nullptr);
                write_field<int32_t>(proto, 0xB4, line);
            }
        }
        lua_pop(L, 1);
    }

    return 0;
}

// 0x1802515c0
int debug_setupvalue(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || (arg1->tt != LUA_TFUNCTION && !is_numeric_slot(arg1))) {
        luaL_typeerror(L, 1, "function or level");
    }

    luaL_checkany(L, 3);
    const int index = lua_tointegerx(L, 2, nullptr);
    const LuauTValue* new_val = stack_slot_or_null(L, 3);

    resolve_level_or_push_arg1(L);

    auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    auto* cl = static_cast<uint8_t*>(extract_gc_or_userdata_ptr(top - 1));
    if (cl[3] != 0) {
        luaL_argerror(L, 1, "lua closure expected");
    }

    const uint8_t nups = cl[6];
    if (index < 1 || index > static_cast<int>(nups)) {
        luaL_error(L, "index out of range");
    }

    auto* upval = reinterpret_cast<LuauTValue*>(cl + 0x20 + static_cast<size_t>(index - 1) * sizeof(LuauTValue));
    if (upval->tt == kLuauTypeUpval) {
        upval = read_field<LuauTValue*>(upval->value.gc, 0x08);
    }

    *upval = *new_val;
    if (new_val->tt > 4) {
        luaC_barrierback_if_needed(L, cl, new_val->value.gc);
    }

    lua_pushboolean(L, 1);
    return 1;
}

// 0x180251be0
int debug_isvalidlevel(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TNUMBER) {
        luaL_typeerrorL(L, 1, LUA_TNUMBER);
    }

    const int level = lua_tointegerx(L, 1, nullptr);
    int valid = 0;
    if (level >= 0) {
        lua_Debug ar{};
        valid = lua_getinfo(L, level, "f", &ar) ? 1 : 0;
    }

    lua_pushboolean(L, valid);
    return 1;
}

// 0x180251d00
int debug_setname(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TFUNCTION) luaL_typeerrorL(L, 1, LUA_TFUNCTION);

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) luaL_typeerrorL(L, 2, LUA_TSTRING);

    size_t len = 0;
    const char* name = lua_tolstring(L, 2, &len);
    auto* cl = static_cast<uint8_t*>(extract_gc_or_userdata_ptr(arg1));

    void* tstr = luaS_newlstr(L, name, len);
    if (cl[3] == 0) {
        void* proto = read_field<void*>(cl, closure_offsets::kCFuncOrProto);
        encode_proto_tstring(proto, 0x40, tstr);
        luaC_barrierback_if_needed(L, proto, tstr);
    } else {
        write_field<void*>(cl, 0x28, tstr);
        luaC_barrierback_if_needed(L, cl, tstr);
    }
    return 0;
}

// 0x180252000
int debug_getsafeenv(lua_State* L) {
    void* env_table = nullptr;
    if (lua_gettop(L) < 1) {
        env_table = read_field<void*>(L, lua_state_offsets::kEnvTable);
    } else {
        const LuauTValue* arg1 = stack_slot_or_null(L, 1);
        const int t = arg1 ? arg1->tt : -1;
        if (t == LUA_TTABLE) {
            env_table = extract_gc_or_userdata_ptr(arg1);
        } else if (t == LUA_TFUNCTION) {
            void* cl = extract_gc_or_userdata_ptr(arg1);
            env_table = cl ? read_field<void*>(cl, closure_offsets::kEnv) : nullptr;
        } else if (t == LUA_TTHREAD) {
            void* th = extract_gc_or_userdata_ptr(arg1);
            env_table = th ? read_field<void*>(th, lua_state_offsets::kEnvTable) : nullptr;
        } else {
            luaL_error(L, "failed to get environment");
        }
    }

    if (!env_table) {
        luaL_error(L, "failed to get environment");
    }

    const uint8_t safeenv = read_field<uint8_t>(env_table, 0x03);
    lua_pushboolean(L, safeenv != 0 ? 1 : 0);
    return 1;
}

// 0x1802522d0
int debug_setsafeenv(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1) {
        luaL_error(L, "failed to get environment");
    }

    void* env_table = nullptr;
    const LuauTValue* bool_arg = nullptr;

    if (arg1->tt == LUA_TBOOLEAN) {
        env_table = read_field<void*>(L, lua_state_offsets::kEnvTable);
        bool_arg  = arg1;
    } else {
        if (arg1->tt == LUA_TTABLE) {
            env_table = extract_gc_or_userdata_ptr(arg1);
        } else if (arg1->tt == LUA_TFUNCTION) {
            void* cl = extract_gc_or_userdata_ptr(arg1);
            env_table = cl ? read_field<void*>(cl, closure_offsets::kEnv) : nullptr;
        } else if (arg1->tt == LUA_TTHREAD) {
            void* th = extract_gc_or_userdata_ptr(arg1);
            env_table = th ? read_field<void*>(th, lua_state_offsets::kEnvTable) : nullptr;
        } else {
            luaL_error(L, "failed to get environment");
        }

        const LuauTValue* arg2 = stack_slot_or_null(L, 2);
        if (!arg2 || arg2->tt != LUA_TBOOLEAN) {
            luaL_typeerrorL(L, 2, LUA_TBOOLEAN);
        }
        bool_arg = arg2;
    }

    if (!env_table) {
        luaL_error(L, "failed to get environment");
    }

    const uint8_t flag = (bool_arg->tt != LUA_TNIL && !(bool_arg->tt == LUA_TBOOLEAN && bool_arg->value.b == 0)) ? 1 : 0;
    write_field<uint8_t>(env_table, 0x03, flag);
    return 1;
}

} // namespace open_potassium::apis
