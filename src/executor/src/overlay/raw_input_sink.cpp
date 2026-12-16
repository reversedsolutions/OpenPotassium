/*
 * [OpenPotassium] Overlay raw-input sink - see raw_input_sink.hpp.
 */

#include "raw_input_sink.hpp"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace open_potassium::overlay {
namespace {

std::mutex g_RawInputMutex;
std::vector<RAWINPUTDEVICE> g_SavedDevices; // @0x1804f6bc0..0x1804f6bd0
bool g_Suspended = false;

bool is_mouse_or_keyboard(const RAWINPUTDEVICE& device) {
    // Usage page 1 (generic desktop), usage 2 (mouse) or 6 (keyboard). The
    // binary tests `((usage - 2) & 0xFFFB) == 0`.
    return device.usUsagePage == 1 && (device.usUsage == 2 || device.usUsage == 6);
}

bool same_registration(const RAWINPUTDEVICE& a, const RAWINPUTDEVICE& b) {
    return a.usUsagePage == b.usUsagePage && a.usUsage == b.usUsage;
}

// @0x180185870: the device list is sorted by usage page, then usage, before the
// displacement list is built. Order matters because the same order is replayed
// when the host registrations are restored.
void sort_devices(std::vector<RAWINPUTDEVICE>& devices) {
    std::sort(devices.begin(), devices.end(),
              [](const RAWINPUTDEVICE& a, const RAWINPUTDEVICE& b) {
                  if (a.usUsagePage != b.usUsagePage) return a.usUsagePage < b.usUsagePage;
                  return a.usUsage < b.usUsage;
              });
}

bool contains(const std::vector<RAWINPUTDEVICE>& devices, const RAWINPUTDEVICE& needle) {
    return std::any_of(devices.begin(), devices.end(),
                       [&](const RAWINPUTDEVICE& d) { return same_registration(d, needle); });
}

} // namespace

// --- mirrored host layouts (@0x1800d6ed0) ----------------------------------
//
// The tracking call receives the overlay context and the host's per-frame input
// state. Every offset below is recovered from the decompiled body; the structs
// are cast targets only and are never constructed by this module.

// One entry in the per-frame window list. The HWND sits at +0x48 of the object
// referenced by the entry pointer, the device id at +0.
struct InputEntry {
    std::int32_t device_id;        // +0x00
    std::uint8_t reserved[0x48 - 0x04];
    HWND         window;           // +0x48
};
static_assert(offsetof(InputEntry, device_id) == 0x00, "InputEntry::device_id");
static_assert(offsetof(InputEntry, window) == 0x48, "InputEntry::window");

struct InputFrameState {
    std::uint8_t  reserved0[0x118];
    std::int32_t  window_count;    // +0x118
    std::uint8_t  reserved1[0x120 - 0x11C];
    InputEntry**  entries;         // +0x120
};
static_assert(offsetof(InputFrameState, window_count) == 0x118, "InputFrameState::window_count");
static_assert(offsetof(InputFrameState, entries) == 0x120, "InputFrameState::entries");

// The window object reached through context+0xA0. +0x10 is the per-frame
// "suppress position update" flag the original tests before writing ImGui state.
struct OverlayWindowState {
    HWND         window;           // +0x00
    std::uint8_t reserved[0x10 - 0x08];
    std::int32_t suppress_position; // +0x10
};
static_assert(offsetof(OverlayWindowState, window) == 0x00, "OverlayWindowState::window");
static_assert(offsetof(OverlayWindowState, suppress_position) == 0x10,
              "OverlayWindowState::suppress_position");

// The overlay context. Only the fields read by 0x1800d6ed0 are named; the gaps
// are pinned so the offsets cannot drift with a compiler change.
struct OverlayInputContext {
    std::uint32_t flags;           // +0x000, bit 0x400 = stored position is screen space
    std::uint8_t  reserved0[0x0A0 - 0x004];
    OverlayWindowState* window_state; // +0x0A0
    std::uint8_t  reserved1[0x0BB - 0x0A8];
    bool          cursor_locked;   // +0x0BB
    std::uint8_t  reserved2[0x0E0 - 0x0BC];
    void*         device_store;    // +0x0E0
    float         cursor_pos[2];   // +0x0E8
    std::uint8_t  reserved3[0x0BA9 - 0x0F0];
    bool          raw_tracking;    // +0x0BA9
};
static_assert(offsetof(OverlayInputContext, flags) == 0x000, "OverlayInputContext::flags");
static_assert(offsetof(OverlayInputContext, window_state) == 0x0A0,
              "OverlayInputContext::window_state");
static_assert(offsetof(OverlayInputContext, cursor_locked) == 0x0BB,
              "OverlayInputContext::cursor_locked");
static_assert(offsetof(OverlayInputContext, device_store) == 0x0E0,
              "OverlayInputContext::device_store");
static_assert(offsetof(OverlayInputContext, cursor_pos) == 0x0E8,
              "OverlayInputContext::cursor_pos");
static_assert(offsetof(OverlayInputContext, raw_tracking) == 0x0BA9,
              "OverlayInputContext::raw_tracking");

// 28-byte record: type 4 = pointer moved to a different device; +0x04 is 1 and
// the device id is stored at +0x0C. The remaining dwords are zero.
struct DeviceRecord {
    std::int32_t type;             // +0x00
    std::int32_t kind;             // +0x04 (1)
    std::int32_t reserved0;        // +0x08
    std::int32_t device_id;        // +0x0C
    std::int32_t reserved1;        // +0x10
    std::int32_t reserved2;        // +0x14
    std::int32_t reserved3;        // +0x18
};
static_assert(sizeof(DeviceRecord) == 0x1C, "28-byte device record");
static_assert(offsetof(DeviceRecord, device_id) == 0x0C, "DeviceRecord::device_id");

// The device store lives at the end of a ~5 KB context object, hence the large
// gaps. Growth policy is 1.5x with a floor of 8 (see FUN_1800c3880).
struct DeviceStore {
    std::uint8_t  reserved0[0x10C];
    std::int32_t  fallback_id;     // +0x10C
    std::uint8_t  reserved1[0x1420 - 0x110];
    std::int32_t  count;           // +0x1420
    std::int32_t  capacity;        // +0x1424
    DeviceRecord* data;            // +0x1428
};
static_assert(offsetof(DeviceStore, fallback_id) == 0x10C, "DeviceStore::fallback_id");
static_assert(offsetof(DeviceStore, count) == 0x1420, "DeviceStore::count");
static_assert(offsetof(DeviceStore, capacity) == 0x1424, "DeviceStore::capacity");
static_assert(offsetof(DeviceStore, data) == 0x1428, "DeviceStore::data");

bool raw_input_suspended() {
    std::lock_guard<std::mutex> lock(g_RawInputMutex);
    return g_Suspended;
}

void suspend_raw_input_mouse_keyboard() {
    std::lock_guard<std::mutex> lock(g_RawInputMutex);
    if (g_Suspended) return;

    // @0x1802c46f0: first call sizes the list, second fills it.
    UINT count = 0;
    if (::GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE)) == static_cast<UINT>(-1) ||
        count == 0) {
        return;
    }
    std::vector<RAWINPUTDEVICE> devices(count);
    if (::GetRegisteredRawInputDevices(devices.data(), &count, sizeof(RAWINPUTDEVICE)) ==
        static_cast<UINT>(-1)) {
        return;
    }
    devices.resize(count);
    sort_devices(devices);

    // @0x1802c46f0: one RIDEV_REMOVE entry per mouse/keyboard collection, and
    // only the collections that are not already in the saved vector are queued
    // for the merge at @0x1802c6710.
    std::vector<RAWINPUTDEVICE> removals;
    std::vector<RAWINPUTDEVICE> newly_displaced;
    for (const RAWINPUTDEVICE& device : devices) {
        if (!is_mouse_or_keyboard(device)) {
            continue;
        }
        // @0x1802c4a10: {usage page 1, same usage, dwFlags = RIDEV_REMOVE, target NULL}
        RAWINPUTDEVICE removal{};
        removal.usUsagePage = 1;
        removal.usUsage = device.usUsage;
        removal.dwFlags = RIDEV_REMOVE;
        removal.hwndTarget = nullptr;
        removals.push_back(removal);

        if (!contains(g_SavedDevices, device) && !contains(newly_displaced, device)) {
            newly_displaced.push_back(device);
        }
    }

    if (removals.empty()) {
        return;
    }

    // @0x1802c4a67: the guarded branch registers the removals first; the host
    // registrations are merged into the saved vector only when that succeeds.
    if (::RegisterRawInputDevices(removals.data(), static_cast<UINT>(removals.size()),
                                  sizeof(RAWINPUTDEVICE))) {
        g_SavedDevices.insert(g_SavedDevices.end(), newly_displaced.begin(),
                              newly_displaced.end());
        g_Suspended = true;
    }
}

void resume_raw_input() {
    std::lock_guard<std::mutex> lock(g_RawInputMutex);
    if (!g_Suspended) return;
    if (!g_SavedDevices.empty()) {
        if (::RegisterRawInputDevices(g_SavedDevices.data(),
                                      static_cast<UINT>(g_SavedDevices.size()),
                                      sizeof(RAWINPUTDEVICE))) {
            g_SavedDevices.clear();
            g_Suspended = false;
        }
    } else {
        g_Suspended = false;
    }
}

std::uint32_t capture_keybind() {
    static constexpr int kMouseFirst[] = {1, 2, 4, 5, 6}; // VK_LBUTTON..XBUTTON2
    for (const int vk : kMouseFirst) {
        if (::GetAsyncKeyState(vk) < 0) return static_cast<std::uint32_t>(vk);
    }
    for (int vk = 1; vk < 0x100; ++vk) {
        if (::GetAsyncKeyState(vk) < 0) {
            return vk == VK_ESCAPE ? 0u : static_cast<std::uint32_t>(vk);
        }
    }
    return 0;
}

CursorPosition update_mouse_device_tracking(OverlayInputContext* context,
                                            InputFrameState* input) {
    CursorPosition result{};
    if (!context || !context->window_state) {
        return result;
    }
    HWND window = context->window_state->window;
    if (!window) {
        return result;
    }

    // @0x1800d6ed0: one GetCursorPos per frame; the foreground test decides
    // whether the position is allowed to reach ImGui.
    POINT screen{};
    const BOOL have_cursor = ::GetCursorPos(&screen);

    bool window_active = false;
    const HWND foreground = ::GetForegroundWindow();
    if (foreground) {
        if (foreground == window || ::IsChild(window, foreground)) {
            window_active = true;
        } else if (input && input->entries && input->window_count > 0) {
            // The original also accepts a foreground window that is present in
            // the per-frame window list (@0x1800d6fe0..0x1800d7020).
            for (std::int32_t i = 0; i < input->window_count; ++i) {
                const InputEntry* entry = input->entries[i];
                if (entry && entry->window == foreground) {
                    window_active = true;
                    break;
                }
            }
        }
    }

    if (window_active) {
        bool suppress_position = false;
        if (context->cursor_locked) {
            // @0x1800d7088: drive the cursor back to the stored point every
            // frame. Bit 0x400 means the stored point is already screen space.
            POINT target{};
            target.x = static_cast<LONG>(context->cursor_pos[0]);
            target.y = static_cast<LONG>(context->cursor_pos[1]);
            if ((context->flags & 0x400u) == 0) {
                // @0x1800d70ab: ClientToScreen uses the foreground window
                // (RDI), which is the game window or a child/listed window.
                ::ClientToScreen(foreground, &target);
            }
            ::SetCursorPos(target.x, target.y);
            if (context->cursor_locked) {
                // Still locked: the binary re-tests the byte and skips the
                // ImGui position write for this frame.
                suppress_position = true;
            }
        }

        if (!suppress_position && context->window_state->suppress_position == 0 && have_cursor) {
            POINT client{screen};
            if ((context->flags & 0x400u) == 0) {
                ::ScreenToClient(window, &client);
            }
            result.x = client.x;
            result.y = client.y;
            result.valid = true;
            // The original stores this through FUN_180097960 (ImGui mouse
            // position); the caller owns that write.
        }
    }

    // @0x1800d6fc9: resolve the device under the cursor through the per-frame
    // window list. No entry means device 0.
    std::int32_t under_device = 0;
    if (have_cursor) {
        const HWND under = ::WindowFromPoint(screen);
        if (under && input && input->entries && input->window_count > 0) {
            for (std::int32_t i = 0; i < input->window_count; ++i) {
                const InputEntry* entry = input->entries[i];
                if (entry && entry->window == under) {
                    under_device = entry->device_id;
                    break;
                }
            }
        }
    }

    // @0x1800d7024: record a type-4 transition when the device changes.
    if (context->raw_tracking && context->device_store) {
        auto* store = static_cast<DeviceStore*>(context->device_store);
        std::int32_t last_device = store->fallback_id;
        for (std::int32_t i = store->count - 1; i >= 0; --i) {
            if (store->data[i].type == 4) {
                last_device = store->data[i].device_id;
                break;
            }
        }

        if (last_device != under_device) {
            if (store->count == store->capacity) {
                // FUN_1800c3880 growth policy: 1.5x, floor 8, at least count+1.
                const std::int32_t grown =
                    store->capacity != 0 ? store->capacity + store->capacity / 2 : 8;
                const std::int32_t next =
                    grown > store->count + 1 ? grown : store->count + 1;
                auto* resized = static_cast<DeviceRecord*>(
                    std::realloc(store->data, static_cast<std::size_t>(next) * sizeof(DeviceRecord)));
                if (!resized) {
                    return result;
                }
                store->data = resized;
                store->capacity = next;
            }
            DeviceRecord record{};
            record.type = 4;
            record.kind = 1;
            record.device_id = under_device;
            store->data[store->count++] = record;
        }
    }

    return result;
}

CursorPosition track_game_cursor(HWND game_window) {
    // The engine allocates the context, window state, device store and input
    // frame state as a single module-owned block. The reconstructed overlay
    // does not own that block, so equivalent storage is kept here; every field
    // touched by 0x1800D6ED0 is initialized to its recovered neutral value.
    struct TrackingState {
        OverlayInputContext context{};
        OverlayWindowState window{};
        DeviceStore device_store{};
        InputFrameState input{};
    };
    static TrackingState state;

    state.window.window = game_window;
    state.window.suppress_position = 0;

    state.context.flags = 0;              // +0x000: client-space coordinates
    state.context.window_state = &state.window;
    state.context.cursor_locked = false;  // +0x0BB: no menu cursor lock
    state.context.device_store = &state.device_store;
    state.context.cursor_pos[0] = 0.0f;
    state.context.cursor_pos[1] = 0.0f;
    state.context.raw_tracking = true;    // +0x0BA9

    state.input.window_count = 0;
    state.input.entries = nullptr;

    return update_mouse_device_tracking(&state.context, &state.input);
}

} // namespace open_potassium::overlay
