#include "executor_types.hpp"
#include "environment/luau_internal.hpp"
#include "roblox/offsets.hpp"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

namespace open_potassium {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

// @0x18029f320 forwarding entry point (defined below, after the config
// flag getter it depends on).
void forward_redirect_error(const char* message);

namespace {

std::mutex g_ConfigMutex;
std::unordered_map<std::string, bool> g_UiConfigFlags;
bool g_ConsoleAllocated = false;
FILE* g_ConOut = nullptr;
FILE* g_ConIn = nullptr;

// A user-mode pointer is only safe to dereference if VirtualQuery reports a
// committed page with at least the requested access. The original relies on
// structured exception handling; an explicit probe is clearer and does not
// install a vectored handler in the target process.
bool is_committed_readable(const void* ptr, size_t size) {
    if (!ptr || size == 0) return false;
    const uintptr_t begin = reinterpret_cast<uintptr_t>(ptr);
    if (begin + size < begin) return false;

    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(ptr, &mbi, sizeof(mbi)) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;

    const uintptr_t region_end =
        reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return begin + size <= region_end;
}

template <typename T>
bool read_host(const void* address, T& out) {
    if (!is_committed_readable(address, sizeof(T))) return false;
    std::memcpy(&out, address, sizeof(T));
    return true;
}

// Find a direct child of a DataModel by class name. B5 @0x1802c3d20 walks
// the child vector at +0x70 (16-byte shared_ptr entries) and compares the
// std::string at ClassDescriptor+0x08.
uintptr_t find_child_by_name(uintptr_t parent, const char* wanted_class) {
    if (!parent || !wanted_class) return 0;
    if (!is_committed_readable(reinterpret_cast<void*>(parent), 0x80)) return 0;

    auto* child_vector = read_field<uint8_t*>(reinterpret_cast<void*>(parent), 0x70);
    auto* child_end = read_field<uint8_t*>(reinterpret_cast<void*>(parent), 0x78);
    if (!child_vector || !child_end || child_vector >= child_end) {
        return 0;
    }

    // Children are 16-byte shared_ptr entries; the first pointer in each
    // entry is the Instance itself.
    for (uint8_t* it = child_vector; it + 16 <= child_end; it += 16) {
        auto* instance = *reinterpret_cast<uint8_t**>(it);
        if (!instance || !is_committed_readable(instance, 0x20)) continue;

        auto* class_desc = read_field<uint8_t*>(instance, instance_offsets::kClassDescriptor);
        if (!class_desc || !is_committed_readable(class_desc, 0x10)) continue;

        auto* name = read_field<std::string*>(class_desc, instance_offsets::kClassName);
        if (!name || !is_committed_readable(name, sizeof(std::string))) continue;
        if (*name == wanted_class) {
            return reinterpret_cast<uintptr_t>(instance);
        }
    }
    return 0;
}

// The B5 ScriptContext stores its lua_State* as two 32-bit halves at +0x1D8,
// each biased by the low 32 bits of the field address (@0x1802cc7b0).
lua_State* decode_script_context_state(uintptr_t script_context) {
    if (!script_context) return nullptr;
    auto* field = reinterpret_cast<uint8_t*>(script_context) + 0x1D8;
    if (!is_committed_readable(field, 8)) return nullptr;

    const uint32_t lo = *reinterpret_cast<uint32_t*>(field);
    const uint32_t hi = *reinterpret_cast<uint32_t*>(field + 4);
    if (lo == hi) return nullptr;

    const uint32_t bias = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(field));
    const uint64_t value =
        (static_cast<uint64_t>(hi - bias) << 32) | static_cast<uint64_t>(lo - bias);
    auto* state = reinterpret_cast<lua_State*>(value);
    if (!state || !is_committed_readable(state, 0x100)) return nullptr;
    return state;
}

const char kEmbeddedSaveInstanceLua[] =
#include "saveinstance_lua.inc"  // generated from src/lua/saveinstance.lua (tools/gen_lua_inc.py)
;

// Error hook registry used by install_redirect_errors_hooks().
std::mutex g_ErrorHookMutex;
std::unordered_map<lua_State*, int> g_ErrorHookRefs;

int redirect_error_handler(lua_State* L) {
    size_t len = 0;
    const char* message = lua_tolstring(L, 1, &len);
    if (!message) message = "unknown Lua error";
    OutputDebugStringA("[Potassium] ");
    OutputDebugStringA(message);
    OutputDebugStringA("\n");
    if (g_ConOut) {
        std::fprintf(g_ConOut, "[Potassium] %.*s\n", static_cast<int>(len), message);
        std::fflush(g_ConOut);
    }
    forward_redirect_error(message);
    lua_pushlstring(L, message, len);
    return 1;
}

void run_autoexec_directory(lua_State* L) {
    if (!L || g_AutoexecDir.empty()) return;

    std::error_code ec;
    std::vector<std::filesystem::path> scripts;
    for (const auto& entry : std::filesystem::directory_iterator(g_AutoexecDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const auto ext = entry.path().extension().wstring();
        if (ext == L".lua" || ext == L".luau") {
            scripts.push_back(entry.path());
        }
    }
    std::sort(scripts.begin(), scripts.end());

    for (const auto& path : scripts) {
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) continue;
        std::string source((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
        if (source.empty()) continue;

        const std::string chunk_name = "@" + path.filename().string();
        if (compile_and_load_chunk(L, source, chunk_name.c_str()) != 0) {
            const char* err = lua_tolstring(L, -1, nullptr);
            if (err) OutputDebugStringA(err);
            lua_pop(L, 1);
            continue;
        }
        if (lua_pcall(L, 0, 0, 0) != 0) {
            const char* err = lua_tolstring(L, -1, nullptr);
            if (err) OutputDebugStringA(err);
            lua_pop(L, 1);
        }
    }
}

// Connect the scheduler tick to RunService.Heartbeat using the public Lua API.
// The original installs the same tick through a RenderJob vtable trampoline;
// a Heartbeat connection is the non-invasive equivalent and needs no code
// cave in a signed Microsoft DLL.
int scheduler_heartbeat_callback(lua_State* /*L*/) {
    renderjob_scheduler_tick(get_executor_lua_state());
    return 0;
}

void install_scheduler_heartbeat(lua_State* L) {
    if (!L) return;
    const int base = lua_gettop(L);

    lua_getfield(L, LUA_GLOBALSINDEX, "game");
    if (lua_type(L, -1) != LUA_TTABLE) {
        lua_settop(L, base);
        return;
    }

    lua_getfield(L, -1, "GetService");
    lua_pushstring(L, "RunService");
    if (lua_pcall(L, 1, 1, 0) != 0) {
        lua_settop(L, base);
        return;
    }

    lua_getfield(L, -1, "Heartbeat");
    lua_getfield(L, -1, "Connect");
    lua_pushcclosurek(L, &scheduler_heartbeat_callback, "PotassiumHeartbeat", 0, nullptr);
    if (lua_pcall(L, 1, 1, 0) != 0) {
        lua_settop(L, base);
        return;
    }

    // Keep the connection in the registry so it is not collected.
    lua_ref(L, -1);
    lua_settop(L, base);
}

void release_com_object(void* object) {
    if (!object || !is_committed_readable(object, sizeof(void*))) return;
    auto** vtable = *reinterpret_cast<void***>(object);
    if (!vtable || !is_committed_readable(vtable, sizeof(void*) * 3)) return;
    using ReleaseFn = void (*)(void*);
    if (auto release = reinterpret_cast<ReleaseFn>(vtable[2])) {
        release(object);
    }
}

} // namespace

// 0x18022d340: Allocate and initialize external Win32 debug console (AllocConsole + VT100 mode)
void alloc_executor_console() {
    if (g_ConsoleAllocated) {
        if (HWND hwnd = GetConsoleWindow()) {
            ShowWindow(hwnd, SW_SHOW);
        }
        return;
    }
    if (AllocConsole()) {
        SetConsoleTitleA("Potassium");
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        if (hOut != INVALID_HANDLE_VALUE) {
            DWORD mode = 0;
            if (GetConsoleMode(hOut, &mode)) {
                SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
            }
        }
        freopen_s(&g_ConOut, "CONOUT$", "w", stdout);
        freopen_s(&g_ConIn, "CONIN$", "r", stdin);
        g_ConsoleAllocated = true;
    }
}

// 0x18022d910: Hide and free external Win32 console
void free_executor_console() {
    if (!g_ConsoleAllocated) return;
    if (HWND hwnd = GetConsoleWindow()) {
        ShowWindow(hwnd, SW_HIDE);
    }
    if (g_ConOut) {
        std::fclose(g_ConOut);
        g_ConOut = nullptr;
    }
    if (g_ConIn) {
        std::fclose(g_ConIn);
        g_ConIn = nullptr;
    }
    FreeConsole();
    g_ConsoleAllocated = false;
}

// 0x18022d320: Build JSON status packet containing current PID and session info
std::string build_pid_status_json() {
    nlohmann::json status;
    status["pid"] = GetCurrentProcessId();
    status["queued"] = true;
    return status.dump();
}

// 0x1802ce8c0: Enqueue script text onto the executor TaskScheduler queue.
// `script_ptr` points to a std::string; `status_json` is updated with the
// queue acknowledgement sent to the UI/auth socket.
void enqueue_script_for_execution(void* ctx, const char* /*token*/, void* script_ptr, std::string* status_json) {
    auto* script = static_cast<std::string*>(script_ptr);
    if (!script || script->empty()) {
        if (status_json) *status_json = "{\"error\":\"empty script\"}";
        return;
    }

    auto* state = static_cast<lua_State*>(ctx);
    if (!state) state = get_executor_lua_state();

    queue_executor_script(state, *script);
    if (status_json) *status_json = build_pid_status_json();
}

// 0x1802c4410: Persist ImGui menu toggle virtual-key code into `%LOCALAPPDATA%\Potassium\settings.json`
void save_menu_keybind_settings(const uint32_t* vk) {
    if (!vk) return;
    const char* local_app = std::getenv("LOCALAPPDATA");
    if (!local_app) return;

    std::error_code ec;
    const std::filesystem::path settings_dir =
        std::filesystem::path(local_app) / "Potassium";
    std::filesystem::create_directories(settings_dir, ec);
    const std::filesystem::path settings_path = settings_dir / "settings.json";

    nlohmann::json settings;
    {
        std::ifstream in(settings_path, std::ios::binary);
        if (in.is_open()) {
            try {
                in >> settings;
            } catch (const nlohmann::json::exception&) {
                settings = nlohmann::json::object();
            }
        }
    }
    settings["menu_keybind"] = *vk;

    std::ofstream out(settings_path, std::ios::binary | std::ios::trunc);
    if (out.is_open()) {
        out << settings.dump(2) << '\n';
    }
}

// 0x180288b70: Query boolean configuration flag synced from UI WebSocket
bool is_ui_config_flag_enabled(const char* key) {
    if (!key) return false;
    std::lock_guard<std::mutex> lock(g_ConfigMutex);
    const auto it = g_UiConfigFlags.find(key);
    return it != g_UiConfigFlags.end() && it->second;
}

// @0x1804fee88 + 8: the settings map the UI config message writes to. The gate
// and the RakNet/error redirection helpers read it through the lookup above.
void set_ui_config_flag(const std::string& key, bool value) {
    std::lock_guard<std::mutex> lock(g_ConfigMutex);
    g_UiConfigFlags[key] = value;
}

// @0x18029f320: forward one error line to the UI as a standardOutput
// packet, gated on the UI "RedirectErrors" config flag (the original
// checks the RedirectErrors entry at g_UiWebSocket+8 before building
// the packet). Called from the Lua error handler above and from the
// scheduler's compile-error path.
void forward_redirect_error(const char* message) {
    if (!message || !is_ui_config_flag_enabled("RedirectErrors")) return;
    send_ui_standard_output("error", message);
}

// 0x1802a1780 / 0x1802a1880: Register a thread for RedirectErrors output.
// The B5 functions insert a weak-reference entry into an ordered map. This
// reconstruction stores the same relationship as a registry reference: the
// registered error handler is invoked whenever the scheduler reports a compile
// or runtime error for that thread.
void install_redirect_errors_hooks(lua_State* L) {
    if (!L) return;

    std::lock_guard<std::mutex> lock(g_ErrorHookMutex);
    const auto existing = g_ErrorHookRefs.find(L);
    if (existing != g_ErrorHookRefs.end()) return;

    lua_pushcclosurek(L, &redirect_error_handler, "PotassiumErrorHandler", 0, nullptr);
    const int ref = lua_ref(L, -1);
    lua_pop(L, 1);
    g_ErrorHookRefs.emplace(L, ref);
}

// 0x1802cbf20 / 0x18029c5f0: Reset active overlay, queue and Lua WebSocket
// objects on a place transition. Keeping this in one function makes teardown
// ordering explicit: producers stop before the queues are drained.
void reset_overlay_and_websockets_for_reinit() {
    close_executor_websockets();
    clear_drawing_cache();
    reset_executor_queues();
    set_executor_lua_state(nullptr);
}

// 0x1802c3d20: Walk DataModel children to locate ScriptContext.
uintptr_t find_script_context_for_datamodel(uintptr_t datamodel) {
    return find_child_by_name(datamodel, "ScriptContext");
}

// 0x1802cf960: The original hooks the RunService frame signal through a
// code-cave trampoline. Here the same scheduler tick is connected through
// RunService.Heartbeat, which is why the function reports whether the
// executor environment and its heartbeat callback are live.
bool is_scheduler_ready_for_attach() {
    return get_executor_lua_state() != nullptr;
}

// 0x1802cc7b0 / 0x1802cec20: Attach to ScriptContext, install the executor
// environment, connect the scheduler tick and run autoexec/*.lua.
void attach_script_context_and_run_autoexec(uintptr_t script_context) {
    lua_State* base_state = decode_script_context_state(script_context);
    if (!base_state) return;

    lua_State* executor_state = setup_executor_lua_thread(base_state);
    if (!executor_state) return;

    set_executor_lua_state(executor_state);
    install_redirect_errors_hooks(executor_state);
    install_game_metamethod_hooks(executor_state);
    install_scheduler_heartbeat(executor_state);
    run_autoexec_directory(executor_state);
}

// 0x180260250: Release a Drawing/Script object. The B5 deleting destructor
// releases type-specific COM-like members first, then calls the object's own
// deleting destructor with `delete` = 1.
void destroy_drawing_or_script_object(void* /*unused*/, void* object) {
    if (!object) return;
    if (forget_drawing_object(object)) return;
    if (!is_committed_readable(object, 0x140)) return;

    auto* bytes = static_cast<uint8_t*>(object);
    const int32_t type = *reinterpret_cast<int32_t*>(bytes + 0x10);

    if (type == 7) {
        release_com_object(*reinterpret_cast<void**>(bytes + 0x18));
    } else if (type == 8) {
        static constexpr size_t kReleasedMembers[] = {
            0x130, 0x128, 0x120, 0x70, 0x68, 0x78, 0xA0, 0x110, 0x108, 0x118
        };
        for (size_t offset : kReleasedMembers) {
            release_com_object(*reinterpret_cast<void**>(bytes + offset));
        }
    }

    auto** vtable = *reinterpret_cast<void***>(object);
    if (!vtable || !is_committed_readable(vtable, sizeof(void*))) return;
    using DeletingDtor = void (*)(void*, int);
    if (auto dtor = reinterpret_cast<DeletingDtor>(vtable[0])) {
        dtor(object, 1);
    }
}

namespace luau {

bool is_readable_pointer(const void* ptr) {
    return is_committed_readable(ptr, 1);
}

void set_thread_identity_and_caps(lua_State* L, int32_t identity) {
    set_luau_thread_identity(L, identity);
}

lua_State* create_executor_lua_thread(lua_State* base_state) {
    return setup_executor_lua_thread(base_state);
}

void register_executor_environment(lua_State* L) {
    register_all_luau_apis(L);
}

std::string compile_luau_to_rsb1(const std::string& source) {
    std::string out;
    compile_luau_with_rsb1_encoder(nullptr, &out, source);
    return out;
}

std::string decode_rsb1_container(const std::string& data) {
    std::string out;
    decode_rsb1_bytecode_container(nullptr, &out, data);
    return out;
}

std::string read_machine_guid_hwid() {
    return read_machine_guid_str();
}

uint64_t allocate_code_cave_trampoline(void* target_fn) {
    return write_code_cave_trampoline(nullptr, target_fn);
}

void resume_yielded_thread(lua_State* L, int nargs) {
    if (!L) return;
    schedule_thread_resume(nullptr, L, nargs, false);
}

// 0x1802ce460: Read raw script source/bytecode from a LocalScript, Script or
// ModuleScript instance. `decompress` selects RSB1 decoding after the copy.
bool get_script_bytecode_raw(void* script_instance, std::string& out) {
    out.clear();
    if (!script_instance || !is_committed_readable(script_instance, 0x180)) {
        return false;
    }

    auto* bytes = static_cast<uint8_t*>(script_instance);
    auto* class_desc = *reinterpret_cast<uint8_t**>(bytes + instance_offsets::kClassDescriptor);
    if (!class_desc || !is_committed_readable(class_desc, 0x10)) return false;

    auto* class_name = *reinterpret_cast<std::string**>(class_desc + instance_offsets::kClassName);
    if (!class_name || !is_committed_readable(class_name, sizeof(std::string))) return false;

    const std::string& name = *class_name;
    std::string source;
    if (name == "LocalScript") {
        auto* value = reinterpret_cast<std::string*>(bytes + 0x178);
        if (!is_committed_readable(value, sizeof(std::string))) return false;
        source = *value;
    } else if (name == "Script") {
        const int32_t script_type = *reinterpret_cast<int32_t*>(bytes + 0x118);
        if (script_type != 2) return false;
        auto* value = reinterpret_cast<std::string*>(bytes + 0x178);
        if (!is_committed_readable(value, sizeof(std::string))) return false;
        source = *value;
    } else if (name == "ModuleScript") {
        auto* value = reinterpret_cast<std::string*>(bytes + 0x120);
        if (!is_committed_readable(value, sizeof(std::string))) return false;
        source = *value;
    } else {
        return false;
    }

    out = decode_rsb1_container(source);
    if (out.empty()) out = std::move(source);
    return true;
}

} // namespace luau

namespace apis {

const char* get_embedded_saveinstance_lua() {
    return kEmbeddedSaveInstanceLua;
}

} // namespace apis

} // namespace open_potassium
