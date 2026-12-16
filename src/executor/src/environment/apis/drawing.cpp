#include "../api_modules.hpp"
#include "../../executor_types.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

struct DrawingObject : DrawingObjectBase {
    Vec2f from{};
    Vec2f to{};
    Vec2f position{};
    Vec2f size{};
    Vec2f point_a{};
    Vec2f point_b{};
    Vec2f point_c{};
    Vec2f point_d{};
    float radius = 0.0f;
    float thickness = 1.0f;
    float rounding = 0.0f;
    float text_size = 16.0f;  // @0x1802604e0 Text default Size
    int32_t num_sides = 0;
    int32_t font = 0;
    bool filled = false;
    bool center = false;
    bool outline = false;
    Color3f outline_color{};
    std::string text;
    std::string data;
    std::string vertex_shader;
    std::string pixel_shader;
    void* srv = nullptr;                 // ID3D11ShaderResourceView for Image.Data
    bool alive = true;                   // exposed as __OBJECT_EXISTS (@0x180255da0 ...)
    ImFont* loaded_font = nullptr;       // Font type: atlas font built from Data

    // Shader type (@0x18025d4c0 Create / @0x18025ea60 Set / @0x18025f170 Get):
    // constant-buffer variables reflected from the compiled pixel shader.
    struct ShaderVar {
        std::string name;
        uint32_t offset = 0;
        uint32_t size = 0;
        uint32_t components = 1;
        uint32_t var_class = 0;          // D3D_SHADER_VARIABLE_CLASS
        uint32_t var_type = 0;           // D3D_SHADER_VARIABLE_TYPE
    };
    std::vector<ShaderVar> shader_vars;
    std::string shader_cbuffer;          // $Globals bytes, written by Set
    bool shader_created = false;
    // Device objects created by @0x18025d4c0 and consumed by the type-8
    // render @0x1802b40c0 (original offsets in comments):
    void* shader_vs = nullptr;           // +0x68 ID3D11VertexShader
    void* shader_ps = nullptr;           // +0x70 ID3D11PixelShader
    void* shader_builtin_buf = nullptr;  // +0x78 32B dynamic cbuffer (slot 0)
    float shader_staging[8]{};           // +0x80 built-in staging (uploaded/frame)
    void* shader_globals_buf = nullptr;  // +0xa0 $Globals cbuffer (slot 1)
    size_t shader_globals_buf_size = 0;  // recreated only when the size changes
    bool shader_globals_dirty = false;   // +0x100 (set by Create/Set, cleared on upload)
    bool shader_has_globals = false;     // +0x101 (reflection Type==2 && BindPoint==0)
    void* shader_snapshot_tex = nullptr; // +0x108 backbuffer snapshot texture
    void* shader_snapshot_srv = nullptr; // +0x110 snapshot SRV
    void* shader_sampler = nullptr;      // +0x118 sampler for the snapshot
    void* shader_render_tex = nullptr;   // +0x120 offscreen RT texture (Size, R8G8B8A8, RT|SRV)
    void* shader_render_rtv = nullptr;   // +0x128 offscreen RTV
    void* shader_render_srv = nullptr;   // +0x130 offscreen SRV (composited)
};

// Release every Shader COM object (used on re-Create and at all object
// deletion sites, mirroring the @0x180260250 teardown path).
static void release_shader_device_objects(DrawingObject* obj, bool release_globals = true) {
    auto release = [](void*& slot) {
        if (slot) {
            reinterpret_cast<IUnknown*>(slot)->Release();
            slot = nullptr;
        }
    };
    release(obj->shader_vs);
    release(obj->shader_ps);
    release(obj->shader_builtin_buf);
    if (release_globals) {
        release(obj->shader_globals_buf);
        obj->shader_globals_buf_size = 0;
    }
    release(obj->shader_snapshot_tex);
    release(obj->shader_snapshot_srv);
    release(obj->shader_sampler);
    release(obj->shader_render_tex);
    release(obj->shader_render_rtv);
    release(obj->shader_render_srv);
}

struct ImmediateDrawCmd {
    enum class Kind {
        Rectangle,
        Circle,
        Line,
        Triangle,
        Quad,
        Text
    } kind = Kind::Line;

    Vec2f p1{};
    Vec2f p2{};
    Vec2f p3{};
    Vec2f p4{};
    Color3f color{};
    Color3f outline_color{};
    float opacity = 1.0f;
    float outline_opacity = 1.0f;
    float thickness = 1.0f;
    float rounding = 0.0f;
    float radius = 0.0f;
    float text_size = 13.0f;
    int32_t num_sides = 0;
    int32_t font = 0;
    bool filled = false;
    bool centered = false;
    bool outlined = false;
    std::string text;
};

struct PaintSignalEntry {
    int signal_ref = LUA_NOREF;
    lua_State* owner_thread = nullptr;
};

static std::mutex g_DrawingMutex;
static std::vector<DrawingObject*> g_DrawingCache;            // 0x1804f6b88..0x1804f6b90
static std::vector<ImmediateDrawCmd> g_ImmediateQueue;        // 0x1804e5ee8..0x1804e5ef0
static std::map<int32_t, PaintSignalEntry> g_PaintSignals;    // 0x1804feeb8
// Global font atlas index space (@0x1802626f0 appends on Font.Data set):
// index 0..3 are the pre-registered Drawing.Fonts entries (UI/System/
// Plex/Monospace, @0x180261c10); user fonts append from there.
static std::vector<ImFont*> g_FontRegistry;

static ImFont* font_for_index(int32_t idx) {
    if (idx < 0 || static_cast<size_t>(idx) >= g_FontRegistry.size()) return nullptr;
    return g_FontRegistry[static_cast<size_t>(idx)];
}

static Vec2f read_vector2_arg(lua_State* L, int idx) {
    Vec2f v{};
    if (void* ud = lua_touserdata(L, idx)) {
        v.x = read_field<float>(ud, 0x00);
        v.y = read_field<float>(ud, 0x04);
    }
    return v;
}

static Color3f read_color3_arg(lua_State* L, int idx) {
    Color3f c{};
    if (void* ud = lua_touserdata(L, idx)) {
        c.r = read_field<float>(ud, 0x00);
        c.g = read_field<float>(ud, 0x04);
        c.b = read_field<float>(ud, 0x08);
    }
    return c;
}

static DrawingObject* check_drawing_object(lua_State* L, int idx) {
    const char* tname = luaL_typename(L, idx);
    if (!tname || std::strcmp(tname, "DrawingObject") != 0) {
        luaL_typeerror(L, idx, "DrawingObject");
        return nullptr;
    }
    auto** ud = static_cast<DrawingObject**>(lua_touserdata(L, idx));
    return ud ? *ud : nullptr;
}

// Forward declarations: Shader method cfuncs are defined after the render
// helpers below; the Remove cfunc is defined here because __index returns it.
static int drawing_shader_create(lua_State* L);  // @0x18025d4c0
static int drawing_shader_set(lua_State* L);     // @0x18025ea60
static int drawing_shader_get(lua_State* L);     // @0x18025f170

// @0x180255bd0: erase from the render cache and clear __OBJECT_EXISTS.
// Visible is deliberately left unchanged (the original only hides the
// object by removing it from the cache walk).
static int drawing_remove_cfunc(lua_State* L) {
    if (DrawingObject* o = check_drawing_object(L, 1)) {
        {
            std::lock_guard<std::mutex> lock(g_DrawingMutex);
            const auto it = std::find(g_DrawingCache.begin(), g_DrawingCache.end(), o);
            if (it != g_DrawingCache.end()) g_DrawingCache.erase(it);
        }
        o->alive = false;
    }
    return 0;
}

// Per-type property whitelists, from the nine __index/__newindex pairs
// dispatched at @0x180261590/@0x180261800 (Font 0x180255da0/0x180256350,
// Line 0x1802566e0/0x180256de0, Circle 0x1802573d0/0x180257ba0,
// Square 0x1802582e0/0x180258a40, Text 0x180259110/0x180259b80,
// Triangle 0x18025a750/0x18025af20, Quad 0x18025b660/0x18025be90,
// Image 0x18025c650/0x18025cdb0, Shader 0x18025f4d0/0x18025fcd0).
// Visible/ZIndex are common to every setter; TextBounds (Text, read-only)
// and the Shader Create/Set/Get methods are handled separately.
static bool drawing_property_allowed(DrawingObjectType type, const char* key) {
    auto eq = [key](const char* name) { return std::strcmp(key, name) == 0; };
    if (eq("Visible") || eq("ZIndex")) return true;
    using T = DrawingObjectType;
    switch (type) {
        case T::Font:
            return eq("Data") || eq("Font");
        case T::Line:
            return eq("From") || eq("To") || eq("Color") || eq("Thickness") ||
                   eq("Transparency");
        case T::Circle:
            return eq("Position") || eq("Radius") || eq("Color") ||
                   eq("Thickness") || eq("Filled") || eq("NumSides") ||
                   eq("Transparency");
        case T::Square:
            return eq("Position") || eq("Size") || eq("Color") ||
                   eq("Thickness") || eq("Transparency") || eq("Filled");
        case T::Text:
            return eq("Text") || eq("Position") || eq("Color") || eq("Center") ||
                   eq("Outline") || eq("OutlineColor") || eq("Size") ||
                   eq("Transparency") || eq("Font");
        case T::Triangle:
            return eq("PointA") || eq("PointB") || eq("PointC") || eq("Color") ||
                   eq("Thickness") || eq("Transparency") || eq("Filled");
        case T::Quad:
            return eq("PointA") || eq("PointB") || eq("PointC") || eq("PointD") ||
                   eq("Color") || eq("Thickness") || eq("Transparency") ||
                   eq("Filled");
        case T::Image:
            return eq("Data") || eq("Position") || eq("Color") || eq("Size") ||
                   eq("Rounding") || eq("Transparency");
        case T::Shader:
            return eq("Vertex") || eq("Pixel") || eq("Position") || eq("Size");
    }
    return false;
}

// Getters push host values through Vector2.new / Color3.new, exactly like
// the original push helpers @0x1802556a0/@0x1802557d0. The host (Roblox
// Luau) always provides those constructors in the executor thread.
static int push_host_vector2(lua_State* L, const Vec2f& v) {
    const int base = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, "Vector2");
    lua_getfield(L, -1, "new");
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, v.x);
    lua_pushnumber(L, v.y);
    lua_call(L, 2, 1);
    lua_remove(L, -2);  // the Vector2 holder below the result
    return 1;
}

static int push_host_color3(lua_State* L, const Color3f& c) {
    const int base = lua_gettop(L);
    lua_getfield(L, LUA_GLOBALSINDEX, "Color3");
    lua_getfield(L, -1, "new");
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, c.r);
    lua_pushnumber(L, c.g);
    lua_pushnumber(L, c.b);
    lua_call(L, 3, 1);
    lua_remove(L, -2);
    return 1;
}

// @0x180259110 TextBounds: measure with the Text's selected atlas font
// (@0x1800d2e00), falling back to the default font.
static Vec2f measure_text_bounds(DrawingObject* obj) {
    const float font_size = obj->text_size > 0.0f ? obj->text_size : 16.0f;
    if (ImFont* font = font_for_index(obj->font)) {
        const ImVec2 m = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, obj->text.c_str());
        return {m.x, m.y};
    }
    return calc_imgui_text_size(obj->font, font_size, obj->text.c_str());
}

static int push_drawing_property(lua_State* L, DrawingObject* obj, const char* key) {
    if (!obj || !key) {
        lua_pushnil(L);
        return 1;
    }
    // Common to every per-type getter (@0x180255da0, @0x1802566e0, ...):
    if (std::strcmp(key, "Visible") == 0) { lua_pushboolean(L, obj->visible ? 1 : 0); return 1; }
    if (std::strcmp(key, "ZIndex") == 0) { lua_pushinteger(L, obj->z_index); return 1; }
    if (std::strcmp(key, "__OBJECT_EXISTS") == 0) { lua_pushboolean(L, obj->alive ? 1 : 0); return 1; }
    if (std::strcmp(key, "Destroy") == 0 || std::strcmp(key, "Remove") == 0) {
        lua_pushcfunction(L, &drawing_remove_cfunc, "DrawingObject.Remove");
        return 1;
    }
    // Text-only computed property (@0x180259110); the setter errors.
    if (obj->type == DrawingObjectType::Text && std::strcmp(key, "TextBounds") == 0) {
        return push_host_vector2(L, measure_text_bounds(obj));
    }
    // Shader-only methods (@0x18025f4d0 __index returns these cfuncs).
    if (obj->type == DrawingObjectType::Shader) {
        if (std::strcmp(key, "Create") == 0) { lua_pushcfunction(L, &drawing_shader_create, "DrawingShader.Create"); return 1; }
        if (std::strcmp(key, "Set") == 0) { lua_pushcfunction(L, &drawing_shader_set, "DrawingShader.Set"); return 1; }
        if (std::strcmp(key, "Get") == 0) { lua_pushcfunction(L, &drawing_shader_get, "DrawingShader.Get"); return 1; }
    }
    // Per-type whitelist: foreign keys read as nil, as in the originals.
    if (!drawing_property_allowed(obj->type, key)) {
        lua_pushnil(L);
        return 1;
    }
    if (std::strcmp(key, "Transparency") == 0) { lua_pushnumber(L, obj->transparency); return 1; }
    if (std::strcmp(key, "Thickness") == 0) { lua_pushnumber(L, obj->thickness); return 1; }
    if (std::strcmp(key, "Radius") == 0) { lua_pushnumber(L, obj->radius); return 1; }
    if (std::strcmp(key, "NumSides") == 0) { lua_pushinteger(L, obj->num_sides); return 1; }
    if (std::strcmp(key, "Filled") == 0) { lua_pushboolean(L, obj->filled ? 1 : 0); return 1; }
    if (std::strcmp(key, "Center") == 0) { lua_pushboolean(L, obj->center ? 1 : 0); return 1; }
    if (std::strcmp(key, "Outline") == 0) { lua_pushboolean(L, obj->outline ? 1 : 0); return 1; }
    if (std::strcmp(key, "Rounding") == 0) { lua_pushnumber(L, obj->rounding); return 1; }
    if (std::strcmp(key, "Font") == 0) { lua_pushinteger(L, obj->font); return 1; }
    if (std::strcmp(key, "Color") == 0) { return push_host_color3(L, obj->color); }
    if (std::strcmp(key, "OutlineColor") == 0) { return push_host_color3(L, obj->outline_color); }
    if (std::strcmp(key, "From") == 0) { return push_host_vector2(L, obj->from); }
    if (std::strcmp(key, "To") == 0) { return push_host_vector2(L, obj->to); }
    if (std::strcmp(key, "Position") == 0) { return push_host_vector2(L, obj->position); }
    if (std::strcmp(key, "PointA") == 0) { return push_host_vector2(L, obj->point_a); }
    if (std::strcmp(key, "PointB") == 0) { return push_host_vector2(L, obj->point_b); }
    if (std::strcmp(key, "PointC") == 0) { return push_host_vector2(L, obj->point_c); }
    if (std::strcmp(key, "PointD") == 0) { return push_host_vector2(L, obj->point_d); }
    if (std::strcmp(key, "Size") == 0) {
        if (obj->type == DrawingObjectType::Text) {
            lua_pushnumber(L, obj->text_size);
            return 1;
        }
        return push_host_vector2(L, obj->size);
    }
    if (std::strcmp(key, "Text") == 0) {
        lua_pushlstring(L, obj->text.data(), obj->text.size());
        return 1;
    }
    if (std::strcmp(key, "Data") == 0) {
        // Image.Data is write-only (@0x18025c650 always returns "").
        if (obj->type == DrawingObjectType::Image) {
            lua_pushlstring(L, "", 0);
            return 1;
        }
        lua_pushlstring(L, obj->data.data(), obj->data.size());
        return 1;
    }
    if (std::strcmp(key, "Vertex") == 0) {
        lua_pushlstring(L, obj->vertex_shader.data(), obj->vertex_shader.size());
        return 1;
    }
    if (std::strcmp(key, "Pixel") == 0) {
        lua_pushlstring(L, obj->pixel_shader.data(), obj->pixel_shader.size());
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

static void apply_drawing_property(lua_State* L, DrawingObject* obj, const char* key, int val_idx) {
    if (!obj || !key) return;

    // @0x180259b80: TextBounds is computed by the getter and read-only.
    if (obj->type == DrawingObjectType::Text && std::strcmp(key, "TextBounds") == 0) {
        luaL_error(L, "TextBounds is a read only property for text");
        return;
    }
    // Per-type setter whitelists (@0x180256350...0x18025fcd0): foreign or
    // unknown keys are silently ignored, exactly like the originals.
    if (!drawing_property_allowed(obj->type, key)) return;

    // The per-type setters type-check their argument (§3a A13 in the audit
    // notes): booleans and numbers below raise on wrong types instead of
    // silently converting.
    auto require_bool = [L, val_idx]() -> bool {
        if (!lua_isboolean(L, val_idx)) luaL_typeerror(L, val_idx, "boolean");
        return lua_toboolean(L, val_idx) != 0;
    };
    auto require_number = [L, val_idx]() -> double {
        if (!lua_isnumber(L, val_idx)) luaL_typeerror(L, val_idx, "number");
        return lua_tonumberx(L, val_idx, nullptr);
    };

    if (std::strcmp(key, "Visible") == 0) { obj->visible = require_bool(); }
    else if (std::strcmp(key, "ZIndex") == 0) { obj->z_index = static_cast<int32_t>(require_number()); }
    else if (std::strcmp(key, "Transparency") == 0) { obj->transparency = static_cast<float>(require_number()); }
    else if (std::strcmp(key, "Color") == 0) { obj->color = read_color3_arg(L, val_idx); }
    else if (std::strcmp(key, "OutlineColor") == 0) { obj->outline_color = read_color3_arg(L, val_idx); }
    else if (std::strcmp(key, "From") == 0) { obj->from = read_vector2_arg(L, val_idx); }
    else if (std::strcmp(key, "To") == 0) { obj->to = read_vector2_arg(L, val_idx); }
    else if (std::strcmp(key, "Position") == 0) { obj->position = read_vector2_arg(L, val_idx); }
    else if (std::strcmp(key, "PointA") == 0) { obj->point_a = read_vector2_arg(L, val_idx); }
    else if (std::strcmp(key, "PointB") == 0) { obj->point_b = read_vector2_arg(L, val_idx); }
    else if (std::strcmp(key, "PointC") == 0) { obj->point_c = read_vector2_arg(L, val_idx); }
    else if (std::strcmp(key, "PointD") == 0) { obj->point_d = read_vector2_arg(L, val_idx); }
    else if (std::strcmp(key, "Thickness") == 0) { obj->thickness = static_cast<float>(require_number()); }
    else if (std::strcmp(key, "Radius") == 0) { obj->radius = static_cast<float>(require_number()); }
    else if (std::strcmp(key, "NumSides") == 0) { obj->num_sides = static_cast<int32_t>(require_number()); }
    else if (std::strcmp(key, "Filled") == 0) { obj->filled = require_bool(); }
    else if (std::strcmp(key, "Center") == 0) { obj->center = require_bool(); }
    else if (std::strcmp(key, "Outline") == 0) { obj->outline = require_bool(); }
    else if (std::strcmp(key, "Rounding") == 0) { obj->rounding = static_cast<float>(require_number()); }
    else if (std::strcmp(key, "Font") == 0) {
        // @0x180259b80: a number, or a DrawingFont userdata whose atlas
        // index is copied; anything else is a "DrawingFont" type error.
        if (lua_isnumber(L, val_idx)) {
            obj->font = static_cast<int32_t>(lua_tointegerx(L, val_idx, nullptr));
        } else if (void* ud = lua_touserdata(L, val_idx)) {
            auto* other = *static_cast<DrawingObject**>(ud);
            if (other && other->type == DrawingObjectType::Font) {
                obj->font = other->font;
            } else {
                luaL_typeerror(L, val_idx, "DrawingFont");
            }
        } else {
            luaL_typeerror(L, val_idx, "DrawingFont");
        }
    }
    else if (std::strcmp(key, "Size") == 0) {
        if (obj->type == DrawingObjectType::Text) {
            obj->text_size = static_cast<float>(require_number());
        } else {
            obj->size = read_vector2_arg(L, val_idx);
        }
    } else if (std::strcmp(key, "Text") == 0 && lua_isstring(L, val_idx)) {
        // @0x180259b80: fixed char[256] at +0x18, truncated to 255 bytes.
        size_t len = 0;
        const char* s = lua_tolstring(L, val_idx, &len);
        obj->text.assign(s ? s : "", (std::min)(len, size_t{255}));
    } else if (std::strcmp(key, "Data") == 0 && lua_isstring(L, val_idx)) {
        size_t len = 0;
        const char* s = lua_tolstring(L, val_idx, &len);
        const std::string bytes(s ? s : "", len);
        if (obj->type == DrawingObjectType::Image) {
            // @0x18025cdb0: build the texture eagerly; the stored SRV is
            // replaced (old one deferred-released) only on success.
            obj->data = bytes;
            if (void* new_srv = create_d3d_srv_from_image_bytes(bytes)) {
                if (obj->srv) defer_release_d3d_srv(obj->srv);
                obj->srv = new_srv;
            }
        } else if (obj->type == DrawingObjectType::Font) {
            // @0x180256350: load the face into the global font vector and
            // point Font at the new index (@0x1802626f0 append).
            obj->data = bytes;
            void* font = load_imgui_font_from_memory(bytes.data(), bytes.size(), 16.0f);
            if (font) {
                obj->font = static_cast<int32_t>(g_FontRegistry.size());
                g_FontRegistry.push_back(static_cast<ImFont*>(font));
                obj->loaded_font = static_cast<ImFont*>(font);
            }
        } else {
            obj->data = bytes;
        }
    } else if (std::strcmp(key, "Vertex") == 0 && lua_isstring(L, val_idx)) {
        size_t len = 0;
        const char* s = lua_tolstring(L, val_idx, &len);
        obj->vertex_shader.assign(s ? s : "", len);
    } else if (std::strcmp(key, "Pixel") == 0 && lua_isstring(L, val_idx)) {
        size_t len = 0;
        const char* s = lua_tolstring(L, val_idx, &len);
        obj->pixel_shader.assign(s ? s : "", len);
    }
}

static int drawing_meta_index(lua_State* L) {
    DrawingObject* obj = check_drawing_object(L, 1);
    const char* key = lua_tolstring(L, 2, nullptr);
    return push_drawing_property(L, obj, key);
}

static int drawing_meta_newindex(lua_State* L) {
    DrawingObject* obj = check_drawing_object(L, 1);
    const char* key = lua_tolstring(L, 2, nullptr);
    apply_drawing_property(L, obj, key, 3);
    return 0;
}

ImU32 color_to_u32(const Color3f& color, float alpha) {
    const ImVec4 rgba(color.r, color.g, color.b,
                      std::clamp(alpha, 0.0f, 1.0f));
    return ImGui::ColorConvertFloat4ToU32(rgba);
}

void draw_textured_quad(ImDrawList* draw_list, DrawingObject* obj) {
    if (!obj || obj->data.empty() || !draw_list) return;
    if (!obj->srv) {
        obj->srv = luau::create_d3d_srv_from_image_bytes(obj->data);
    }
    if (!obj->srv) return;

    ImVec2 min = ImVec2(obj->position.x, obj->position.y);
    ImVec2 max = ImVec2(obj->position.x + obj->size.x, obj->position.y + obj->size.y);
    if (obj->size.x == 0.0f && obj->size.y == 0.0f) {
        min = ImVec2(obj->from.x, obj->from.y);
        max = ImVec2(obj->to.x, obj->to.y);
    }
    // @0x18025c650: Color/Transparency/Rounding are live Image properties.
    const float alpha = 1.0f - std::clamp(obj->transparency, 0.0f, 1.0f);
    const ImU32 tint = color_to_u32(obj->color, alpha);
    draw_list->AddImageRounded(reinterpret_cast<ImTextureID>(obj->srv), min, max,
                               ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), tint,
                               obj->rounding);
}

// @0x1802b40c0 (dispatched by @0x1802b4660 case 8): two-pass Shader render.
// Pass 1 optionally snapshots the backbuffer region under the object into
// obj+0x108 (only when $Globals exists, +0x101), then draws a fullscreen
// triangle — Draw(3, 0), no vertex buffer or input layout — into the
// object's own render target (obj+0x128) sized to Size, with the built-in
// 32-byte cbuffer bound at slot 0 and $Globals at slot 1. Pass 2 composites
// the target's SRV (obj+0x130) at Position..Position+Size with a white tint.
static void draw_shader_object(ImDrawList* draw_list, DrawingObject* obj) {
    // Guard @1802b40e8: VS/PS not created (obj+0x68/+0x70) -> nothing drawn.
    if (!obj->shader_vs || !obj->shader_ps) return;
    auto* composite_srv = static_cast<ID3D11ShaderResourceView*>(obj->shader_render_srv);
    if (!draw_list || !composite_srv) return;

    ID3D11DeviceContext* ctx = g_D3DContext;  // _DAT_1804fe908
    if (ctx) {
        // 1) Backbuffer snapshot (@1802b41a4..1802b424a): clamped rect
        //    Left=(int)Position.x (0 if <= 0.0), Right=min(backW, Left+(int)Size.x).
        if (obj->shader_has_globals && obj->shader_snapshot_tex && g_MainRTV) {
            ID3D11Resource* back = nullptr;
            g_MainRTV->GetResource(&back);  // void return; null-checked below
            if (back) {
                D3D11_RESOURCE_DIMENSION dim = D3D11_RESOURCE_DIMENSION_UNKNOWN;
                back->GetType(&dim);
                if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
                    D3D11_TEXTURE2D_DESC bd{};
                    static_cast<ID3D11Texture2D*>(back)->GetDesc(&bd);
                    const int left = obj->position.x <= 0.0f ? 0 : static_cast<int>(obj->position.x);
                    const int top = obj->position.y <= 0.0f ? 0 : static_cast<int>(obj->position.y);
                    const int right = (std::min)(static_cast<int>(bd.Width),
                                                 left + static_cast<int>(obj->size.x));
                    const int bottom = (std::min)(static_cast<int>(bd.Height),
                                                  top + static_cast<int>(obj->size.y));
                    if (right > left && bottom > top) {
                        D3D11_BOX box{static_cast<UINT>(left), static_cast<UINT>(top), 0,
                                      static_cast<UINT>(right), static_cast<UINT>(bottom), 1};
                        ctx->CopySubresourceRegion(
                            static_cast<ID3D11Texture2D*>(obj->shader_snapshot_tex),
                            0, 0, 0, 0, back, 0, &box);  // Front=0, Back=1
                    }
                }
                back->Release();
            }
        }

        // 2) Save current targets/viewport; bind the object's RTV + Size viewport.
        ID3D11RenderTargetView* saved_rtv = nullptr;
        ID3D11DepthStencilView* saved_dsv = nullptr;
        ctx->OMGetRenderTargets(1, &saved_rtv, &saved_dsv);            // @1802b428a
        D3D11_VIEWPORT saved_vp{};
        UINT vp_count = 1;
        ctx->RSGetViewports(&vp_count, &saved_vp);                     // @1802b42c8
        auto* rtv = static_cast<ID3D11RenderTargetView*>(obj->shader_render_rtv);
        ctx->OMSetRenderTargets(1, &rtv, nullptr);                     // @1802b42a9
        D3D11_VIEWPORT vp{};
        vp.TopLeftX = 0.0f;
        vp.TopLeftY = 0.0f;
        vp.Width = obj->size.x;
        vp.Height = obj->size.y;
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        ctx->RSSetViewports(1, &vp);                                   // @1802b4304

        // 3) Pipeline state: no input layout, triangle list, VS/PS.
        ctx->IASetInputLayout(nullptr);                                // @1802b4316
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);  // (4) @1802b432b
        ctx->VSSetShader(static_cast<ID3D11VertexShader*>(obj->shader_vs), nullptr, 0);  // @1802b4345
        ctx->PSSetShader(static_cast<ID3D11PixelShader*>(obj->shader_ps), nullptr, 0);   // @1802b435c

        // 4) Built-in cbuffer (slot 0), staging refreshed every frame:
        //    [0] += GImGui+0x18 (accumulated frame delta), [1]=Size.x,
        //    [2]=Size.y, [3]=GImGui+0xf0, [4]=GImGui+0xf4 (display size
        //    pair, read through the public IO API); [5..7] are never
        //    written by the original Create/render (constructor defaults
        //    are not in the corpus) and stay zero here.
        const ImGuiIO& io = ImGui::GetIO();
        obj->shader_staging[0] += io.DeltaTime;
        obj->shader_staging[1] = obj->size.x;
        obj->shader_staging[2] = obj->size.y;
        obj->shader_staging[3] = io.DisplaySize.x;
        obj->shader_staging[4] = io.DisplaySize.y;
        if (obj->shader_builtin_buf) {
            auto* buf = static_cast<ID3D11Buffer*>(obj->shader_builtin_buf);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (SUCCEEDED(ctx->Map(buf, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)) && mapped.pData) {
                std::memcpy(mapped.pData, obj->shader_staging, sizeof(obj->shader_staging));
                ctx->Unmap(buf, 0);                                    // @1802b43ce/43fb
            }
            ctx->PSSetConstantBuffers(0, 1, &buf);                     // @1802b4405
        }

        // 5) $Globals cbuffer (slot 1): uploaded only when dirty (+0x100).
        if (obj->shader_globals_buf && !obj->shader_cbuffer.empty()) {
            auto* gbuf = static_cast<ID3D11Buffer*>(obj->shader_globals_buf);
            if (obj->shader_globals_dirty) {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                if (SUCCEEDED(ctx->Map(gbuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)) && mapped.pData) {
                    std::memcpy(mapped.pData, obj->shader_cbuffer.data(),
                                (std::min)(obj->shader_cbuffer.size(),
                                           static_cast<size_t>(mapped.RowPitch)));
                    ctx->Unmap(gbuf, 0);                               // @1802b4471/44a7
                }
                obj->shader_globals_dirty = false;                     // @1802b44aa
            }
            ctx->PSSetConstantBuffers(1, 1, &gbuf);                    // @1802b44b8
        }

        // 6) Snapshot SRV + sampler at slot 0 (only with $Globals).
        auto* snap_srv = static_cast<ID3D11ShaderResourceView*>(obj->shader_snapshot_srv);
        auto* sampler = static_cast<ID3D11SamplerState*>(obj->shader_sampler);
        const bool bound_snapshot = obj->shader_has_globals && snap_srv != nullptr;
        if (bound_snapshot) {
            ctx->PSSetShaderResources(0, 1, &snap_srv);                // @1802b44e1
            if (sampler) ctx->PSSetSamplers(0, 1, &sampler);           // @1802b4502
        }

        // 7) Fullscreen triangle (@1802b451e: Draw(3, 0)).
        ctx->Draw(3, 0);

        if (bound_snapshot) {
            ID3D11ShaderResourceView* null_srv = nullptr;
            ctx->PSSetShaderResources(0, 1, &null_srv);                // @1802b4545
        }

        // 8) Restore targets/viewport (the original leaves VS/PS/topology
        //    bound; the ImGui DX11 backend rebinds its own state next).
        ctx->OMSetRenderTargets(1, &saved_rtv, saved_dsv);             // @1802b457d
        ctx->RSSetViewports(1, &saved_vp);                             // @1802b4596
        if (saved_rtv) saved_rtv->Release();
        if (saved_dsv) saved_dsv->Release();
    }

    // Composite (@1802b463d -> FUN_1800cee00): white tint from the constant
    // at 0x180493f90, UVs (0,0)-(1,1), rect Position..Position+Size.
    draw_list->AddImage(reinterpret_cast<ImTextureID>(composite_srv),
                        ImVec2(obj->position.x, obj->position.y),
                        ImVec2(obj->position.x + obj->size.x,
                               obj->position.y + obj->size.y),
                        ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                        IM_COL32(255, 255, 255, 255));
}

void draw_drawing_object(ImDrawList* draw_list, DrawingObject* obj) {
    if (!draw_list || !obj || !obj->visible || !obj->alive) return;

    const float alpha = 1.0f - std::clamp(obj->transparency, 0.0f, 1.0f);
    const ImU32 color = color_to_u32(obj->color, alpha);
    const ImU32 outline = color_to_u32(obj->outline_color, alpha);
    const ImVec2 from(obj->from.x, obj->from.y);
    const ImVec2 to(obj->to.x, obj->to.y);
    const ImVec2 position(obj->position.x, obj->position.y);
    const ImVec2 size(obj->size.x, obj->size.y);
    const ImVec2 a(obj->point_a.x, obj->point_a.y);
    const ImVec2 b(obj->point_b.x, obj->point_b.y);
    const ImVec2 c(obj->point_c.x, obj->point_c.y);
    const ImVec2 d(obj->point_d.x, obj->point_d.y);
    const int segments = obj->num_sides > 2 ? obj->num_sides : 0;

    switch (obj->type) {
        case DrawingObjectType::Line:
            draw_list->AddLine(from, to, color, std::max(obj->thickness, 1.0f));
            break;
        case DrawingObjectType::Circle:
            if (obj->filled) {
                draw_list->AddCircleFilled(position, obj->radius, color, segments);
            } else {
                draw_list->AddCircle(position, obj->radius, color, segments,
                                     std::max(obj->thickness, 1.0f));
            }
            break;
        case DrawingObjectType::Square:
            if (obj->filled) {
                draw_list->AddRectFilled(position, ImVec2(position.x + size.x, position.y + size.y),
                                         color, obj->rounding);
            } else {
                draw_list->AddRect(position, ImVec2(position.x + size.x, position.y + size.y),
                                   color, obj->rounding, ImDrawFlags_None,
                                   std::max(obj->thickness, 1.0f));
            }
            break;
        case DrawingObjectType::Triangle:
            if (obj->filled) {
                draw_list->AddTriangleFilled(a, b, c, color);
            } else {
                draw_list->AddTriangle(a, b, c, color, std::max(obj->thickness, 1.0f));
            }
            break;
        case DrawingObjectType::Quad:
            if (obj->filled) {
                draw_list->AddQuadFilled(a, b, c, d, color);
            } else {
                draw_list->AddQuad(a, b, c, d, color, std::max(obj->thickness, 1.0f));
            }
            break;
        case DrawingObjectType::Text: {
            const float font_size = obj->text_size > 0.0f ? obj->text_size : 16.0f;
            ImFont* font = font_for_index(obj->font);  // @0x180259b80 Font index
            ImVec2 text_pos = position;
            if (obj->center) {
                const ImVec2 measured = font
                    ? font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, obj->text.c_str())
                    : ImGui::CalcTextSize(obj->text.c_str());
                text_pos.x -= measured.x * 0.5f;
                text_pos.y -= measured.y * 0.5f;
            }
            if (obj->outline) {
                static constexpr float kOffsets[8][2] = {
                    {-1, 0}, {1, 0}, {0, -1}, {0, 1},
                    {-1, -1}, {1, -1}, {-1, 1}, {1, 1}
                };
                for (const auto& offset : kOffsets) {
                    draw_list->AddText(font, font_size,
                                       ImVec2(text_pos.x + offset[0], text_pos.y + offset[1]),
                                       outline, obj->text.c_str());
                }
            }
            draw_list->AddText(font, font_size, text_pos, color, obj->text.c_str());
            break;
        }
        case DrawingObjectType::Image:
            draw_textured_quad(draw_list, obj);
            break;
        case DrawingObjectType::Shader:
            draw_shader_object(draw_list, obj);  // @0x1802b40c0
            break;
        case DrawingObjectType::Font:
        default:
            break;
    }
    if (obj->outline && obj->type != DrawingObjectType::Text) {
        // Keep the outline colour referenced for the shader/font object paths.
        (void)outline;
    }
}

void draw_immediate_command(ImDrawList* draw_list, const ImmediateDrawCmd& cmd) {
    if (!draw_list) return;
    const float alpha = 1.0f - std::clamp(cmd.opacity, 0.0f, 1.0f);
    const ImU32 color = color_to_u32(cmd.color, alpha);
    const ImU32 outline = color_to_u32(cmd.outline_color, alpha);
    const ImVec2 p1(cmd.p1.x, cmd.p1.y);
    const ImVec2 p2(cmd.p2.x, cmd.p2.y);
    const ImVec2 p3(cmd.p3.x, cmd.p3.y);
    const ImVec2 p4(cmd.p4.x, cmd.p4.y);
    const int segments = cmd.num_sides > 2 ? cmd.num_sides : 0;

    switch (cmd.kind) {
        case ImmediateDrawCmd::Kind::Rectangle:
            if (cmd.filled) {
                draw_list->AddRectFilled(p1, p2, color, cmd.rounding);
            } else {
                draw_list->AddRect(p1, p2, color, cmd.rounding, ImDrawFlags_None,
                                   std::max(cmd.thickness, 1.0f));
            }
            break;
        case ImmediateDrawCmd::Kind::Circle:
            if (cmd.filled) {
                draw_list->AddCircleFilled(p1, cmd.radius, color, segments);
            } else {
                draw_list->AddCircle(p1, cmd.radius, color, segments,
                                     std::max(cmd.thickness, 1.0f));
            }
            break;
        case ImmediateDrawCmd::Kind::Line:
            draw_list->AddLine(p1, p2, color, std::max(cmd.thickness, 1.0f));
            break;
        case ImmediateDrawCmd::Kind::Triangle:
            if (cmd.filled) {
                draw_list->AddTriangleFilled(p1, p2, p3, color);
            } else {
                draw_list->AddTriangle(p1, p2, p3, color, std::max(cmd.thickness, 1.0f));
            }
            break;
        case ImmediateDrawCmd::Kind::Quad:
            if (cmd.filled) {
                draw_list->AddQuadFilled(p1, p2, p3, p4, color);
            } else {
                draw_list->AddQuad(p1, p2, p3, p4, color, std::max(cmd.thickness, 1.0f));
            }
            break;
        case ImmediateDrawCmd::Kind::Text: {
            ImVec2 pos = p1;
            const float font_size = cmd.text_size > 0.0f ? cmd.text_size : 16.0f;
            ImFont* font = font_for_index(cmd.font);  // @0x180264830 font arg
            if (cmd.centered) {
                const ImVec2 measured = font
                    ? font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, cmd.text.c_str())
                    : ImGui::CalcTextSize(cmd.text.c_str());
                pos.x -= measured.x * 0.5f;
                pos.y -= measured.y * 0.5f;
            }
            if (cmd.outlined) {
                static constexpr float kOffsets[8][2] = {
                    {-1, 0}, {1, 0}, {0, -1}, {0, 1},
                    {-1, -1}, {1, -1}, {-1, 1}, {1, 1}
                };
                for (const auto& offset : kOffsets) {
                    draw_list->AddText(font, font_size,
                                       ImVec2(pos.x + offset[0], pos.y + offset[1]),
                                       outline, cmd.text.c_str());
                }
            }
            draw_list->AddText(font, font_size, pos, color, cmd.text.c_str());
            break;
        }
    }
}

// @0x18025d4c0: DrawingShader:Create — compile Vertex/Pixel HLSL
// (vs_5_0/ps_5_0, entry "main"), reflect the pixel shader's $Globals
// constant buffer (+0x101 when a resource has Type==2 && BindPoint==0),
// build the variable map used by Set/Get (@0x1802629e0 insert), then
// create the device objects the @0x1802b40c0 render consumes: VS/PS,
// the Size-sized offscreen RT (+0x120/+0x128/+0x130), the $Globals buffer
// (+0xa0, recreated only on size change, dirty=+0x100), the optional
// backbuffer snapshot (+0x108/+0x110/+0x118, only when +0x101) and the
// 32-byte built-in cbuffer (+0x78). No input layout is ever created.
static DrawingObject* check_shader_object(lua_State* L) {
    DrawingObject* obj = check_drawing_object(L, 1);
    if (obj && obj->type != DrawingObjectType::Shader) {
        luaL_typeerror(L, 1, "DrawingShader");
        return nullptr;
    }
    return obj;
}

static int drawing_shader_create(lua_State* L) {
    DrawingObject* obj = check_shader_object(L);
    if (!obj) return 0;

    auto compile = [L](const std::string& src, const char* target,
                       const char* error_text) -> ID3DBlob* {
        ID3DBlob* blob = nullptr;
        ID3DBlob* errors = nullptr;
        const HRESULT hr = D3DCompile(src.data(), src.size(), nullptr, nullptr,
                                      nullptr, "main", target, 0, 0, &blob, &errors);
        if (errors) errors->Release();
        if (FAILED(hr) || !blob) {
            luaL_error(L, "%s", error_text);
            return nullptr;
        }
        return blob;
    };

    ID3DBlob* vs_blob = compile(obj->vertex_shader, "vs_5_0",
                                "vertex shader compilation failed");
    if (!vs_blob) return 0;
    ID3DBlob* ps_blob = compile(obj->pixel_shader, "ps_5_0",
                                "pixel shader compilation failed");
    if (!ps_blob) {
        vs_blob->Release();
        return 0;
    }

    const size_t old_globals_size = obj->shader_globals_buf_size;
    obj->shader_vars.clear();
    obj->shader_cbuffer.clear();
    obj->shader_has_globals = false;
    ID3D11ShaderReflection* reflection = nullptr;
    if (SUCCEEDED(D3DReflect(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(),
                             __uuidof(ID3D11ShaderReflection),
                             reinterpret_cast<void**>(&reflection))) && reflection) {
        D3D11_SHADER_DESC desc{};
        reflection->GetDesc(&desc);
        for (UINT i = 0; i < desc.ConstantBuffers; ++i) {
            ID3D11ShaderReflectionConstantBuffer* buffer =
                reflection->GetConstantBufferByIndex(i);
            if (!buffer) continue;
            D3D11_SHADER_BUFFER_DESC buffer_desc{};
            buffer->GetDesc(&buffer_desc);
            if (!buffer_desc.Name || std::strcmp(buffer_desc.Name, "$Globals") != 0) {
                continue;
            }
            obj->shader_cbuffer.assign(buffer_desc.Size, '\0');
            for (UINT v = 0; v < buffer_desc.Variables; ++v) {
                ID3D11ShaderReflectionVariable* variable =
                    buffer->GetVariableByIndex(v);
                if (!variable) continue;
                D3D11_SHADER_VARIABLE_DESC var_desc{};
                variable->GetDesc(&var_desc);
                D3D11_SHADER_TYPE_DESC type_desc{};
                if (ID3D11ShaderReflectionType* type = variable->GetType()) {
                    type->GetDesc(&type_desc);
                }
                DrawingObject::ShaderVar entry;
                entry.name = var_desc.Name ? var_desc.Name : "";
                entry.offset = var_desc.StartOffset;
                entry.size = var_desc.Size;
                entry.components =
                    (type_desc.Class == D3D_SVC_MATRIX_ROWS ||
                     type_desc.Class == D3D_SVC_MATRIX_COLUMNS)
                        ? type_desc.Rows * type_desc.Columns
                        : type_desc.Columns;
                entry.var_class = type_desc.Class;
                entry.var_type = type_desc.Type;
                obj->shader_vars.push_back(std::move(entry));
            }
            break;
        }
        // +0x101: `Type==2 && BindPoint==0` on a reflected resource
        // (@18025da8c). The numeric condition is proven; the enum name
        // is not resolved in the dossiers.
        for (UINT r = 0; r < desc.BoundResources; ++r) {
            D3D11_SHADER_INPUT_BIND_DESC bind{};
            reflection->GetResourceBindingDesc(r, &bind);
            if (static_cast<int>(bind.Type) == 2 && bind.BindPoint == 0) {
                obj->shader_has_globals = true;
            }
        }
        reflection->Release();
    }

    // Device objects (@0x18025d4c0 Create tail). A re-Create replaces the
    // previous VS/PS/RT/snapshot objects; the $Globals buffer is kept
    // when its size is unchanged (recreated only on change, @18025dcab).
    const bool keep_globals = obj->shader_globals_buf != nullptr &&
                              old_globals_size == obj->shader_cbuffer.size() &&
                              !obj->shader_cbuffer.empty();
    release_shader_device_objects(obj, /*release_globals=*/!keep_globals);
    if (g_D3DDevice) {
        ID3D11Device* device = g_D3DDevice;  // _DAT_1804f70c8
        device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(),
                                   nullptr, reinterpret_cast<ID3D11VertexShader**>(&obj->shader_vs));  // dev+0x60 @18025d8e7
        device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(),
                                  nullptr, reinterpret_cast<ID3D11PixelShader**>(&obj->shader_ps));    // dev+0x78 @18025d924

        // Offscreen RT (+0x120/+0x128/+0x130): Width/Height = (int)Size at
        // Create time, R8G8B8A8_UNORM, Bind = RT|SRV (@18025d661).
        const int rt_w = static_cast<int>(obj->size.x);
        const int rt_h = static_cast<int>(obj->size.y);
        if (rt_w > 0 && rt_h > 0) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = static_cast<UINT>(rt_w);
            td.Height = static_cast<UINT>(rt_h);
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;  // 0x1c
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;  // 0x28
            ID3D11Texture2D* tex = nullptr;
            if (SUCCEEDED(device->CreateTexture2D(&td, nullptr, &tex)) && tex) {
                obj->shader_render_tex = tex;
                device->CreateRenderTargetView(tex, nullptr,
                    reinterpret_cast<ID3D11RenderTargetView**>(&obj->shader_render_rtv));  // @18025d688
                device->CreateShaderResourceView(tex, nullptr,
                    reinterpret_cast<ID3D11ShaderResourceView**>(&obj->shader_render_srv));  // @18025d6a6
            }
        }

        // $Globals buffer (+0xa0, @18025dcab): dynamic, uploaded on dirty.
        if (!obj->shader_cbuffer.empty() && !keep_globals) {
            D3D11_BUFFER_DESC bd{};
            bd.ByteWidth = static_cast<UINT>(obj->shader_cbuffer.size());
            bd.Usage = D3D11_USAGE_DYNAMIC;
            bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            device->CreateBuffer(&bd, nullptr,
                                 reinterpret_cast<ID3D11Buffer**>(&obj->shader_globals_buf));
            obj->shader_globals_buf_size = obj->shader_cbuffer.size();
        }
        if (obj->shader_globals_buf) {
            obj->shader_globals_dirty = true;  // +0x100 @18025dcae
        }

        // Backbuffer snapshot (+0x108/+0x110/+0x118): only when +0x101.
        // Texture takes the main RTV texture's format (@18025dcd5). The
        // sampler descriptor is fully recovered from Create's stack build
        // (@18025dda3..18025ddf7; also FUN_1800d5bd0): zeroed stack, first
        // 16 bytes (Filter=MIN_MAG_MIP_LINEAR, AddressU/V/W=CLAMP) copied
        // from ROM @0x180493c30, then ComparisonFunc=1 (NEVER) at +0x18
        // (MOV [RBP+0xe8],1) and MaxLOD=0x7f7fffff (FLT_MAX) at +0x30
        // (MOV [RBP+0x100],0x7f7fffff); remaining fields (MipLODBias,
        // MinLOD, BorderColor, Min/MaxAnisotropy) stay zero.
        if (obj->shader_has_globals && g_MainRTV) {
            ID3D11Resource* back = nullptr;
            g_MainRTV->GetResource(&back);  // void return; null-checked below
            if (back) {
                D3D11_RESOURCE_DIMENSION dim = D3D11_RESOURCE_DIMENSION_UNKNOWN;
                back->GetType(&dim);
                if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
                    D3D11_TEXTURE2D_DESC bd{};
                    static_cast<ID3D11Texture2D*>(back)->GetDesc(&bd);
                    bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    bd.Usage = D3D11_USAGE_DEFAULT;
                    bd.CPUAccessFlags = 0;
                    bd.MiscFlags = 0;
                    ID3D11Texture2D* tex = nullptr;
                    if (SUCCEEDED(device->CreateTexture2D(&bd, nullptr, &tex)) && tex) {
                        obj->shader_snapshot_tex = tex;
                        device->CreateShaderResourceView(tex, nullptr,
                            reinterpret_cast<ID3D11ShaderResourceView**>(&obj->shader_snapshot_srv));  // @18025dda0
                    }
                    D3D11_SAMPLER_DESC sd{};  // ROM @0x180493c30 = first 16 B; rest zeroed on stack
                    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
                    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
                    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
                    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
                    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
                    sd.MaxLOD = D3D11_FLOAT32_MAX;
                    device->CreateSamplerState(&sd, reinterpret_cast<ID3D11SamplerState**>(&obj->shader_sampler));  // @18025ddf7
                }
                back->Release();
            }
        }

        // Built-in 32-byte cbuffer (+0x78, @18025de58): ByteWidth=0x20,
        // Usage=2 (DYNAMIC), Bind=4 (CONSTANT_BUFFER), CPUAccess=0x10000.
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = 0x20;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        device->CreateBuffer(&bd, nullptr,
                             reinterpret_cast<ID3D11Buffer**>(&obj->shader_builtin_buf));
    }

    vs_blob->Release();
    ps_blob->Release();
    obj->shader_created = true;
    return 0;
}

static const DrawingObject::ShaderVar* find_shader_var(const DrawingObject* obj,
                                                       const char* name) {
    for (const auto& var : obj->shader_vars) {
        if (var.name == name) return &var;
    }
    return nullptr;
}

// @0x18025ea60: DrawingShader:Set(name, value) — coerced write into the
// reflected $Globals slot (number/bool/Vector2/Color3/table).
static int drawing_shader_set(lua_State* L) {
    DrawingObject* obj = check_shader_object(L);
    if (!obj) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    const char* name = lua_tolstring(L, 2, nullptr);
    const DrawingObject::ShaderVar* var = find_shader_var(obj, name);
    if (!var) {
        luaL_error(L, "unknown shader variable '%s'", name);
        return 0;
    }
    if (var->offset + var->size > obj->shader_cbuffer.size() ||
        obj->shader_cbuffer.empty()) {
        luaL_error(L, "shader '%s' has not been created", name);
        return 0;
    }
    char* dst = obj->shader_cbuffer.data() + var->offset;
    const size_t capacity = var->size;

    auto write_floats = [dst, capacity](const float* values, size_t count) {
        const size_t floats = (std::min)(capacity / sizeof(float), count);
        if (floats > 0) std::memcpy(dst, values, floats * sizeof(float));
    };

    if (lua_isboolean(L, 3) && var->components == 1) {
        const uint32_t value = lua_toboolean(L, 3) ? 1u : 0u;
        std::memcpy(dst, &value, (std::min)(capacity, sizeof(value)));
    } else if (lua_isnumber(L, 3)) {
        const float scalar = static_cast<float>(lua_tonumberx(L, 3, nullptr));
        float values[16] = {};
        for (size_t i = 0; i < (std::min)(size_t{16}, static_cast<size_t>(var->components)); ++i) {
            values[i] = scalar;
        }
        write_floats(values, var->components);
    } else if (lua_touserdata(L, 3)) {
        // Vector2 (2 floats) or Color3 (3 floats) userdata layout.
        const Vec2f v = read_vector2_arg(L, 3);
        if (var->components == 2) {
            const float values[2] = {v.x, v.y};
            write_floats(values, 2);
        } else {
            const Color3f c = read_color3_arg(L, 3);
            const float values[3] = {c.r, c.g, c.b};
            write_floats(values, 3);
        }
    } else if (lua_istable(L, 3)) {
        float values[16] = {};
        const size_t count = (std::min)(size_t{16}, static_cast<size_t>(var->components));
        for (size_t i = 0; i < count; ++i) {
            // Tables arrive 1-based in Lua; read components by index.
            lua_rawgeti(L, 3, static_cast<int>(i + 1));
            values[i] = static_cast<float>(lua_tonumberx(L, -1, nullptr));
            lua_pop(L, 1);
        }
        write_floats(values, count);
    } else {
        luaL_typeerror(L, 3, "number, boolean, Vector2, Color3 or table");
        return 0;
    }
    obj->shader_globals_dirty = true;  // +0x100 @18025ecb9
    return 0;
}

// @0x18025f170: DrawingShader:Get(name) — read the reflected slot back in
// the shape its declared type implies.
static int drawing_shader_get(lua_State* L) {
    DrawingObject* obj = check_shader_object(L);
    if (!obj) return 0;
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    const char* name = lua_tolstring(L, 2, nullptr);
    const DrawingObject::ShaderVar* var = find_shader_var(obj, name);
    if (!var) {
        luaL_error(L, "unknown shader variable '%s'", name);
        return 0;
    }
    const char* src = obj->shader_cbuffer.data() + var->offset;
    const size_t available = var->offset < obj->shader_cbuffer.size()
        ? obj->shader_cbuffer.size() - var->offset : 0;
    const size_t readable = (std::min)(static_cast<size_t>(var->size), available);

    if (var->var_type == D3D_SVT_BOOL && var->components == 1) {
        uint32_t value = 0;
        if (readable >= sizeof(value)) std::memcpy(&value, src, sizeof(value));
        lua_pushboolean(L, value ? 1 : 0);
        return 1;
    }
    float values[16] = {};
    const size_t floats = (std::min)(readable / sizeof(float),
                                     static_cast<size_t>(var->components));
    if (floats > 0) std::memcpy(values, src, floats * sizeof(float));

    if (var->components == 1) {
        lua_pushnumber(L, values[0]);
        return 1;
    }
    if (var->components == 2) {
        return push_host_vector2(L, {values[0], values[1]});
    }
    if (var->components == 3) {
        return push_host_color3(L, {values[0], values[1], values[2]});
    }
    lua_createtable(L, static_cast<int>(var->components), 0);
    for (uint32_t i = 0; i < var->components; ++i) {
        lua_pushnumber(L, values[i]);
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    return 1;
}

} // namespace

// 0x1802604e0: Drawing.new / createrenderobj / createrenderobject
int drawing_new(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_typeerror(L, 1, "string");
        return 0;
    }
    const char* kind_str = lua_tolstring(L, 1, nullptr);
    DrawingObjectType type{};
    if (std::strcmp(kind_str, "Line") == 0) type = DrawingObjectType::Line;
    else if (std::strcmp(kind_str, "Circle") == 0) type = DrawingObjectType::Circle;
    else if (std::strcmp(kind_str, "Square") == 0) type = DrawingObjectType::Square;
    else if (std::strcmp(kind_str, "Text") == 0) type = DrawingObjectType::Text;
    else if (std::strcmp(kind_str, "Triangle") == 0) type = DrawingObjectType::Triangle;
    else if (std::strcmp(kind_str, "Quad") == 0) type = DrawingObjectType::Quad;
    else if (std::strcmp(kind_str, "Image") == 0) type = DrawingObjectType::Image;
    else if (std::strcmp(kind_str, "Shader") == 0) type = DrawingObjectType::Shader;
    else if (std::strcmp(kind_str, "Font") == 0) type = DrawingObjectType::Font;
    else {
        lua_pushnil(L);
        return 1;
    }

    auto* obj = new DrawingObject();
    obj->type = type;
    // @0x1802604e0 defaults: hidden, ZIndex 1, black (Image white),
    // Circle NumSides 250, Text Size 16.0. Font objects skip the cache
    // registration call (@0x1802b3020) in the original.
    obj->visible = false;
    obj->z_index = 1;
    obj->color = (type == DrawingObjectType::Image)
        ? Color3f{1.0f, 1.0f, 1.0f}
        : Color3f{0.0f, 0.0f, 0.0f};
    if (type == DrawingObjectType::Circle) obj->num_sides = 250;
    if (type != DrawingObjectType::Font) {
        std::lock_guard<std::mutex> lock(g_DrawingMutex);
        g_DrawingCache.push_back(obj);
    }

    auto** ud = static_cast<DrawingObject**>(lua_newuserdata(L, sizeof(DrawingObject*)));
    *ud = obj;

    lua_createtable(L, 0, 3);
    lua_pushstring(L, "DrawingObject");
    lua_setfield(L, -2, "__type");
    lua_pushcfunction(L, &drawing_meta_index, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, &drawing_meta_newindex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_setmetatable(L, -2);
    return 1;
}

// 0x1802614e0: isrenderobj
int drawing_isrenderobj(lua_State* L) {
    const char* tname = luaL_typename(L, 1);
    lua_pushboolean(L, (tname && std::strcmp(tname, "DrawingObject") == 0) ? 1 : 0);
    return 1;
}

// 0x180261590: getrenderproperty
int drawing_getrenderproperty(lua_State* L) {
    DrawingObject* obj = check_drawing_object(L, 1);
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    return push_drawing_property(L, obj, lua_tolstring(L, 2, nullptr));
}

// 0x180261800: setrenderproperty
int drawing_setrenderproperty(lua_State* L) {
    DrawingObject* obj = check_drawing_object(L, 1);
    if (!lua_isstring(L, 2)) {
        luaL_typeerror(L, 2, "string");
        return 0;
    }
    luaL_checkany(L, 3);
    apply_drawing_property(L, obj, lua_tolstring(L, 2, nullptr), 3);
    return 0;
}

// 0x180261a70: Drawing.clear / cleardrawcache — clears __OBJECT_EXISTS on
// every cached object, then deletes them through the @0x180260250 path
// (Image SRV / Shader COM released, object freed). Objects already
// removed via Remove/Destroy are out of the cache and survive until GC.
int drawing_clear(lua_State* L) {
    (void)L;
    std::vector<DrawingObject*> doomed;
    {
        std::lock_guard<std::mutex> lock(g_DrawingMutex);
        doomed.swap(g_DrawingCache);
    }
    for (DrawingObject* obj : doomed) {
        if (!obj) continue;
        obj->alive = false;
        if (obj->srv) {
            defer_release_d3d_srv(obj->srv);
            obj->srv = nullptr;
        }
        release_shader_device_objects(obj);
        delete obj;
    }
    return 0;
}

// 0x1802635d0: DrawingImmediate.Rectangle
int drawing_imm_rectangle(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Rectangle;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.p2 = read_vector2_arg(L, 2);
    cmd.color = read_color3_arg(L, 3);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 4));
    cmd.rounding = static_cast<float>(luaL_checknumber(L, 5));
    cmd.thickness = static_cast<float>(luaL_checknumber(L, 6));
    cmd.filled = false;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180263750: DrawingImmediate.FilledRectangle
int drawing_imm_filled_rectangle(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Rectangle;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.p2 = read_vector2_arg(L, 2);
    cmd.color = read_color3_arg(L, 3);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 4));
    cmd.rounding = static_cast<float>(luaL_checknumber(L, 5));
    cmd.filled = true;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x1802639a0: DrawingImmediate.Circle
int drawing_imm_circle(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Circle;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.radius = static_cast<float>(luaL_checknumber(L, 2));
    cmd.color = read_color3_arg(L, 3);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 4));
    cmd.num_sides = static_cast<int32_t>(luaL_checknumber(L, 5));
    cmd.thickness = static_cast<float>(luaL_checknumber(L, 6));
    cmd.filled = false;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180263b20: DrawingImmediate.FilledCircle
int drawing_imm_filled_circle(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Circle;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.radius = static_cast<float>(luaL_checknumber(L, 2));
    cmd.color = read_color3_arg(L, 3);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 4));
    cmd.num_sides = static_cast<int32_t>(luaL_checknumber(L, 5));
    cmd.filled = true;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180263d40: DrawingImmediate.Line
int drawing_imm_line(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Line;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.p2 = read_vector2_arg(L, 2);
    cmd.color = read_color3_arg(L, 3);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 4));
    cmd.thickness = static_cast<float>(luaL_checknumber(L, 5));
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180263fc0: DrawingImmediate.Triangle
int drawing_imm_triangle(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Triangle;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.p2 = read_vector2_arg(L, 2);
    cmd.p3 = read_vector2_arg(L, 3);
    cmd.color = read_color3_arg(L, 4);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 5));
    cmd.thickness = static_cast<float>(luaL_checknumber(L, 6));
    cmd.filled = false;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180264150: DrawingImmediate.FilledTriangle
int drawing_imm_filled_triangle(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Triangle;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.p2 = read_vector2_arg(L, 2);
    cmd.p3 = read_vector2_arg(L, 3);
    cmd.color = read_color3_arg(L, 4);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 5));
    cmd.filled = true;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x1802643c0: DrawingImmediate.Quad
int drawing_imm_quad(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Quad;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.p2 = read_vector2_arg(L, 2);
    cmd.p3 = read_vector2_arg(L, 3);
    cmd.p4 = read_vector2_arg(L, 4);
    cmd.color = read_color3_arg(L, 5);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 6));
    cmd.thickness = static_cast<float>(luaL_checknumber(L, 7));
    cmd.filled = false;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180264570: DrawingImmediate.FilledQuad
int drawing_imm_filled_quad(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Quad;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.p2 = read_vector2_arg(L, 2);
    cmd.p3 = read_vector2_arg(L, 3);
    cmd.p4 = read_vector2_arg(L, 4);
    cmd.color = read_color3_arg(L, 5);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 6));
    cmd.filled = true;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180264830: DrawingImmediate.Text
int drawing_imm_text(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Text;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.font = static_cast<int32_t>(luaL_checknumber(L, 2));
    cmd.text_size = static_cast<float>(luaL_checknumber(L, 3));
    cmd.color = read_color3_arg(L, 4);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 5));
    if (!lua_isstring(L, 6)) {
        luaL_typeerror(L, 6, "string");
        return 0;
    }
    size_t len = 0;
    const char* txt = lua_tolstring(L, 6, &len);
    cmd.text.assign(txt ? txt : "", len);
    if (!lua_isboolean(L, 7)) {
        luaL_typeerror(L, 7, "boolean");
        return 0;
    }
    cmd.centered = lua_toboolean(L, 7) != 0;
    cmd.outlined = false;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x1802649e0: DrawingImmediate.OutlinedText
int drawing_imm_outlined_text(lua_State* L) {
    ImmediateDrawCmd cmd;
    cmd.kind = ImmediateDrawCmd::Kind::Text;
    cmd.p1 = read_vector2_arg(L, 1);
    cmd.font = static_cast<int32_t>(luaL_checknumber(L, 2));
    cmd.text_size = static_cast<float>(luaL_checknumber(L, 3));
    cmd.color = read_color3_arg(L, 4);
    cmd.opacity = static_cast<float>(luaL_checknumber(L, 5));
    cmd.outline_color = read_color3_arg(L, 6);
    cmd.outline_opacity = static_cast<float>(luaL_checknumber(L, 7));
    if (!lua_isstring(L, 8)) {
        luaL_typeerror(L, 8, "string");
        return 0;
    }
    size_t len = 0;
    const char* txt = lua_tolstring(L, 8, &len);
    cmd.text.assign(txt ? txt : "", len);
    if (!lua_isboolean(L, 9)) {
        luaL_typeerror(L, 9, "boolean");
        return 0;
    }
    cmd.centered = lua_toboolean(L, 9) != 0;
    cmd.outlined = true;
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    g_ImmediateQueue.push_back(std::move(cmd));
    return 0;
}

// 0x180265510: DrawingImmediate.GetPaint
int drawing_imm_get_paint(lua_State* L) {
    const int32_t z_index = (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) ? luaL_checkinteger(L, 1) : 0;

    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    auto it = g_PaintSignals.find(z_index);
    if (it != g_PaintSignals.end() && it->second.owner_thread != nullptr &&
        read_field<void*>(it->second.owner_thread, lua_state_offsets::kGlobalState) ==
        read_field<void*>(L, lua_state_offsets::kGlobalState)) {
        lua_rawgeti(it->second.owner_thread, LUA_REGISTRYINDEX, it->second.signal_ref);
        lua_xmove(it->second.owner_thread, L, 1);
        return 1;
    }

    lua_State* holder = lua_newthread(L);
    lua_ref(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, LUA_GLOBALSINDEX, "PsmSignal");
    lua_getfield(L, -1, "new");
    lua_remove(L, -2);
    lua_call(L, 0, 1);

    lua_pushvalue(L, -1);
    lua_xmove(L, holder, 1);
    const int sig_ref = lua_ref(holder, -1);
    lua_pop(holder, 1);

    g_PaintSignals[z_index] = PaintSignalEntry{sig_ref, holder};
    return 1;
}

// ---------------------------------------------------------------------------
// Bridge entry points used by the scheduler / overlay. These keep the
// `DrawingObject` layout private to this translation unit.
// ---------------------------------------------------------------------------

void drawing_register_external_object(void* object) {
    if (!object) return;
    auto* obj = static_cast<DrawingObject*>(object);
    std::lock_guard<std::mutex> lock(g_DrawingMutex);
    if (std::find(g_DrawingCache.begin(), g_DrawingCache.end(), obj) ==
        g_DrawingCache.end()) {
        g_DrawingCache.push_back(obj);
    }
}

bool drawing_forget_external_object(void* object) {
    if (!object) return false;
    auto* obj = static_cast<DrawingObject*>(object);

    {
        std::lock_guard<std::mutex> lock(g_DrawingMutex);
        const auto it = std::find(g_DrawingCache.begin(), g_DrawingCache.end(),
                                  obj);
        if (it == g_DrawingCache.end()) return false;
        g_DrawingCache.erase(it);
        obj->visible = false;
        obj->alive = false;
    }

    if (obj->srv) {
        luau::defer_release_d3d_srv(obj->srv);
        obj->srv = nullptr;
    }
    release_shader_device_objects(obj);
    delete obj;
    return true;
}

void drawing_clear_external_cache() {
    std::vector<DrawingObject*> doomed;
    {
        std::lock_guard<std::mutex> lock(g_DrawingMutex);
        doomed.swap(g_DrawingCache);
        g_ImmediateQueue.clear();
    }

    for (DrawingObject* obj : doomed) {
        if (!obj) continue;
        obj->visible = false;
        obj->alive = false;
        if (obj->srv) {
            luau::defer_release_d3d_srv(obj->srv);
            obj->srv = nullptr;
        }
        release_shader_device_objects(obj);
        delete obj;
    }
}

void drawing_render_external_frame() {
    if (!ImGui::GetCurrentContext()) return;
    ImGuiContext* ctx = ImGui::GetCurrentContext();
    if (!ctx->WithinFrameScope) {
        // Outside ImGui::NewFrame()..ImGui::Render() any draw list we touch
        // would be discarded; leave the queue intact for the present hook.
        return;
    }

    ImDrawList* background = ImGui::GetBackgroundDrawList();
    ImDrawList* foreground = ImGui::GetForegroundDrawList();
    if (!background && !foreground) return;

    std::vector<DrawingObject*> objects;
    std::vector<ImmediateDrawCmd> immediate;
    {
        std::lock_guard<std::mutex> lock(g_DrawingMutex);
        objects = g_DrawingCache;
        immediate.swap(g_ImmediateQueue);
    }

    std::stable_sort(objects.begin(), objects.end(),
                     [](const DrawingObject* a, const DrawingObject* b) {
                         return (a ? a->z_index : 0) < (b ? b->z_index : 0);
                     });

    for (DrawingObject* obj : objects) {
        if (!obj || !obj->visible || !obj->alive) continue;
        ImDrawList* list = (obj->z_index >= 0 && foreground) ? foreground
                                                             : background;
        draw_drawing_object(list, obj);
    }

    ImDrawList* immediate_list = foreground ? foreground : background;
    for (ImmediateDrawCmd& cmd : immediate) {
        draw_immediate_command(immediate_list, cmd);
    }
}

} // namespace open_potassium::apis

namespace open_potassium {

// @0x1802b3020: add a Drawing object created outside this module to the cache.
void register_drawing_external(void* object) {
    apis::drawing_register_external_object(object);
}

// @0x180260250: remove and delete a cache-owned Drawing object.
bool forget_drawing_object(void* object) {
    return apis::drawing_forget_external_object(object);
}

// @0x1802cbf20: drop every Drawing object and queued immediate command.
void clear_drawing_cache() {
    apis::drawing_clear_external_cache();
}

// @0x1802b7950: draw cached objects and the immediate queue for this frame.
void render_drawing_frame(lua_State* /*L*/) {
    apis::drawing_render_external_frame();
}

} // namespace open_potassium

