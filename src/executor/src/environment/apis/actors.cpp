#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

// Global comm-channel table (@_DAT_1804e5cf8 / @_DAT_1804e5d00)
std::unordered_map<int32_t, void*> g_comm_channels;

// Parallel actor/thread -> initialized executor lua_State* map (@_DAT_1804e5bd8)
std::unordered_map<uintptr_t, lua_State*> g_actor_executor_threads;

// Global-state -> per-VM global environment Table* map (@_DAT_1804e5f88)
std::unordered_map<uintptr_t, void*> g_vm_global_envs;

inline const LuauTValue* stack_slot_or_null(lua_State* L, int arg_idx) noexcept {
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    auto* top  = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    LuauTValue* slot = base + (arg_idx - 1);
    return (slot < top) ? slot : nullptr;
}

inline void* extract_userdata_payload(const LuauTValue* tv) noexcept {
    if (!tv) return nullptr;
    if (tv->tt == LUA_TUSERDATA) {
        return static_cast<uint8_t*>(tv->value.gc) + 0x10;
    }
    if (tv->tt == LUA_TLIGHTUSERDATA) {
        return tv->value.p;
    }
    return nullptr;
}

inline bool try_lock_weak_actor(const SharedPtrPair<void>& weak_ref, void*& out_ptr) noexcept {
    out_ptr = nullptr;
    RefCountControlBlock* ctrl = weak_ref.control;
    if (!ctrl) return false;
    long cur = ctrl->uses;
    while (cur != 0) {
        if (InterlockedCompareExchange(&ctrl->uses, cur + 1, cur) == cur) {
            out_ptr = weak_ref.ptr;
            // Release temporary strong ref immediately after reading live status.
            if (InterlockedDecrement(&ctrl->uses) == 0) {
                auto destroy_fn = reinterpret_cast<void (*)(RefCountControlBlock*)>(ctrl->vtable[0]);
                destroy_fn(ctrl);
                if (InterlockedDecrement(&ctrl->weaks) == 0) {
                    auto delete_this_fn = reinterpret_cast<void (*)(RefCountControlBlock*)>(ctrl->vtable[1]);
                    delete_this_fn(ctrl);
                }
            }
            return true;
        }
        cur = ctrl->uses;
    }
    return false;
}

inline void release_weak_control(RefCountControlBlock* ctrl) noexcept {
    if (!ctrl) return;
    if (InterlockedDecrement(&ctrl->weaks) == 0) {
        auto delete_this_fn = reinterpret_cast<void (*)(RefCountControlBlock*)>(ctrl->vtable[1]);
        delete_this_fn(ctrl);
    }
}

void init_parallel_actor_thread(lua_State* actor_main_thread, uintptr_t key,
                                const SharedPtrPair<void>* actor_weak_opt) {
    lua_State* exec_thread = lua_newthread(actor_main_thread);
    g_actor_executor_threads[key] = exec_thread;

    if (actor_weak_opt != nullptr) {
        uint8_t* extra = read_field<uint8_t*>(exec_thread, lua_state_offsets::kUserdata);
        void* new_ptr = nullptr;
        RefCountControlBlock* new_ctrl = actor_weak_opt->control;
        if (new_ctrl) {
            new_ptr = actor_weak_opt->ptr;
            InterlockedIncrement(&new_ctrl->weaks);
        }
        write_field<void*>(extra, 0x58, new_ptr);
        auto* old_ctrl = read_field<RefCountControlBlock*>(extra, 0x60);
        write_field<RefCountControlBlock*>(extra, 0x60, new_ctrl);
        release_weak_control(old_ctrl);
    }

    luaL_sandboxthread(exec_thread);

    void* global_state = read_field<void*>(exec_thread, lua_state_offsets::kGlobalState);
    void* env_table    = read_field<void*>(exec_thread, lua_state_offsets::kEnvTable);
    g_vm_global_envs[reinterpret_cast<uintptr_t>(global_state)] = env_table;

    register_executor_environment(exec_thread);
    set_thread_identity_and_caps(exec_thread, 8);
    install_game_metamethod_hooks(exec_thread);

    // Clear Roblox global-state hook/guard callback slots (@0x18023071d..0x180230750)
    const uint32_t rbx_idx = get_rbx_global_index();
    const size_t slot_off = 0x960 + static_cast<size_t>(rbx_idx) * 0x48;
    write_field<uint64_t>(global_state, slot_off + 0x00, 0);
    write_field<uint64_t>(global_state, slot_off + 0x08, 0);
    write_field<uint64_t>(global_state, slot_off + 0x10, 0);
    write_field<uint64_t>(global_state, 0x5478, 0);
    write_field<uint64_t>(global_state, 0x5480, 0);
}

std::vector<QueuedScriptArg*> capture_extra_script_args(lua_State* L, int first_arg) {
    std::vector<QueuedScriptArg*> captured;
    const int nargs = lua_gettop(L);
    for (int i = first_arg; i <= nargs; ++i) {
        const auto* tv = static_cast<const LuauTValue*>(lua_index2addr(L, i));
        if (tv && tv->tt > LUA_TNIL) {
            auto* arg = new QueuedScriptArg{};
            arg->origin_thread = L;
            lua_push_tvalue(L, tv);
            arg->registry_ref = lua_ref(L, -1);
            lua_pop(L, 1);
            captured.push_back(arg);
        }
    }
    return captured;
}

} // namespace

// 0x18022fee0
int create_comm_channel(lua_State* L) {
    const int32_t channel_id = static_cast<int32_t>(g_comm_channels.size()) + 1;

    lua_getfield(L, LUA_GLOBALSINDEX, "Instance");
    lua_getfield(L, -1, "new");
    lua_pushlstring(L, "BindableEvent", sizeof("BindableEvent") - 1);

    if (lua_pcall(L, 1, 1, 0) != LUA_OK) {
        lua_pop(L, 1);
        luaL_error(L, "failed to create comm channel");
    }

    auto* top = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    const LuauTValue* result_tv = top - 1;
    void* ud_payload = extract_userdata_payload(result_tv);
    if (!ud_payload) {
        lua_pop(L, 1);
        luaL_error(L, "failed to create comm channel");
    }

    // Pin BindableEvent in the registry so it is not garbage-collected.
    lua_ref(L, -1);
    lua_pop(L, 1);

    g_comm_channels[channel_id] = ud_payload;
    lua_pushinteger(L, channel_id);
    push_roblox_instance(L, ud_payload);
    return 2;
}

// 0x1802302a0
int get_comm_channel(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TNUMBER) {
        luaL_typeerrorL(L, 1, LUA_TNUMBER);
    }

    const int32_t channel_id = lua_tointegerx(L, 1, nullptr);
    auto it = g_comm_channels.find(channel_id);
    if (it != g_comm_channels.end() &&
        is_readable_pointer(it->second) &&
        is_readable_pointer(*reinterpret_cast<void**>(it->second))) {
        push_roblox_instance(L, it->second);
        return 1;
    }

    lua_pushnil(L);
    return 1;
}

// 0x1802303f0
int run_on_actor(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TLIGHTUSERDATA) {
        luaL_checkinstance_class(L, 1, "Actor");
    }

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 2, LUA_TSTRING);
    }

    std::vector<ActorThreadEntry> actor_entries;
    collect_actor_threads(L, actor_entries);

    std::set<lua_State*> known_threads;
    for (const auto& entry : actor_entries) {
        known_threads.insert(entry.thread);
    }

    // Extract target key: either the Actor Instance* (from userdata) or raw thread lightuserdata.
    const LuauTValue* raw_arg1 = stack_slot_or_null(L, 1);
    void* payload = extract_userdata_payload(raw_arg1);
    uintptr_t target_key = 0;

    if (raw_arg1 && raw_arg1->tt == LUA_TLIGHTUSERDATA) {
        target_key = reinterpret_cast<uintptr_t>(payload);
        if (g_actor_executor_threads.find(target_key) == g_actor_executor_threads.end()) {
            for (const auto& entry : actor_entries) {
                if (reinterpret_cast<uintptr_t>(entry.thread) == target_key) {
                    init_parallel_actor_thread(entry.thread, target_key, nullptr);
                }
            }
        }
    } else if (payload) {
        target_key = *reinterpret_cast<uintptr_t*>(payload);
    }

    size_t src_len = 0;
    const char* src_ptr = lua_tolstring(L, 2, &src_len);
    std::string source(src_ptr, src_len);

    if (g_actor_executor_threads.find(target_key) == g_actor_executor_threads.end()) {
        for (const auto& entry : actor_entries) {
            void* live_actor = nullptr;
            if (try_lock_weak_actor(entry.actor_weak, live_actor) &&
                reinterpret_cast<uintptr_t>(live_actor) == target_key) {
                if (g_actor_executor_threads.find(target_key) == g_actor_executor_threads.end()) {
                    init_parallel_actor_thread(entry.thread, target_key, &entry.actor_weak);
                    break;
                }
            }
        }
    }

    auto it = g_actor_executor_threads.find(target_key);
    if (it == g_actor_executor_threads.end()) {
        luaL_argerror(L, 1, "actor is not active");
    }

    std::vector<QueuedScriptArg*> args = capture_extra_script_args(L, 3);
    queue_actor_script_execution(it->second, source, args);
    return 0;
}

// 0x180230e90
int get_deleted_actors(lua_State* L) {
    std::vector<ActorThreadEntry> entries;
    collect_actor_threads(L, entries);

    lua_createtable(L, 0, 0);
    int idx = 1;
    for (const auto& entry : entries) {
        if (!entry.actor_weak.control || entry.actor_weak.control->uses == 0) {
            lua_pushinteger(L, idx++);
            lua_pushlightuserdata(L, entry.thread);
            lua_settable(L, -3);
        }
    }
    return 1;
}

// 0x180230f70
int get_actors(lua_State* L) {
    std::vector<ActorThreadEntry> entries;
    collect_actor_threads(L, entries);

    lua_createtable(L, 0, 0);
    int out_idx = 1;

    for (const auto& entry : entries) {
        if (!entry.actor_weak.control || entry.actor_weak.control->uses == 0) {
            continue;
        }

        std::vector<lua_State*> reg_threads;
        collect_registry_threads(entry.thread, reg_threads);

        std::unordered_set<uintptr_t> seen_actors;
        for (lua_State* th : reg_threads) {
            auto* extra = read_field<uint8_t*>(th, lua_state_offsets::kUserdata);
            if (!extra) continue;

            auto* ctrl = read_field<RefCountControlBlock*>(extra, 0x60);
            if (!ctrl) continue;

            SharedPtrPair<void> weak_copy{};
            weak_copy.ptr     = read_field<void*>(extra, 0x58);
            weak_copy.control = ctrl;
            InterlockedIncrement(&ctrl->weaks);

            void* live_actor = nullptr;
            if (try_lock_weak_actor(weak_copy, live_actor)) {
                const auto actor_addr = reinterpret_cast<uintptr_t>(live_actor);
                if (seen_actors.insert(actor_addr).second) {
                    lua_pushinteger(L, out_idx++);
                    SharedPtrPair<void> push_pair{weak_copy.ptr, ctrl};
                    InterlockedIncrement(&ctrl->weaks);
                    push_roblox_instance_shared(L, &push_pair);
                    lua_settable(L, -3);
                }
            }

            release_weak_control(ctrl);
        }
    }

    return 1;
}

// 0x180231430
int is_parallel(lua_State* L) {
    auto* extra = read_field<uint8_t*>(L, lua_state_offsets::kUserdata);
    RefCountControlBlock* actor_ctrl = extra ? read_field<RefCountControlBlock*>(extra, 0x60) : nullptr;
    const bool parallel = (actor_ctrl != nullptr && actor_ctrl->uses != 0);
    lua_pushboolean(L, parallel ? 1 : 0);
    return 1;
}

// 0x180231460
int run_on_thread(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TLIGHTUSERDATA) {
        luaL_typeerrorL(L, 1, LUA_TLIGHTUSERDATA);
    }

    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 2, LUA_TSTRING);
    }

    std::vector<ActorThreadEntry> entries;
    collect_actor_threads(L, entries);

    std::set<lua_State*> known_threads;
    for (const auto& entry : entries) {
        known_threads.insert(entry.thread);
    }

    auto* target_thread = static_cast<lua_State*>(extract_userdata_payload(arg1));
    const auto target_key = reinterpret_cast<uintptr_t>(target_thread);

    if (g_actor_executor_threads.find(target_key) == g_actor_executor_threads.end()) {
        for (const auto& entry : entries) {
            if (entry.thread == target_thread) {
                init_parallel_actor_thread(entry.thread, target_key, nullptr);
            }
        }
    }

    size_t src_len = 0;
    const char* src_ptr = lua_tolstring(L, 2, &src_len);
    std::string source(src_ptr, src_len);

    auto it = g_actor_executor_threads.find(target_key);
    if (it == g_actor_executor_threads.end()) {
        luaL_argerror(L, 1, "actor is not active");
    }

    std::vector<QueuedScriptArg*> args = capture_extra_script_args(L, 3);
    queue_actor_script_execution(it->second, source, args);
    return 0;
}

// 0x180231be0
int get_actor_threads(lua_State* L) {
    std::vector<ActorThreadEntry> entries;
    collect_actor_threads(L, entries);

    lua_createtable(L, 0, 0);
    int idx = 1;
    for (const auto& entry : entries) {
        lua_pushinteger(L, idx++);
        lua_pushlightuserdata(L, entry.thread);
        lua_settable(L, -3);
    }
    return 1;
}

} // namespace open_potassium::apis
