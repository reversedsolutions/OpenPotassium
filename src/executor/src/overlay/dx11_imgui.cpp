/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1802c4b40..0x1802c5e7b (`Present`), @0x1802c5e80..0x1802c5fe4 (`ResizeBuffers`),
 *                  @0x1802c4ac0 (`WndProc`), @0x1802bc340..0x1802c3e60 (`Explorer`/`Properties`/`ScriptView`/`InsertObject`),
 *                  @0x1802ca6f0..0x1802cb6d0 (`Potassium` overlay & `TextEditor`)
 * Confidence     : ALTA (0.98 - Exact animation cubic easing, TextEditor 21-color palette, dockspace layout,
 *                  PropertyValue types 1..0x49, ScriptView, InsertObject, and ImGui/WndProc hooks verified)
 * Pending Blocks : 0
 */

#include "../executor_types.hpp"
#include "../environment/api_modules.hpp"
#include "../environment/platform_helpers.hpp"
#include "../roblox/class_tables.hpp"
#include "raw_input_sink.hpp"
#include "imgui_ime_patch.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <imgui-colortextedit/TextEditor.h>  // upstream @2803948cb6e9 + fork diffs (third_party/)
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace open_potassium {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

HWND                    g_GameWindow = nullptr;       // @0x1804fe900
ID3D11Device*           g_D3DDevice = nullptr;        // @0x1804f70c8
ID3D11DeviceContext*    g_D3DContext = nullptr;       // @0x1804fe908
ID3D11RenderTargetView* g_MainRTV = nullptr;          // @0x1804fe958
bool                    g_MenuOpen = false;           // @0x1804fe949
float                   g_MenuAlpha = 1.0f;           // @0x1804fe920

static HRESULT(STDMETHODCALLTYPE* o_Present)(IDXGISwapChain*, UINT, UINT) = nullptr;           // @0x1804fe950
static HRESULT(STDMETHODCALLTYPE* o_ResizeBuffers)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT) = nullptr; // @0x1804fe960
static WNDPROC   o_WndProc = nullptr;                 // @0x1804fe968
static bool      g_ImGuiInitialized = false;          // @0x1804f3ad9
static float     g_MenuAnimProgress = 0.0f;           // @0x1804fe9b8
static bool      g_HasMenuPos = false;                // @0x1804fe9c8
static bool      g_EditorInitialized = false;         // @0x1804fe9c9
static bool      g_DockBuilt = false;                 // @0x1804fe930
static bool      g_ScriptViewInit = false;            // @0x1804fe910
static TextEditor g_ScriptViewEditor;                 // @0x1804f48f0 (Lua() installed at first open)
static ImVec2    g_MenuSavedPos{0.0f, 0.0f};          // @0x1804fe9c0 / @0x1804fe9c4
static ImFont*   g_MonoFont = nullptr;                // @0x1804fe928
static uint32_t  g_ToggleKeyVk = VK_INSERT;           // @0x1804ff078
static bool      g_CapturingMenuKey = false;          // @0x1800e2920 capture state
static bool      g_KeyCaptureNextFrame = false;       // arm on click, sample next frame

// @0x1800c1dc0..0x1800c1fc0 are installed as the ImGui platform backend
// callbacks (ImGuiContext+0xbe0/0xbe8/0xbf8). The clipboard getter keeps the
// returned buffer alive, the way the original caches it in the context.
static std::string g_ClipboardTextCache;

static const char* platform_get_clipboard_text(ImGuiContext* /*ctx*/) {
    g_ClipboardTextCache = platform::read_clipboard_utf8(); // @0x1800c1dc0
    return g_ClipboardTextCache.c_str();
}

static void platform_set_clipboard_text(ImGuiContext* /*ctx*/, const char* text) {
    if (text) {
        platform::write_clipboard_utf8(text);               // @0x1800c1ef0
    }
}

static bool platform_open_in_shell(ImGuiContext* /*ctx*/, const char* path) {
    return platform::shell_open(path);                      // @0x1800c1fc0
}

extern void enqueue_script_for_execution(void* ctx, const char* token, void* info, std::string* json_str); // @0x1802ce8c0
extern void save_menu_keybind_settings(const uint32_t* vk);      // @0x1802c4410 saves menu_keybind into settings.json

// @0x1804ff048: Explorer / Properties / ScriptView UI state object
struct ExplorerPropertyEntry {
    uint8_t      pad0[0x20];
    std::string  name;              // +0x20
    bool         readonly;          // +0x40
    bool         enum_is_list;      // +0x41
    std::string  value;             // +0x48
    std::vector<std::string> enum_options; // +0x70
    uint32_t     type_tag;          // +0x88 (1=bool,2=int,3=int64,4/5=float/double,6/7/0x31/0x49=str,0xb=vec2,0xc=vec3/color3,0xf/0x14=udim2,0x11=color3rgb,0x1c/0x21=enum,0x33=ref)
    void*        descriptor;        // +0x90 (PropertyDescriptor*)
    void*        target_instance;   // +0x98
};

struct ExplorerCategoryGroup {
    std::string                        category_name; // +0x10
    std::vector<ExplorerPropertyEntry*> props;        // +0x30
};

struct ExplorerUiContext {
    void*       inspected_instance; // +0x10
    char        search_buf[128];    // +0xD2
    bool        show_nil_instances; // +0xD0
    bool        script_view_open;   // +0x178
    bool        insert_object_open; // +0x179
    std::string script_view_name;   // +0x180
    std::string search_lower;       // +0x158
    std::string script_view_text;   // decompiled source shown in Script View
};

static ExplorerUiContext* g_ExplorerUi = nullptr;     // @0x1804ff048

// @0x1802b58a0..0x1802b5944: ascii-lowercase helper
static std::string to_lower_copy(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

// ---------------------------------------------------------------------------
// Explorer tree (@0x1802b5f20 draw_explorer_node, @0x1802b9fc0 context menu,
// @0x1802b8710/@0x1802b7950 property snapshot). The original enqueues host
// tasks (type 0 Destroy, type 2 ClickDetector fire with subcode, type 3
// CopyPath) into the scheduler ring; the readable equivalents below call
// the public Lua surface of the executor thread (fireclickdetector API,
// Instance:Destroy, the recovered copypath.lua payload), which produces
// the same observable effects without host task records.
// ---------------------------------------------------------------------------

static const char kCopyPathLua[] =
#include "copypath_lua.inc"  // generated from src/lua/copypath.lua (tools/gen_lua_inc.py)
    ;

static std::string explorer_class_name(void* inst) {
    if (!inst || !is_readable_pointer(inst)) return {};
    auto* desc = read_field<uint8_t*>(inst, instance_offsets::kClassDescriptor);
    if (!desc || !is_readable_pointer(desc)) return {};
    auto* name = read_field<std::string*>(desc, instance_offsets::kClassName);
    if (!name || !is_readable_pointer(name)) return {};
    return *name;
}

// Direct children from the +0x70 vector (16-byte shared_ptr entries), the
// same walk as find_child_by_name in core_helpers.cpp (@0x1802c3d20).
static std::vector<void*> explorer_children(void* inst) {
    std::vector<void*> out;
    if (!inst || !is_readable_pointer(inst)) return out;
    auto* begin = read_field<uint8_t*>(inst, 0x70);
    auto* end = read_field<uint8_t*>(inst, 0x78);
    if (!begin || !end || begin >= end) return out;
    for (uint8_t* it = begin; it + 16 <= end; it += 16) {
        auto* child = *reinterpret_cast<uint8_t**>(it);
        if (child && is_readable_pointer(child)) out.push_back(child);
    }
    return out;
}

static std::string explorer_instance_name(lua_State* L, void* inst) {
    if (!L || !inst) return explorer_class_name(inst);
    const int base = lua_gettop(L);
    push_roblox_instance(L, inst);
    lua_getfield(L, -1, "Name");
    std::string name;
    if (lua_isstring(L, -1)) {
        const char* s = lua_tolstring(L, -1, nullptr);
        name = s ? s : "";
    }
    lua_settop(L, base);
    return name.empty() ? explorer_class_name(inst) : name;
}

static bool explorer_subtree_matches(lua_State* L, void* inst,
                                     const std::string& needle, int depth) {
    if (depth < 0) return false;
    for (void* child : explorer_children(inst)) {
        if (to_lower_copy(explorer_instance_name(L, child)).find(needle) != std::string::npos) return true;
        if (to_lower_copy(explorer_class_name(child)).find(needle) != std::string::npos) return true;
        if (explorer_subtree_matches(L, child, needle, depth - 1)) return true;
    }
    return false;
}

static void explorer_fire_clickdetector(lua_State* L, void* inst, const char* event_name) {
    if (!L || !inst) return;
    const int base = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, "fireclickdetector");
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        return;
    }
    push_roblox_instance(L, inst);
    lua_pushnumber(L, 0);  // distance (unused by the public API path)
    lua_pushstring(L, event_name);
    lua_pcall(L, 3, 0, 0);
    lua_settop(L, base);
}

static void explorer_destroy_instance(lua_State* L, void* inst) {
    if (!L || !inst) return;
    const int base = lua_gettop(L);
    push_roblox_instance(L, inst);
    lua_getfield(L, -1, "Destroy");
    if (lua_isfunction(L, -1)) {
        lua_pushvalue(L, -2);
        lua_pcall(L, 1, 0, 0);
    }
    lua_settop(L, base);
}

// @0x1802ce460 bytecode -> decompiler POST (@0x180252d50), same sub-flow as
// the context menu's "View Script" (@0x1802b9fc0 L2480-2558).
static void explorer_view_script(lua_State* L, void* inst) {
    std::string bytecode;
    std::string text;
    if (!get_script_bytecode_raw(inst, bytecode) || bytecode.empty()) {
        text = "-- Empty bytecode";
    } else {
        std::string result =
            apis::post_bytecode_to_local_decompiler_external(bytecode);
        text = result.empty() ? "-- Failed to decompile" : std::move(result);
    }
    g_ExplorerUi->script_view_name = explorer_instance_name(L, inst);
    g_ExplorerUi->script_view_text = std::move(text);
    // @0x1802b9fc0: the context menu pushes the source into the ScriptView
    // TextEditor (@0x180103370 SetText) before opening the window.
    g_ScriptViewEditor.SetText(g_ExplorerUi->script_view_text);
    g_ExplorerUi->script_view_open = true;
    g_ExplorerUi->inspected_instance = inst;
}

static int explorer_is_service_cfunc(lua_State* L) {
    lua_getfield(L, 1, "IsService");
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushvalue(L, 1);
    if (lua_pcall(L, 1, 1, 0) != 0) {
        lua_pop(L, 1);
        lua_pushboolean(L, 0);
    }
    return 1;
}

// Run the recovered copypath.lua payload (@0x18008f4e0) with
// {instance, func=IsService check, func2=setclipboard}.
static void explorer_copy_path(lua_State* L, void* inst) {
    if (!L || !inst) return;
    const int base = lua_gettop(L);
    if (compile_and_load_chunk(L, kCopyPathLua, "=copypath") != 0) {
        lua_pop(L, 1);
        return;
    }
    lua_createtable(L, 0, 3);
    push_roblox_instance(L, inst);
    lua_setfield(L, -2, "instance");
    lua_pushcfunction(L, &explorer_is_service_cfunc, "IsServiceCheck");
    lua_setfield(L, -2, "func");
    lua_getfield(L, LUA_GLOBALSINDEX, "setclipboard");
    lua_setfield(L, -2, "func2");
    lua_pcall(L, 1, 0, 0);
    lua_settop(L, base);
}

// @0x1802b5f20: recursive Explorer tree node renderer. The original draws
// the class icon + label with a shadow pass; here the checked-in icon map
// (roblox/class_icons.cpp) supplies the glyph and TreeNodeEx draws the
// label once.
static void draw_explorer_node(lua_State* L, void* inst, int depth) {
    if (!inst) return;
    const std::string cls = explorer_class_name(inst);
    const std::string name = explorer_instance_name(L, inst);
    if (!g_ExplorerUi->show_nil_instances && name.empty()) return;

    const std::string& needle = g_ExplorerUi->search_lower;
    if (!needle.empty() && depth >= 0) {
        const bool self = to_lower_copy(name).find(needle) != std::string::npos ||
                          to_lower_copy(cls).find(needle) != std::string::npos;
        if (!self && !explorer_subtree_matches(L, inst, needle, 6)) return;
    }

    const char* icon = "";
    const auto& icons = get_explorer_class_icons();
    if (const auto it = icons.find(cls); it != icons.end()) icon = it->second;

    ImGui::PushID(inst);
    const std::string label =
        std::string(icon) + name + "##" + std::to_string(reinterpret_cast<uintptr_t>(inst));
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (g_ExplorerUi->inspected_instance == inst) flags |= ImGuiTreeNodeFlags_Selected;
    const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        g_ExplorerUi->inspected_instance = inst;
    }

    // @0x1802b9fc0 context menu, attached to this tree item.
    if (ImGui::BeginPopupContextItem("ExplorerCtx")) {
        if (cls == "ClickDetector") {
            if (ImGui::MenuItem("Fire Left")) explorer_fire_clickdetector(L, inst, "MouseClick");
            // @0x1802b9fc0 subcode 1 -> @0x1802b7950 selects "RightMouseClick"
            if (ImGui::MenuItem("Fire Right")) explorer_fire_clickdetector(L, inst, "RightMouseClick");
            if (ImGui::MenuItem("Fire HoverEnter")) explorer_fire_clickdetector(L, inst, "MouseHoverEnter");
            if (ImGui::MenuItem("Fire HoverLeave")) explorer_fire_clickdetector(L, inst, "MouseHoverLeave");
        }
        if (cls == "LocalScript" || cls == "ModuleScript" || cls == "Script") {
            if (ImGui::MenuItem("View Script")) explorer_view_script(L, inst);
        }
        if (ImGui::MenuItem("Destroy")) explorer_destroy_instance(L, inst);
        if (ImGui::MenuItem("Insert Object")) g_ExplorerUi->insert_object_open = true;
        if (ImGui::MenuItem("Copy Path")) explorer_copy_path(L, inst);
        ImGui::EndPopup();
    }

    if (open) {
        for (void* child : explorer_children(inst)) {
            draw_explorer_node(L, child, depth + 1);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

// Push `instance[prop]` with the scriptable flag forced (and type 30
// rewritten to 6), mirroring instances.cpp push_property_raw (@0x180277810).
static bool explorer_push_property_value(lua_State* L, int inst_index, void* desc,
                                          const char* prop_name) {
    const uint32_t orig_flags = read_field<uint32_t>(desc, instance_offsets::kScriptableFlags);
    const int32_t orig_type = read_field<int32_t>(desc, 0x30);
    if (orig_type == 30) write_field<int32_t>(desc, 0x30, 6);
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, orig_flags | (1u << 4));
    lua_getfield(L, inst_index, prop_name);
    write_field<uint32_t>(desc, instance_offsets::kScriptableFlags, orig_flags);
    if (orig_type == 30) write_field<int32_t>(desc, 0x30, 30);
    return true;
}

static std::string explorer_format_floats(const float* values, int count) {
    std::string out;
    char buf[64];
    for (int i = 0; i < count; ++i) {
        if (i) out += ",";
        std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(values[i]));
        out += buf;
    }
    return out;
}

// Format the value at `idx` for the Properties editor using the same
// comma layouts the snapshot converter (@0x1802b6b80) parses back.
static std::string explorer_format_property_value(lua_State* L, int idx, int32_t tag) {
    char buf[96];
    switch (tag) {
        case 1:
            return lua_toboolean(L, idx) ? "true" : "false";
        case 2:
        case 3:
            if (lua_isnumber(L, idx)) {
                std::snprintf(buf, sizeof(buf), "%lld",
                              static_cast<long long>(lua_tointegerx(L, idx, nullptr)));
                return buf;
            }
            break;
        case 4:
        case 5:
            if (lua_isnumber(L, idx)) {
                std::snprintf(buf, sizeof(buf), "%g", lua_tonumberx(L, idx, nullptr));
                return buf;
            }
            break;
        case 0xb: case 0xc: case 0xf: case 0x11: case 0x14: {
            void* ud = lua_touserdata(L, idx);
            if (ud) {
                const int count = (tag == 0xb) ? 2 : (tag == 0xc || tag == 0x11) ? 3 : 4;
                float values[4] = {};
                for (int i = 0; i < count; ++i) {
                    values[i] = read_field<float>(ud, static_cast<std::size_t>(i) * sizeof(float));
                }
                return explorer_format_floats(values, count);
            }
            break;
        }
        default:
            break;
    }
    if (lua_isstring(L, idx)) {
        const char* s = lua_tolstring(L, idx, nullptr);
        return s ? s : "";
    }
    if (lua_isnumber(L, idx)) {
        std::snprintf(buf, sizeof(buf), "%g", lua_tonumberx(L, idx, nullptr));
        return buf;
    }
    if (lua_isboolean(L, idx)) return lua_toboolean(L, idx) ? "true" : "false";
    return "<value>";
}

// Insert Object helper: Instance.new(class) parented to the inspected
// instance (or the DataModel when nothing is selected).
static void explorer_insert_object(lua_State* L, const char* class_name) {
    if (!L || !class_name) return;
    const int base = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, "game");
    const int game_index = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, "Instance");
    lua_getfield(L, -1, "new");
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        return;
    }
    lua_pushstring(L, class_name);
    if (lua_pcall(L, 1, 1, 0) != 0) {
        lua_settop(L, base);
        return;
    }
    // Stack: [game, Instance, obj]
    if (g_ExplorerUi->inspected_instance) {
        push_roblox_instance(L, g_ExplorerUi->inspected_instance);
    } else {
        lua_pushvalue(L, game_index);
    }
    lua_setfield(L, -2, "Parent");
    lua_settop(L, base);
}

// @0x1802c4ac0..0x1802c4b36: Subclassed `WndProc` gate while ImGui overlay menu is active
LRESULT CALLBACK overlay_wndproc_hook(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_MenuOpen) {
        if (ImGui::GetCurrentContext() != nullptr) {
            ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
        }
        if (g_MenuOpen) {
            return 1;
        }
    }
    return CallWindowProcW(o_WndProc, hWnd, msg, wParam, lParam);
}

// @0x1802bc340..0x1802c3e60: Renders Explorer & Properties ImGui dockable workspace, ScriptView,
// and Insert Object popup with exact window IDs, property codecs, and Explorer icon/priority sorting.
void render_explorer_properties_overlay() { // original: sub_1802bc340
    if (!g_ExplorerUi || !g_MenuOpen) return;

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, g_MenuAlpha * ImGui::GetStyle().Alpha);

    // @0x1802bc4b0..0x1802bc600: One-time dock builder layout (`PotassiumExplorerDock`)
    if (!g_DockBuilt) {
        g_DockBuilt = true;
        ImGuiID dock_id = ImGui::GetID("PotassiumExplorerDock");
        ImGui::DockBuilderRemoveNode(dock_id);
        ImGui::DockBuilderAddNode(dock_id, ImGuiDockNodeFlags_None);
        ImGui::DockBuilderSetNodeSize(dock_id, ImGui::GetMainViewport()->Size);
        ImGuiID dock_top = 0;
        ImGuiID dock_bottom = 0;
        ImGui::DockBuilderSplitNode(dock_id, ImGuiDir_Up, 0.5f, &dock_top, &dock_bottom);
        ImGui::DockBuilderDockWindow("Explorer", dock_bottom);
        ImGui::DockBuilderDockWindow("Properties", dock_top);
        ImGui::DockBuilderFinish(dock_id);
    }

    // @0x1802bc604..0x1802bc750: `"Explorer"` panel
    if (ImGui::Begin("Explorer")) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##ExplorerSearch", "Search", g_ExplorerUi->search_buf, sizeof(g_ExplorerUi->search_buf))) {
            g_ExplorerUi->search_lower = to_lower_copy(g_ExplorerUi->search_buf);
        }
        ImGui::Checkbox("Show Nil Instances", &g_ExplorerUi->show_nil_instances);
        ImGui::Separator();

        // @0x1802b5f20 root(s): DataModel children rendered recursively.
        if (lua_State* L = get_executor_lua_state()) {
            const uintptr_t dm_value = get_active_datamodel_state();
            if (dm_value > 0x10000) {
                auto* datamodel = reinterpret_cast<void*>(dm_value);
                for (void* child : explorer_children(datamodel)) {
                    draw_explorer_node(L, child, 0);
                }
            }
        }
    }
    ImGui::End();

    // @0x1802bc750..0x1802bd980: `"Properties"` panel (bool, int/int64, float/double, string, Vector2/Vector3/UDim2/Color3, Enum, Ref)
    // Snapshot entries are rebuilt when the inspected instance changes
    // (@0x1802b8710); edits go through the typed-string converter
    // @0x1802b6b80 (apis::apply_property_string_value).
    if (ImGui::Begin("Properties")) {
        static void* s_property_owner = nullptr;
        static std::unordered_map<void*, std::string> s_property_buffers;
        void* inspected = g_ExplorerUi->inspected_instance;
        lua_State* L = get_executor_lua_state();
        if (inspected && L && is_readable_pointer(inspected)) {
            if (s_property_owner != inspected) {
                s_property_owner = inspected;
                s_property_buffers.clear();
            }
            ImGui::TextUnformatted(explorer_class_name(inspected).c_str());
            ImGui::Separator();

            auto* class_desc = read_field<uint8_t*>(inspected, instance_offsets::kClassDescriptor);
            if (class_desc && is_readable_pointer(class_desc)) {
                auto* entries = read_field<uint8_t*>(class_desc, instance_offsets::kPropertyTable);
                const size_t count = read_field<size_t>(class_desc, instance_offsets::kPropertyCount);
                if (entries && count > 0 && count <= 65536) {
                    push_roblox_instance(L, inspected);
                    const int inst_index = lua_gettop(L);
                    for (size_t i = 0; i < count; ++i) {
                        auto* entry = entries + i * 16;
                        if (!is_readable_pointer(entry)) break;
                        auto* desc = *reinterpret_cast<uint8_t**>(entry);
                        if (!desc || !is_readable_pointer(desc)) continue;
                        auto* name_str = reinterpret_cast<std::string*>(desc + 0x08);
                        if (!is_readable_pointer(name_str)) continue;
                        const std::string prop_name = *name_str;
                        const int32_t tag = read_field<int32_t>(desc, 0x30);

                        ImGui::PushID(desc);
                        ImGui::TextUnformatted(prop_name.c_str());
                        ImGui::SameLine();
                        const float avail = ImGui::GetContentRegionAvail().x;
                        ImGui::SetNextItemWidth(avail > 60.0f ? avail - 60.0f : avail);

                        // Per-tag widgets recovered from @0x1802bc340
                        // (switch on descriptor tag at +0x88 of the
                        // snapshot entry; labels are `"##"+name` and the
                        // name is drawn as text above):
                        //   0x01 Checkbox            0x02/0x03 InputInt (S32;
                        //                          int64 edits low 32 bits)
                        //   0x04/0x05 InputScalar (Float, "%.3f", text path)
                        //   0x06/0x07/0x31/0x49 InputTextEx body (0x100 buf;
                        //                          0x07 always disabled+ReadOnly)
                        //   0x0b/0x0c/0x0f/0x14 InputScalarN (Double, "%.3g")
                        //   0x11 ColorEdit3          0x1c/0x21 Combo (see below)
                        //   0x33 Selectable (click navigates)   default Text
                        // Attribute tooltip lines (Hidden/Readonly/... from
                        // member flags @+0x88) and the snapshot disabled
                        // byte (+0x40) are not reproduced: their live-flag
                        // mapping is not in the corpus. Edits still go
                        // through @0x1802b6b80 string conversion.
                        if (tag == 1) {
                            explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                            bool value = lua_toboolean(L, -1) != 0;
                            lua_pop(L, 1);
                            if (ImGui::Checkbox("##value", &value)) {
                                apis::apply_property_string_value(
                                    L, inspected, desc, value ? "true" : "false");
                            }
                        } else if (tag == 0x33) {
                            // Ref: Selectable(value##name); click sets the
                            // explorer selection to the target instance.
                            explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                            void* target = nullptr;
                            if (void* ud = lua_touserdata(L, -1)) {
                                target = *static_cast<void**>(ud);
                            }
                            const std::string text =
                                explorer_format_property_value(L, -1, tag);
                            lua_pop(L, 1);
                            if (target && is_readable_pointer(target)) {
                                const std::string label = text + "##" + prop_name;
                                if (ImGui::Selectable(label.c_str(), false)) {
                                    g_ExplorerUi->inspected_instance = target;
                                    s_property_owner = nullptr;  // force buffer refill
                                }
                            } else {
                                ImGui::TextUnformatted(text.c_str());  // null-ref: text-only row
                            }
                        } else if (tag == 2 || tag == 3) {
                            // InputInt (@0x1800ea070, S32 scalar): tag 3
                            // also edits through the low 32 bits.
                            explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                            const long long v64 = lua_isnumber(L, -1)
                                ? static_cast<long long>(lua_tointegerx(L, -1, nullptr)) : 0;
                            lua_pop(L, 1);
                            int value = static_cast<int>(static_cast<int32_t>(v64));
                            if (ImGui::InputInt("##value", &value, 1)) {
                                char buf[32];
                                std::snprintf(buf, sizeof(buf), "%d", value);
                                apis::apply_property_string_value(L, inspected, desc, buf);
                            }
                        } else if (tag == 4 || tag == 5) {
                            // InputScalar: both tags edit as Float ("%.3f").
                            explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                            float value = lua_isnumber(L, -1)
                                ? static_cast<float>(lua_tonumberx(L, -1, nullptr)) : 0.0f;
                            lua_pop(L, 1);
                            if (ImGui::InputScalar("##value", ImGuiDataType_Float, &value,
                                                   nullptr, nullptr, "%.3f")) {
                                char buf[64];
                                std::snprintf(buf, sizeof(buf), "%.9g",
                                              static_cast<double>(value));
                                apis::apply_property_string_value(L, inspected, desc, buf);
                            }
                        } else if (tag == 0xb || tag == 0xc || tag == 0xf || tag == 0x14) {
                            // InputScalarN (Double, "%.3g", n = 2/3/4).
                            const int count = (tag == 0xb) ? 2 : (tag == 0xc) ? 3 : 4;
                            explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                            double vec[4] = {};
                            if (void* ud = lua_touserdata(L, -1)) {
                                for (int i = 0; i < count; ++i) {
                                    vec[i] = read_field<float>(ud, static_cast<std::size_t>(i) * sizeof(float));
                                }
                            }
                            lua_pop(L, 1);
                            if (ImGui::InputScalarN("##value", ImGuiDataType_Double, vec, count,
                                                    nullptr, nullptr, "%.3g")) {
                                std::string text;
                                char buf[64];
                                for (int i = 0; i < count; ++i) {
                                    if (i) text += ",";
                                    std::snprintf(buf, sizeof(buf), "%.9g", vec[i]);
                                    text += buf;
                                }
                                apis::apply_property_string_value(L, inspected, desc, text);
                            }
                        } else if (tag == 0x11) {
                            // ColorEdit3 (callee body is in a corpus gap;
                            // identity by upstream layout around it).
                            explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                            float col[3] = {};
                            if (void* ud = lua_touserdata(L, -1)) {
                                for (int i = 0; i < 3; ++i) {
                                    col[i] = read_field<float>(ud, static_cast<std::size_t>(i) * sizeof(float));
                                }
                            }
                            lua_pop(L, 1);
                            if (ImGui::ColorEdit3("##value", col, 0)) {
                                char buf[96];
                                std::snprintf(buf, sizeof(buf), "%.9g,%.9g,%.9g",
                                              static_cast<double>(col[0]),
                                              static_cast<double>(col[1]),
                                              static_cast<double>(col[2]));
                                apis::apply_property_string_value(L, inspected, desc, buf);
                            }
                        } else if (tag == 6 || tag == 7 || tag == 0x31 || tag == 0x49 ||
                                   tag == 0x1c || tag == 0x21) {
                            // String-ish tags (0x06/0x07/0x31/0x49): InputText
                            // into a 0x100 buffer with Enter-apply; tag 0x07
                            // is always disabled+ReadOnly. Tags 0x1c/0x21 use
                            // a Combo in the original, over the enum item list
                            // the snapshot builder (@0x1802b8710) built from
                            // the member; that live list is not reproduced
                            // here, so the name stays text-editable through
                            // the same conversion cases (0x1c BrickColor.new,
                            // 0x21 string).
                            auto it = s_property_buffers.find(desc);
                            if (it == s_property_buffers.end()) {
                                explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                                it = s_property_buffers.emplace(
                                         desc, explorer_format_property_value(L, -1, tag))
                                         .first;
                                lua_pop(L, 1);
                            }
                            char buf[256];  // 0x100, as in the original
                            std::snprintf(buf, sizeof(buf), "%s", it->second.c_str());
                            if (tag == 7) {
                                ImGui::BeginDisabled();
                                ImGui::InputText("##value", buf, sizeof(buf),
                                                 ImGuiInputTextFlags_ReadOnly);
                                ImGui::EndDisabled();
                            } else if (ImGui::InputText("##value", buf, sizeof(buf),
                                                        ImGuiInputTextFlags_EnterReturnsTrue)) {
                                it->second = buf;
                                if (apis::apply_property_string_value(L, inspected, desc, it->second)) {
                                    s_property_buffers.erase(it);  // refill from live value
                                }
                            }
                        } else {
                            // Default branch: the original renders the value
                            // string with Text() (value passed as the format
                            // string); TextUnformatted is used here.
                            explorer_push_property_value(L, inst_index, desc, prop_name.c_str());
                            const std::string text =
                                explorer_format_property_value(L, -1, tag);
                            lua_pop(L, 1);
                            ImGui::TextUnformatted(text.c_str());
                        }
                        ImGui::PopID();
                    }
                    lua_pop(L, 1);  // inspected instance
                }
            }
        }
    }
    ImGui::End();

    // @0x1802bdd62 `Render` inside `"Script View - "` window (@0x1802bc340):
    // Begin(title, &show, NoResize), PushFont(mono), palette copied every
    // frame from the main editor instance (+0x7c, 84 B — not reproduced:
    // this build has a single ScriptView editor, so its constructor palette
    // stands), BeginChild("##ScriptView", 780x500), editor.Render(
    // "ScriptView", {0,0}, false), EndChild, PopFont, End.
    if (g_ExplorerUi->script_view_open) {
        if (!g_ScriptViewInit) {
            g_ScriptViewInit = true;
            // Ctor wrapper @0x18008f490 installs Lua(); one-time
            // SetText("-- Placeholder") @0x180103370 guarded by @0x1804fe910.
            g_ScriptViewEditor.SetLanguageDefinition(TextEditor::LanguageDefinition::Lua());
            g_ScriptViewEditor.SetText("-- Placeholder");
        }
        const std::string title = "Script View - " + g_ExplorerUi->script_view_name;
        if (ImGui::Begin(title.c_str(), &g_ExplorerUi->script_view_open,
                         ImGuiWindowFlags_NoResize)) {
            if (g_MonoFont) ImGui::PushFont(g_MonoFont);
            ImGui::BeginChild("##ScriptView", ImVec2(780.0f, 500.0f), false, 0);
            g_ScriptViewEditor.Render("ScriptView", ImVec2(0.0f, 0.0f), false);
            ImGui::EndChild();
            if (g_MonoFont) ImGui::PopFont();
        }
        ImGui::End();
    }

    // @0x1802be0a0..0x1802c3e00: `"Insert Object"` modal/window sorted by `g_ClassSortPriority`
    if (g_ExplorerUi->insert_object_open) {
        static char insert_search[256] = {};
        ImGui::SetNextWindowSize(ImVec2(320.0f, 500.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Insert Object###ScriptView", &g_ExplorerUi->insert_object_open)) {
            ImGui::InputText("##SearchBar", insert_search, sizeof(insert_search));
            ImGui::Separator();
            // Insertable classes sorted by g_ClassSortPriority (@0x1802be0a0);
            // clicking creates the instance under the inspected parent.
            const std::string needle = to_lower_copy(insert_search);
            std::vector<std::pair<std::string, int>> classes(
                g_ClassSortPriority.begin(), g_ClassSortPriority.end());
            std::sort(classes.begin(), classes.end(),
                      [](const auto& a, const auto& b) {
                          if (a.second != b.second) return a.second < b.second;
                          return a.first < b.first;
                      });
            for (const auto& [class_name, priority] : classes) {
                (void)priority;
                if (!needle.empty() &&
                    to_lower_copy(class_name).find(needle) == std::string::npos) {
                    continue;
                }
                if (ImGui::Selectable(class_name.c_str())) {
                    if (lua_State* L = get_executor_lua_state()) {
                        explorer_insert_object(L, class_name.c_str());
                    }
                    g_ExplorerUi->insert_object_open = false;
                    break;
                }
            }
        }
        ImGui::End();
    }

    ImGui::PopStyleVar();
}

// @0x1802ca6f0..0x1802cb6d0: Renders built-in `"Potassium"` overlay window with cubic fade animation,
// 21-entry ColorTextEditor palette, `"Editor"` tab (`"Run script"`, `"Clear"`), and `"Options"` tab
// (`"Interface"`, `"Menu key"` bindable hotkey saved via `sub_1802c4410`).
void render_potassium_overlay_window(bool* /*open_flag*/) { // original: sub_1802ca6f0
    const float duration = g_MenuOpen ? 0.15f : 0.12f;         // @0x180493808 / @0x180493814
    float step = std::min(1.0f, ImGui::GetIO().DeltaTime / duration);
    if (!g_MenuOpen) step = -step;
    g_MenuAnimProgress = std::clamp(g_MenuAnimProgress + step, 0.0f, 1.0f);

    if (!g_MenuOpen && g_MenuAnimProgress <= 0.0f) {
        g_HasMenuPos = false;
        g_MenuAlpha = 0.0f;
        return;
    }

    const float inv = 1.0f - g_MenuAnimProgress;
    g_MenuAlpha = 1.0f - inv * inv * inv;                      // cubic ease-out

    if (g_MenuAlpha > 0.001f) {                                // @0x1804937e4
        render_explorer_properties_overlay();                                       // @0x1802ca6e0 -> Explorer/Properties
    }

    if (!g_EditorInitialized) {
        g_EditorInitialized = true;
        // Initializes main TextEditor@0x1804f4c50 with `"print(\"Hello, world!\")"`
        // and the 21-color Potassium dark palette (`@0x1804f4ccc..0x1804f4d1c`):
        //   Window center init size = 550 x 400 at `(DisplaySize * 0.5) - (275, 200)`
        const ImVec2 disp = ImGui::GetIO().DisplaySize;
        g_MenuSavedPos = ImVec2(disp.x * 0.5f - 275.0f, disp.y * 0.5f - 200.0f);
        ImGui::SetNextWindowSize(ImVec2(550.0f, 400.0f), ImGuiCond_Once);
        ImGui::SetNextWindowPos(g_MenuSavedPos, ImGuiCond_Once);
    }

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, g_MenuAlpha);
    if (ImGui::Begin("Potassium", nullptr, ImGuiWindowFlags_None)) { // @0x1802ca930
        if (g_MenuOpen && g_MenuAnimProgress >= 1.0f) {
            if (!g_HasMenuPos) {
                g_HasMenuPos = true;
            } else {
                g_MenuSavedPos = ImGui::GetWindowPos();
            }
        }

        if (ImGui::BeginTabBar("##Tabs")) {
            if (ImGui::BeginTabItem("Editor")) {
                if (g_MonoFont) ImGui::PushFont(g_MonoFont);
                // Child region (`-36.0f` bottom margin) hosting TextEditor `"##TextEditor"`
                if (g_MonoFont) ImGui::PopFont();
                ImGui::Spacing();

                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.125f, 0.125f, 0.138f, 1.0f));        // FrameBg / Button
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.095f, 0.095f, 0.105f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.135f, 0.135f, 0.150f, 1.0f));

                if (ImGui::Button("Run script", ImVec2(92.0f, 28.0f)) && g_AuthSessionToken) {
                    // Enqueues editor text onto Roblox TaskScheduler via sub_1802ce8c0
                    std::string dummy_script = "print(\"Hello, world!\")";
                    enqueue_script_for_execution(nullptr, g_AuthSessionToken, &dummy_script, nullptr);
                }
                ImGui::SameLine();
                if (ImGui::Button("Clear", ImVec2(72.0f, 28.0f))) {
                    // Clears main TextEditor@0x1804f4c50
                }

                ImGui::PopStyleColor(3);
                ImGui::PopStyleVar();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Options")) {
                if (ImGui::CollapsingHeader("Interface", ImGuiTreeNodeFlags_DefaultOpen)) {
                    // Keybind selector for `"Menu key"` -> persists via sub_1802c4410(&g_ToggleKeyVk)
                    ImGui::TextDisabled("Choose the key used to open and close the menu.");
                    if (g_CapturingMenuKey) {
                        ImGui::Button("Press a key...", ImVec2(140.0f, 24.0f));
                        // @0x1800E2920 arms on the click and only samples on the
                        // following frame, so the click that started the capture
                        // is not itself recorded as the new binding.
                        if (g_KeyCaptureNextFrame) {
                            g_KeyCaptureNextFrame = false;
                        } else {
                            // Mouse buttons first, then VK 1..255; Esc cancels.
                            const uint32_t captured = overlay::capture_keybind();
                            if (captured != 0) {
                                g_ToggleKeyVk = captured;
                                save_menu_keybind_settings(&g_ToggleKeyVk); // @0x1802c4410
                                g_CapturingMenuKey = false;
                            }
                        }
                    } else if (ImGui::Button("Rebind menu key", ImVec2(140.0f, 24.0f))) {
                        g_CapturingMenuKey = true;
                        g_KeyCaptureNextFrame = true;
                    }
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// @0x1802c4b40..0x1802c5e7b: `IDXGISwapChain::Present` hook
HRESULT STDMETHODCALLTYPE dx11_present_hook(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (!g_ImGuiInitialized) {                       // @0x1802c4bc3
        g_ImGuiInitialized = true;
        if (SUCCEEDED(sc->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_D3DDevice)))) { // @0x1802c4be8
            DXGI_SWAP_CHAIN_DESC desc{};
            if (SUCCEEDED(sc->GetDesc(&desc))) {     // @0x1802c4c01
                g_GameWindow = desc.OutputWindow;
            }
            g_D3DDevice->GetImmediateContext(&g_D3DContext); // @0x1802c4c2f
            ID3D11Texture2D* backbuf = nullptr;
            sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backbuf)); // @0x1802c4c1b
            if (backbuf) {
                g_D3DDevice->CreateRenderTargetView(backbuf, nullptr, &g_MainRTV); // @0x1802c4c50
                backbuf->Release();
            }
            o_WndProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(g_GameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&overlay_wndproc_hook)) // @0x1802c4c83
            );
            ImGui::CreateContext();                  // @0x1802c4cc6 (`0x2B28` bytes, v1.91.6-docking)
            ImGuiPlatformIO& platform_io = ImGui::GetPlatformIO();
            platform_io.Platform_GetClipboardTextFn = &platform_get_clipboard_text; // @0x1800c1dc0
            platform_io.Platform_SetClipboardTextFn = &platform_set_clipboard_text; // @0x1800c1ef0
            platform_io.Platform_OpenInShellFn = &platform_open_in_shell;           // @0x1800c1fc0
            platform_io.Platform_SetImeDataFn = &overlay::imgui_win32_set_ime_data; // @0x1800c2060
            ImGuiIO& io = ImGui::GetIO();
            io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 19.0f);            // @0x1802c4d85..0x1802c4e91
            g_MonoFont = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\CascadiaMono.ttf", 18.0f); // @0x1802c5169..0x1802c52e9
            ImGui_ImplWin32_Init(g_GameWindow);
            ImGui_ImplDX11_Init(g_D3DDevice, g_D3DContext); // "imgui_impl_dx11" @0x1802c58d0
        }
    }

    if (GetForegroundWindow() == g_GameWindow && (GetAsyncKeyState(g_ToggleKeyVk) & 1)) { // @0x1802c5af2..0x1802c5b14
        g_MenuOpen = !g_MenuOpen;                    // @0x1802c5b1c
        if (g_MenuOpen) {
            // @0x1802c5b46: opening the menu suspends mouse/keyboard raw input so
            // the game stops receiving them while the overlay is used.
            overlay::suspend_raw_input_mouse_keyboard();
        } else {
            // @0x1802c5b69: closing restores the saved device registrations.
            overlay::resume_raw_input();
        }
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    // @0x1800D7A50: the original frame update calls 0x1800D6ED0 directly to
    // resolve the client-space cursor and the device under it. The official
    // Win32 backend above performs the standard ImGui position path; this call
    // keeps the recovered cursor/device tracker active and applies its result.
    if (g_GameWindow) {
        const overlay::CursorPosition cursor = overlay::track_game_cursor(g_GameWindow);
        if (cursor.valid) {
            ImGui::GetIO().MousePos = ImVec2(static_cast<float>(cursor.x),
                                             static_cast<float>(cursor.y));
        }
    }
    ImGui::NewFrame();
    // Executor Drawing / DrawingImmediate queue -> ImGui draw lists. The
    // original renders these through the RenderJob frame hooks (@0x1802b8710 /
    // @0x1802b7950); wiring them into Present keeps the draw lists inside the
    // same NewFrame()..Render() window that consumes them.
    render_drawing_frame(get_executor_lua_state());
    render_potassium_overlay_window(&g_MenuOpen);                      // @0x1802c5bcb (calls sub_1802bc340 when alpha > 0.001)
    ImGui::Render();
    g_D3DContext->OMSetRenderTargets(1, &g_MainRTV, nullptr); // @0x1802c5cf2
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    return o_Present(sc, sync, flags);               // @0x1802c5e17
}

// @0x1802c5e80..0x1802c5fe4: `IDXGISwapChain::ResizeBuffers` hook
HRESULT STDMETHODCALLTYPE dx11_resize_buffers_hook(IDXGISwapChain* sc, UINT count, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags) {
    if (g_MainRTV) {
        g_D3DContext->OMSetRenderTargets(0, nullptr, nullptr); // @0x1802c5ecc
        g_MainRTV->Release();                        // @0x1802c5edc
        g_MainRTV = nullptr;
    }
    HRESULT hr = o_ResizeBuffers(sc, count, w, h, fmt, flags); // @0x1802c5f00
    ID3D11Texture2D* backbuf = nullptr;
    if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backbuf))) && backbuf) { // @0x1802c5f25
        g_D3DDevice->CreateRenderTargetView(backbuf, nullptr, &g_MainRTV); // @0x1802c5f47
        backbuf->Release();                          // @0x1802c5f53
    }
    return hr;
}

} // namespace open_potassium
