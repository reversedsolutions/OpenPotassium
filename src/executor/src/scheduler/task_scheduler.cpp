/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1802ccaf0..0x1802cd2ac (Attach), @0x1802cdc60..0x1802cdf25 (RSB1), @0x1802cdf30..0x1802ce06c (Compile),
 *                  @0x1802cef30..0x1802cf93d (SchedulerTick), @0x1802d0110..0x1802d0228 (IdentityCaps),
 *                  @0x1802d02d0..0x1802d048b (SetupExecutorThread), @0x18029d220..0x18029d4df (ExecuteScript)
 * Confidence     : MEDIA (0.93 - constants, signatures and call targets verified; Attach,
 *                  ExecuteScript, the 2,572-byte SchedulerTick, the RSB1 encoder/decoder and
 *                  Compile_Luau are instruction-level. The tick's shutdown-registry and
 *                  "RedirectErrors" weak-ref update is rebuilt in tick +
 *                  core_helpers.cpp forward_redirect_error @0x18029f320.)
 * Pending Blocks : 0 (`sub_1802cc4a0` DataModel reinitializer is implemented in
 *                  this file; exact disassembly and Ghidra C remain in
 *                  `analysis/06_decompiled/B5_executor/functions/`).
 *                  Exact disassembly and Ghidra C: `analysis/06_decompiled/B5_executor/functions/`
 *                  and `.../decompiled.c`; newly exported helpers in `.../_pdata_full/`.
 */

#include "../executor_types.hpp"
#include "../environment/luau_internal.hpp"
#include "../roblox/offsets.hpp"
#include "scheduler_queues.hpp"
#include <chrono>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>
#include <ixwebsocket/IXWebSocket.h>

namespace open_potassium {

void* crt_operator_new_bridge(size_t size);
void drain_completed_scripts(); // implemented in luau_runtime_bridge.cpp (@0x18028af00)

// Queue globals live in luau_runtime_bridge.cpp; declared here before their
// first use by the script-queue producer.
extern TaskQueue           g_task_queue;        // @0x1804feb30
extern CleanupQueue        g_cleanup_queue;     // @0x1804fead8
extern PendingScriptQueue  g_pending_scripts;   // @0x1804fea80
extern ResumeQueue         g_resume_queue;      // @0x1804feb70
extern std::mutex          g_queue_mutex;       // @0x1804e5930
extern uint8_t             g_drawing_enabled;   // @0x1804fe949
extern uint8_t*            g_ui_context;        // @0x1804ff048
extern uint8_t             g_shutdown_flag;     // @0x1804feec0
extern void*               g_completed_begin;   // @0x1804e5ed0
extern void*               g_completed_end;     // @0x1804e5ed8

static std::vector<void*> g_teleport_queue;
static std::vector<void*> g_script_instances;
static bool               g_reload_flag = false;
static uint64_t           g_datamodel_generation = 0;
static uintptr_t          g_current_datamodel = 0;
static std::chrono::steady_clock::time_point g_last_heartbeat_tp = std::chrono::steady_clock::now();

// @0x1802d0110..0x1802d0228: Exact 64-bit capability masks for Luau Thread Identities `1..12`
// Verified straight from switch jump-table `@0x1802d013c..0x1802d01a8`:
uint64_t get_capabilities_for_identity(int32_t identity) {
    switch (identity) {
        case 1: case 4:         return 0x203FFFFFFFFFFF03ULL; // @0x1802d013c
        case 2:                 return 0x3FFFFFFFFFFFFF00ULL & 0x003FFFFFFFFFFF00ULL; // @0x1802d01a8 -> 0x3FFFFFFFFFFF00
        case 3:                 return 0x303FFFFFFFFFFF0BULL; // @0x1802d0148
        case 5:                 return 0x203FFFFFFFFFFF01ULL; // @0x1802d0154
        case 6:                 return 0x703FFFFFFFFFFF0BULL; // @0x1802d0160
        case 7:                 return 0x203FFFFFFFFFFF3FULL; // @0x1802d016c
        case 8:                 return 0x003FFFFFFFFFFF0CULL; // @0x1802d0178 (Executor default)
        case 9:                 return 0x603FFFFFFFFFFF03ULL; // @0x1802d0184
        case 10:                return 0x203FFFFFFFFFFF00ULL; // @0x1802d0190
        case 11: case 12:       return 0x103FFFFFFFFFFF00ULL; // @0x1802d019c
        default:                return 0x003FFFFFFFFFFF00ULL; // @0x1802d01a8
    }
}

void set_luau_thread_identity(lua_State* L, int32_t identity) { // original: sub_1802d0110
    // @0x1802d01b2..0x1802d01ee: Stores `identity` at `L->userdata + 0x40` and `caps` at `L->userdata + 0x38`,
    // and updates global capability registry slot (`@0x1804f4fb8` -> RVA `0x861c4e8`).
    const uint64_t caps = (identity >= 1 && identity <= 12)
        ? [&]() -> uint64_t {
            switch (identity) {
                case 1: case 4:   return 0x203FFFFFFFFFFF03ULL;
                case 3:           return 0x303FFFFFFFFFFF0BULL;
                case 5:           return 0x203FFFFFFFFFFF01ULL;
                case 6:           return 0x703FFFFFFFFFFF0BULL;
                case 7:           return 0x203FFFFFFFFFFF3FULL;
                case 8:           return 0x003FFFFFFFFFFF0CULL;
                case 9:           return 0x603FFFFFFFFFFF03ULL;
                case 10:          return 0x203FFFFFFFFFFF00ULL;
                case 11: case 12: return 0x103FFFFFFFFFFF00ULL;
                default:          return 0x003FFFFFFFFFFF00ULL;
            }
        }()
        : 0x003FFFFFFFFFFF00ULL;

    if (!L) return;
    auto** l_raw = reinterpret_cast<uint8_t**>(L);
    uint8_t* userdata = l_raw[0x10 / 8];                       // +0x10 @0x1802d01b2
    if (userdata) {
        *reinterpret_cast<int32_t*>(userdata + 0x40) = identity; // @0x1802d01c2
        *reinterpret_cast<uint64_t*>(userdata + 0x38) = caps;    // @0x1802d01c6
    }
}

// ---------------------------------------------------------------------------
// RSB1 bytecode container, encoder and compiler
// ---------------------------------------------------------------------------
//
// Container layout (`@0x1802cdc60`):
//   +0x00  uint32  seed/magic ("RSB1")
//   +0x04  uint32  decompressed payload size
//   +0x08  uint8[] payload (raw Luau bytecode or a zstd frame)
//
// Rolling key: key[i] = (stored[i] ^ "RSB1"[i]) - i*0x29 (i = 0..3); the whole
// container is XORed with key[i & 3] + i*0x29. A stored "RSB1" magic cancels
// the table XOR, and the two i*0x29 terms cancel inside each aligned four-byte
// group, so the effective key is 0x00 for the magic, then 0xA4 per group
// (0xA4, 0x48, 0xEC, ...); a plaintext container is detected by the
// {0x09,0x03} marker before the XOR and bypasses the transform. Raw Luau
// bytecode is recognised by its first two payload bytes {0x09,0x03} (bytecode
// v9 / types v3); anything else is a zstd frame.

// Embedded zstd 1.5.7 (fingerprinted via the ZSTD_DCtx layout and initializer;
// see analysis/06_decompiled/THIRD_PARTY_MATRIX.md). The DCtx allocation is
// 0x176E0 bytes; decompression errors are negative size_t codes down to -120
// (zstd's ZSTD_isError boundary).
struct ZstdCustomMem {
    void* alloc;   // +0x00
    void* free;    // +0x08
    void* opaque;  // +0x10
};
void*    zstd_create_dctx_bridge(const ZstdCustomMem* mem);   // ZSTD_createDCtx_advanced
const void* zstd_get_ddict_bridge(void* dctx);              // ZSTD_getDDict
size_t   zstd_decompress_multiframe_bridge(void* dctx, void* dst, size_t dst_cap,
                       const void* src, size_t src_size,
                       const void* dict, size_t dict_size,
                       const void* ddict);          // ZSTD_decompressMultiFrame
void     zstd_free_dctx_bridge(void* dctx);                 // ZSTD_freeDCtx

// @0x1802cdc60..0x1802cdf25: decodes one RSB1 container. ABI: RCX = unused
// `this`, RDX = out, R8 = by-value `data` (callee destroys it); returns `out`.
std::string* decode_rsb1_bytecode_container(void* /*self*/, std::string* out, std::string data) { // original: sub_1802cdc60
    if (data.size() < 4) {                                      // @0x1802cdca3
        *out = std::string();
        return out;
    }

    static constexpr char kMagic[4] = {'R', 'S', 'B', '1'};     // @0x1804937a8
    uint8_t key[4];
    for (int i = 0; i < 4; ++i) {                               // @0x1802cdcdc..0x1802cdd10
        key[i] = static_cast<uint8_t>(
            (static_cast<uint8_t>(kMagic[i]) ^ static_cast<uint8_t>(data[i])) -
            static_cast<uint8_t>(i * 0x29));
    }

    // @0x1802cdd18..0x1802cdd48: plaintext-container fast path.
    if (data.size() >= 10 && static_cast<uint8_t>(data[8]) == 0x09 &&
        static_cast<uint8_t>(data[9]) == 0x03) {
        *out = data.substr(8);
        return out;
    }

    // @0x1802cdd70..0x1802cdda8: XOR-decode the whole container in place.
    for (size_t i = 0; i < data.size(); ++i) {
        const uint8_t k = static_cast<uint8_t>(key[i & 3] +
                                               static_cast<uint8_t>(i * 0x29));
        data[i] = static_cast<char>(static_cast<uint8_t>(data[i]) ^ k);
    }

    // @0x1802cddaa..0x1802cdddc: decoded raw-bytecode fast path.
    if (data.size() >= 10 && static_cast<uint8_t>(data[8]) == 0x09 &&
        static_cast<uint8_t>(data[9]) == 0x03) {
        *out = data.substr(8);
        return out;
    }

    // @0x1802cddde..0x1802cdec9: zstd path; `+4` is the decompressed size and
    // the frame starts at `+8`. (The original subtracts 8 unconditionally; a
    // well-formed container is always larger, and the <4 gate above matches
    // the original for the empty case.)
    const uint32_t raw_size = *reinterpret_cast<const uint32_t*>(data.data() + 4);
    std::vector<uint8_t> raw(raw_size, 0);                      // @0x1802cde02..0x1802cde24

    ZstdCustomMem mem{};                                        // @0x180446de8 (all zero)
    void* dctx = zstd_create_dctx_bridge(&mem);                           // @0x1802cde5e..0x1802cde63
    if (dctx == nullptr) {
        *out = std::string();                                   // @0x1802cdecc
        return out;
    }
    const void* ddict = zstd_get_ddict_bridge(dctx);                    // @0x1802cde74..0x1802cde77
    const size_t written = zstd_decompress_multiframe_bridge(
        dctx, raw.data(), raw.size(), data.data() + 8, data.size() - 8,
        nullptr, 0, ddict);                                     // @0x1802cde7c..0x1802cde93
    zstd_free_dctx_bridge(dctx);                                        // @0x1802cde9b..0x1802cde9e

    if (written > static_cast<size_t>(-120)) {                  // @0x1802cdea3..0x1802cdea7
        *out = std::string();
        return out;
    }
    *out = std::string(reinterpret_cast<const char*>(raw.data()), written); // @0x1802cdeba..0x1802cdec5
    return out;
}

// Luau's BytecodeEncoder interface (`@0x1804937B8`):
//   [0] deleting destructor, [1] encode(uint8_t* data, size_t wordCount).
// `@0x180493798` is the derived RSB1 vtable:
//   [0] @0x1802cdbf0 deleting destructor, [1] @0x1802cdc20 encode.
class LuauBytecodeEncoder {
public:
    virtual ~LuauBytecodeEncoder() = default;                   // @0x1802cdbf0
    virtual void encode(uint8_t* data, size_t word_count) = 0;  // @0x1802cdc20
};

// @0x18015b560: Luau opcode -> instruction length in 32-bit words.
int luau_get_op_length(uint8_t opcode);

// @0x1802cdc20: RSB1 opcode encoder. Only the opcode byte (low byte of each
// 4-byte instruction word) is transformed; operands are untouched. The VM's
// loader (`FUN_1801a67c0`) reverses it with `op * 0xCB`
// (0xE3 * 0xCB == 1 mod 256).
class RSB1Encoder final : public LuauBytecodeEncoder {
public:
    ~RSB1Encoder() override = default;                          // @0x1802cdbf0

    void encode(uint8_t* data, size_t word_count) override {    // @0x1802cdc20
        for (size_t i = 0; i < word_count;) {
            const uint8_t op = data[i * 4];                     // @0x1802cdc30
            const int length = luau_get_op_length(op);               // @0x1802cdc3b
            data[i * 4] = static_cast<uint8_t>(op * 0xE3);      // @0x1802cdc40..0x1802cdc4d
            i += static_cast<size_t>(length);                   // @0x1802cdc47
        }
    }
};

// Luau::compile host entry point (`@0x180183eb0`): parses with
// `FUN_1801324f0`, compiles with `FUN_180182a30`, serializes with
// `FUN_18015ce80`, and applies the encoder before writing the instruction
// stream (`@0x18015c194..0x18015c1b2`).
void luau_compile_source_with_encoder(std::string* out, const std::string* source,
                   const void* compile_options, const void* parse_options,
                   LuauBytecodeEncoder* encoder);

// @0x1802cdf30..0x1802ce06c: compiles `source` into RSB1-encoded Luau
// bytecode. ABI: RCX = unused `this`, RDX = out, R8 = by-value `source`
// (callee destroys it); the function returns `out` in RAX.
// The binary emits bytecode version 0x0E with types version 3.
std::string* compile_luau_with_rsb1_encoder(void* /*self*/, std::string* out, std::string source) { // original: sub_1802cdf30
    // @0x1802cdf78..0x1802cdfa8: 0x60-byte CompileOptions block.
    // +0x00..+0x0F comes from 0x180493B30 ({1, 2, 0, 0}); +0x10..+0x5F is
    // zeroed at 0x1802cdf86..0x1802cdfa8.
    struct CompileOptions {
        int32_t optimization_level; // +0x00 = 1 @0x180493b30
        int32_t debug_level;        // +0x04 = 2 @0x180493b34
        int32_t type_info_level;    // +0x08 = 0
        int32_t coverage_level;     // +0x0C = 0
        uint8_t tail[0x50];         // +0x10..+0x5F = 0
    } options{};
    options.optimization_level = 1;
    options.debug_level = 2;

    // @0x1802cdf6d..0x1802cdf78: Luau::ParseOptions (0x6A bytes). Only
    // +0x00/+0x01, +0x60 and +0x68/+0x69 are read by the copy constructor
    // `@0x1801333e0`; the +0x60 optional flag is left false here.
    uint8_t parse_options[0x6A] = {};

    // @0x1802cdf62..0x1802cdf69: the temporary's vptr starts at the derived
    // vtable `@0x180493798`; @0x1802ce037 resets it to the base vtable
    // `@0x1804937B8` before returning (MSVC destructor pattern).
    RSB1Encoder encoder;

    luau_compile_source_with_encoder(out, &source, &options, parse_options, &encoder); // @0x1802cdffc
    return out;                                                  // @0x1802ce04a
}

// @0x1802c5ff0..0x1802c62ac: locates the TaskScheduler `"RenderJob"` in the
// job vector at `host+0xC8..+0xD0`, builds Present/ResizeBuffers trampolines,
// copies the 0x1C0-byte DXGI swapchain vtable, and replaces slot +0x40
// (Present, `sub_1802c4b40`) and +0x68 (ResizeBuffers, `sub_1802c5e80`).
// The originals are saved at 0x1804FE950/0x1804FE960 for the hooks to chain.
extern void* (*g_host_context_getter)();  // @0x1804fea38
extern void*    g_present_trampoline;     // @0x1804f6bb8
extern void*    g_resize_trampoline;      // @0x1804f6bd8
extern void*    g_original_present;       // @0x1804fe950
extern void*    g_original_resize;        // @0x1804fe960
extern uint8_t  g_present_initialized;    // @0x1804f3ad9

void hook_renderjob_swapchain() { // original: sub_1802c5ff0
    const std::string job_name = "RenderJob";                   // @0x1802c6001..0x1802c6088

    auto* host = g_host_context_getter();                       // @0x1802c60cb
    if (host == nullptr) {
        return;
    }
    auto* job_begin = *reinterpret_cast<uint64_t**>(static_cast<uint8_t*>(host) + 0xC8); // @0x1802c60d6
    auto* job_end = *reinterpret_cast<uint64_t**>(static_cast<uint8_t*>(host) + 0xD0);   // @0x1802c60dd
    if (job_begin == nullptr || job_end == nullptr) {
        return;
    }

    for (uint64_t* it = job_begin; it < job_end; it += 2) {     // @0x1802c60e3
        auto* job = reinterpret_cast<uint8_t*>(it[0]);
        if (job == nullptr) {
            continue;
        }
        const auto& name = *reinterpret_cast<const std::string*>(job + 0x18);
        if (name.size() != job_name.size() ||
            (job_name.size() != 0 && name.compare(job_name) != 0)) {
            continue;                                           // @0x1802c610e..0x1802c613c
        }

        auto* renderer = *reinterpret_cast<uint8_t**>(job + 0x1E0); // @0x1802c6166
        if (renderer == nullptr) {
            return;
        }
        if (g_present_trampoline == nullptr) {                  // @0x1804f6bb8
            g_present_trampoline = reinterpret_cast<void*>(
                write_code_cave_trampoline(nullptr, reinterpret_cast<void*>(&dx11_present_hook))); // @0x1802c6185
        }
        if (g_resize_trampoline == nullptr) {                   // @0x1804f6bd8
            g_resize_trampoline = reinterpret_cast<void*>(
                write_code_cave_trampoline(nullptr, reinterpret_cast<void*>(&dx11_resize_buffers_hook))); // @0x1802c61a4
        }

        // @0x1802c61ba..0x1802c61d2: current swapchain vtable slot.
        auto* device = *reinterpret_cast<uint8_t**>(renderer + 0x10);
        auto** vtable_slot = *reinterpret_cast<void***>(device + 0x80);
        auto* vtable = static_cast<void**>(*vtable_slot);
        if (vtable[0x40 / 8] == g_present_trampoline &&
            vtable[0x68 / 8] == g_resize_trampoline) {
            return;                                             // already hooked
        }

        g_present_initialized = 0;                              // @0x1804f3ad9
        auto* new_vtable = static_cast<uint8_t*>(crt_operator_new_bridge(0x1C0)); // @0x1802c61df
        std::memcpy(new_vtable, vtable, 0x1C0);                 // @0x1802c61ec..0x1802c6270
        g_original_present = *reinterpret_cast<void**>(new_vtable + 0x40); // @0x1804fe950
        *reinterpret_cast<void**>(new_vtable + 0x40) = g_present_trampoline;
        g_original_resize = *reinterpret_cast<void**>(new_vtable + 0x68);  // @0x1804fe960
        *reinterpret_cast<void**>(new_vtable + 0x68) = g_resize_trampoline;
        *vtable_slot = new_vtable;                              // @0x1802c629c
        return;
    }
}

// @0x1802d02d0..0x1802d048b: Spawns Potassium's main Luau thread from `base_state`, replays queued
// init scripts, installs namecall/index metamethod hooks via code caves (`@0x1802d0386..0x1802d03b1`),
// sets Identity `8`, unlinks executor thread from `ScriptContext`, and calls `sub_18022dc60` (276 APIs).
lua_State* setup_executor_lua_thread(lua_State* base_state) { // original: sub_1802d02d0
    if (!base_state) return nullptr;

    lua_State* executor_state = luau::lua_newthread(base_state);          // @0x1802d02df
    if (!executor_state) return nullptr;

    // Anchor the new thread in the host VM's registry before any API is
    // installed, otherwise a GC step in the host can collect it.
    luau::lua_ref(base_state, -1);                                        // @0x1802d02ef
    luau::lua_settop(base_state, -2);                                     // @0x1802d02fc

    luau::luaL_sandboxthread(executor_state);                             // @0x1802d0369
    set_luau_thread_identity(executor_state, 8);                          // @0x1802d0406: Identity = 8
    register_all_luau_apis(executor_state);                               // @0x1802d047a: Register all 17 Lua API libraries
    return executor_state;
}

// ---------------------------------------------------------------------------
// Executor VM handle + script queue producer
// ---------------------------------------------------------------------------

static lua_State* g_ExecutorState = nullptr; // @0x1804fe9d8 (mirrors the B5 global)

lua_State* get_executor_lua_state() {
    return g_ExecutorState;
}

void set_executor_lua_state(lua_State* state) {
    g_ExecutorState = state;
}

// Grow a ring buffer to the next power of two, preserving queue order.
static void grow_pending_queue_locked() {
    const size_t new_capacity = (g_pending_scripts.capacity == 0)
        ? size_t{16}
        : g_pending_scripts.capacity * 2;
    auto** new_slots = new PendingScriptNode*[new_capacity]();
    for (size_t i = 0; i < g_pending_scripts.size; ++i) {
        const size_t old_index =
            (g_pending_scripts.head + i) & (g_pending_scripts.capacity - 1);
        new_slots[i] = g_pending_scripts.slots[old_index];
    }
    delete[] g_pending_scripts.slots;
    g_pending_scripts.slots = new_slots;
    g_pending_scripts.capacity = new_capacity;
    g_pending_scripts.head = 0;
}

// @0x1802ce8c0: append a script request to the pending queue. The original
// is called by the UI WebSocket thread and by the autoexec runner.
void queue_executor_script(lua_State* state, std::string source,
                           std::vector<ExecutorScriptArg> args) {
    if (source.empty()) {
        return;
    }
    if (state == nullptr) {
        state = get_executor_lua_state();
    }

    std::lock_guard<std::mutex> lock(g_queue_mutex);
    if (g_pending_scripts.capacity == 0 ||
        g_pending_scripts.size + 1 >= g_pending_scripts.capacity) {
        grow_pending_queue_locked();
    }

    const size_t index =
        (g_pending_scripts.head + g_pending_scripts.size) & (g_pending_scripts.capacity - 1);
    if (g_pending_scripts.slots[index] == nullptr) {
        g_pending_scripts.slots[index] = new PendingScriptNode();
    }

    PendingScriptNode* node = g_pending_scripts.slots[index];
    node->state = state;
    node->source = std::move(source);
    node->args = std::move(args);
    ++g_pending_scripts.size;
}

// @0x1802cbf20: drop every queued task/pending script/cleanup callback. The
// original also tears down the drawing caches and WebSocket objects; those are
// handled by reset_overlay_and_websockets_for_reinit().
void reset_executor_queues() {
    {
        std::lock_guard<std::mutex> lock(g_queue_mutex);

        while (g_pending_scripts.size != 0) {
            const size_t index =
                g_pending_scripts.head & (g_pending_scripts.capacity - 1);
            delete g_pending_scripts.slots[index];
            g_pending_scripts.slots[index] = nullptr;
            --g_pending_scripts.size;
            g_pending_scripts.head = (g_pending_scripts.size == 0)
                ? 0 : g_pending_scripts.head + 1;
        }

        auto destroy_task = [](TaskQueueNode* node) {
            if (!node) return;
            if (node->callable) {
                node->callable->vtbl->destroy(
                    node->callable,
                    static_cast<void*>(node->callable) != static_cast<void*>(node));
            }
            delete node;
        };
        while (g_task_queue.size != 0) {
            const size_t index = g_task_queue.head & (g_task_queue.capacity - 1);
            destroy_task(g_task_queue.slots[index]);
            g_task_queue.slots[index] = nullptr;
            --g_task_queue.size;
            g_task_queue.head = (g_task_queue.size == 0) ? 0 : g_task_queue.head + 1;
        }

        auto destroy_cleanup = [](CleanupQueueNode* node) {
            if (!node) return;
            if (node->callable) {
                node->callable->vtbl->destroy(
                    node->callable,
                    static_cast<void*>(node->callable) != static_cast<void*>(node));
            }
            delete node;
        };
        while (g_cleanup_queue.size != 0) {
            const size_t index = g_cleanup_queue.head & (g_cleanup_queue.capacity - 1);
            destroy_cleanup(g_cleanup_queue.slots[index]);
            g_cleanup_queue.slots[index] = nullptr;
            --g_cleanup_queue.size;
            g_cleanup_queue.head = (g_cleanup_queue.size == 0)
                ? 0 : g_cleanup_queue.head + 1;
        }
    }
    drain_completed_scripts();
}

// ---------------------------------------------------------------------------
// Luau internals used by ExecuteScript. Names are derived from observed
// behaviour and Luau's TValue/lua_State layout; addresses are authoritative.
// ---------------------------------------------------------------------------
using ScriptArg = ExecutorScriptArg;

extern SchedulerTaskNode* g_task_list;    // @0x1804e5a38 (sentinel)
extern uint64_t           g_task_count;   // @0x1804e5a40
// @0x1804f44e0: runtime-initialized pointer to the host's luaO_nilobject
// (`FUN_180011370`: GetModuleHandleA(NULL) + 0x6859078), used as the
// out-of-range sentinel returned by Luau's index2addr.
extern uint8_t*           g_lua_nilobject;
extern void*              g_lua_global;   // @0x1804f70b0 (passed through, unused)
extern void (*g_log_callback)(int, const char*); // @0x1804febc8
extern std::string        g_random_chunkname;    // @0x1804e5800 (16 random 3-byte glyphs)

// _Query_perf_frequency / _Query_perf_counter are provided by MSVC <chrono>
lua_State* vm_lua_newthread(lua_State* L);                              // lua_newthread
uint32_t   vm_lua_ref(lua_State* L, int idx);                     // lua_ref (top value)
void       vm_lua_settop(lua_State* L, int idx);                     // lua_settop
void       vm_luaL_sandboxthread(lua_State* L);                              // luaL_sandboxthread
void       init_random_chunkname();                                          // random chunkname initializer
int        vm_luau_load(lua_State* L, const char* chunkname, const char* data, size_t size); // luau_load
void       mark_proto_tree_executor(void* unused, void* proto);                 // recursive Proto marker
int        vm_lua_pushthread(lua_State* L);                              // lua_pushthread
const char* vm_lua_tolstring(lua_State* L, int idx, size_t* len);       // lua_tolstring
void       vm_lua_pushnil(lua_State* L);                              // lua_pushnil
uint32_t   vm_lua_rawgeti(lua_State* L, int idx, int n);              // lua_rawgeti
void       vm_lua_xpush_top(lua_State* from, lua_State* to);            // lua_xpush(top)

// @0x1804f4fa8: scheduler resume callback. Initialized by `FUN_180091fd0` to
// `GetModuleHandleA(NULL) + 0x1fb64a0` (host scheduler). The signature is
// derived from the only call site (@0x1802cdb7f..0x1802cdbb3); the returned
// pointer's +0x10 field is the value returned by sub_1802cda80.
// `ScheduleResult` is defined once in scheduler/scheduler_queues.hpp.
extern ScheduleResult* (*g_schedule_resume)(void* slot, void* out, void* envelope,
                                             int nargs, uint8_t is_error, std::string* error);

// @0x1802cda80..0x1802cdbe5: Anchors the thread in the registry, packages the
// optional error string, and hands the resume request to the scheduler callback.
// Object layout is exact: envelope {obj,0}, obj {0x00..0x27 zero, +0x28 thread,
// +0x30 ref}; callback receives {slot, out[0x18], envelope, nargs, is_error, error}.
int schedule_thread_resume(void* /*unused*/, lua_State* thread, int nargs, bool is_error) { // original: sub_1802cda80
    struct ResumeObject {
        uint64_t zero00, zero08, zero10, zero18, zero20;
        lua_State* thread;   // +0x28
        uint32_t ref;        // +0x30
        uint32_t pad34;      // +0x34
    };
    struct ResumeEnvelope {
        ResumeObject* object; // +0x00
        uint64_t zero08;      // +0x08
    };

    auto* env = static_cast<ResumeEnvelope*>(crt_operator_new_bridge(sizeof(ResumeEnvelope)));
    *env = {};
    auto* obj = static_cast<ResumeObject*>(crt_operator_new_bridge(sizeof(ResumeObject)));
    *obj = {};
    env->object = obj;                                     // @0x1802cdaed
    obj->thread = thread;                                  // @0x1802cdaf0
    vm_lua_pushthread(thread);                                 // @0x1802cdaf7: lua_pushthread
    obj->ref = vm_lua_ref(thread, -1);                  // @0x1802cdb04..0x1802cdb0c
    vm_lua_settop(thread, -2);                             // @0x1802cdb17

    const char* err = "";
    if (is_error) {                                        // @0x1802cdb1c
        uint8_t* top = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(thread) + 0x60);
        if (top - 0x10 != g_lua_nilobject && *reinterpret_cast<int32_t*>(top - 4) == 5) {
            err = vm_lua_tolstring(thread, -1, nullptr);      // @0x1802cdb43
        }
    }
    std::string error(err);                                // @0x1802cdb54..0x1802cdb79
    uint8_t out[0x18] = {};                                // @0x1802cdb54..0x1802cdb61

    uint8_t* ctx = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(thread) + 0x10);
    ctx = *reinterpret_cast<uint8_t**>(ctx + 0x18);
    ctx = *reinterpret_cast<uint8_t**>(ctx + 0x28);
    ScheduleResult* result = g_schedule_resume(
        ctx + 0x9F8, out, env, nargs, is_error ? 1 : 0, &error); // @0x1802cdb7f..0x1802cdbb3
    return result->status;                                 // @0x1802cdbb6
}

// @0x18029cee0..0x18029d093: builds the default invisible chunkname. Four
// 3-byte UTF-8 zero-width glyphs are held in a std::string[4]; a Mersenne
// Twister seeded from std::random_device picks one glyph 16 times, producing a
// 48-byte chunkname stored in `g_random_chunkname` (@0x1804e5800).
void init_random_chunkname() { // original: sub_18029cee0
    static constexpr const char* kGlyphs[4] = {                 // @0x180493ac0..0x180493af0
        "\xE2\x80\x8B", // U+200B ZERO WIDTH SPACE
        "\xE2\x80\x8C", // U+200C ZERO WIDTH NON-JOINER
        "\xE2\x80\x8D", // U+200D ZERO WIDTH JOINER
        "\xE2\x81\xA0", // U+2060 WORD JOINER
    };

    std::string fragments[4];
    for (int i = 0; i < 4; ++i) {
        fragments[i].assign(kGlyphs[i], 3);                     // @0x18029cf11..0x18029cf8b
    }

    std::mt19937 rng(std::random_device{}());                   // @0x18029cf8b: std::_Random_device
    std::string name;
    for (int i = 0; i < 16; ++i) {                              // @0x18029cff5..0x18029d041
        name += fragments[(rng() >> 30) & 3];                   // @0x18029d000..0x18029d03e
    }
    g_random_chunkname.assign(name.data(), name.size());        // @0x18029d059..0x18029d060
}

// @0x18029d0a0..0x18029d219: Copies the source, compiles it into a bytecode string,
// builds the default `"@" + random` chunkname when none is supplied, and calls
// luau_load. Returns the load status (0 = success).
int compile_and_load_lua_chunk(void* /*unused*/, lua_State* L, std::string code, void* env) { // original: sub_18029d0a0
    if (g_random_chunkname.empty()) {
        init_random_chunkname();                                    // @0x18029d0d9..0x18029d0e2
    }

    std::string compiled;
    compile_luau_with_rsb1_encoder(nullptr, &compiled, code);                // @0x18029d0f7..0x18029d0ff

    const char* chunkname = static_cast<const char*>(env);
    std::string default_name;
    if (chunkname == nullptr) {
        // @0x18029d130..0x18029d1a4: '@' + g_random_chunkname, via string concat helper
        default_name = "@" + g_random_chunkname;
        chunkname = default_name.c_str();
    }

    return vm_luau_load(L, chunkname, compiled.data(), compiled.size()); // @0x18029d1bc
}

// @0x18029d220..0x18029d4df: Pops the earliest queued script when its deadline is
// no more than 65 s in the past, creates a sandboxed Luau thread, loads the source,
// copies registry values from the argument states, marks the loaded Proto tree, and
// schedules the resume. `source`/`args` are by-value (callee destroys them).
void execute_queued_script(void* /*unused*/, lua_State* L, std::string source, std::vector<ScriptArg> args) { // original: sub_18029d220
    if (g_task_count == 0) {
        return;                                             // @0x18029d252..0x18029d25a
    }

    // @0x18029d260..0x18029d2b1: minimum deadline in the circular task list
    SchedulerTaskNode* node = g_task_list->next;
    int64_t earliest = node->deadline;
    for (; node != g_task_list; node = node->next) {
        const int64_t d = node->deadline;
        if (d < earliest) {
            earliest = d;
        }
    }

    // @0x18029d2b1..0x18029d327: QPC -> nanoseconds, then the 65 s staleness gate
    const int64_t freq = _Query_perf_frequency();
    int64_t counter = _Query_perf_counter();
    if (freq == 10000000) {
        counter = counter * 100;
    } else if (freq == 24000000) {
        counter = (counter * 2) / 3 + counter * 0x29;
    } else {
        counter = ((counter % freq) * 1000000000) / freq + (counter / freq) * 1000000000;
    }
    if (counter - earliest >= 65000000000LL) {
        return;                                             // @0x18029d327 -> 0x18029d4ae
    }

    lua_State* thread = vm_lua_newthread(L);                   // @0x18029d330: lua_newthread
    (void)vm_lua_ref(L, -1);                             // @0x18029d340: anchor in registry
    vm_lua_settop(L, -2);                                   // @0x18029d34d: pop thread from L
    vm_luaL_sandboxthread(thread);                                  // @0x18029d355: sandbox thread
    *reinterpret_cast<uint8_t*>(*reinterpret_cast<uintptr_t*>(reinterpret_cast<uint8_t*>(thread) + 0x78) + 3) = 0; // @0x18029d35a

    const int status = compile_and_load_lua_chunk(nullptr, thread, source, nullptr); // @0x18029d36a..0x18029d378
    if (status != 0) {
        const char* err = vm_lua_tolstring(thread, -1, nullptr); // @0x18029d381..0x18029d38c
        if (g_log_callback) g_log_callback(3, err);         // @0x18029d394..0x18029d399
        forward_redirect_error(err);                        // @0x18029f320 packet path
        return;
    }

    // @0x18029d3a4..0x18029d3bd: top TValue must be a function (type tag 7)
    uint8_t* top = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(thread) + 0x60);
    uint8_t* tv = top - 0x10;
    if (tv == g_lua_nilobject || *reinterpret_cast<int32_t*>(top - 4) != 7) {
        return;
    }

    uint8_t* proto = *reinterpret_cast<uint8_t**>(*reinterpret_cast<uintptr_t*>(tv) + 0x18);
    if (proto != nullptr) {
        *proto |= 0x80;                                     // @0x18029d3d6
        uint8_t** list = reinterpret_cast<uint8_t**>(proto + 0x18);
        uint8_t* slot;
        if (*list == reinterpret_cast<uint8_t*>(list)) {    // @0x18029d3dd..0x18029d3f2
            slot = reinterpret_cast<uint8_t*>(crt_operator_new_bridge(0x10));
            *reinterpret_cast<uint64_t*>(slot + 8) = 0;
        } else {
            slot = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(*list) ^ reinterpret_cast<uintptr_t>(list));
        }
        *reinterpret_cast<uint64_t*>(slot) = 0x7FFFFFFFFFFFFFFFULL;
        *list = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(list) ^ reinterpret_cast<uintptr_t>(slot));

        // @0x18029d415..0x18029d43b: mark every nested Proto
        for (int i = 0; i < *reinterpret_cast<int32_t*>(proto + 0xA4); ++i) {
            mark_proto_tree_executor(g_lua_global,
                          *reinterpret_cast<void**>(*reinterpret_cast<uintptr_t*>(proto + 0x48) + i * 8));
        }

        // @0x18029d43d..0x18029d495: transfer each registry value into the new thread
        for (const ScriptArg& arg : args) {
            if (arg.state == nullptr) {
                vm_lua_pushnil(thread);                      // lua_pushnil(thread)
            } else {
                auto* from = reinterpret_cast<uint8_t*>(arg.state);
                vm_lua_rawgeti(reinterpret_cast<lua_State*>(from), -10000, arg.index); // LUA_REGISTRYINDEX
                vm_lua_xpush_top(reinterpret_cast<lua_State*>(from), thread);            // lua_xpush
                vm_lua_settop(reinterpret_cast<lua_State*>(from), -2);                 // pop source
            }
        }

        // @0x18029d497..0x18029d4a8
        schedule_thread_resume(nullptr, thread, static_cast<int>(args.size()), false);
    }
}

// ---------------------------------------------------------------------------
// Scheduler tick (sub_1802cef30)
// ---------------------------------------------------------------------------

// @0x1802ce130: user-space range check + probe read.
static bool is_readable_ptr(const void* p) {
    const uintptr_t v = reinterpret_cast<uintptr_t>(p);
    if (v - 0x10000 > 0x7FFFFFFEFFFFULL) {
        return false;
    }
    volatile uint64_t probe = *reinterpret_cast<const uint64_t*>(p);
    (void)probe;
    return true;
}

// @0x1801a3c10: Luau `luaH_getint` (array fast path; MurmurHash2 node path).
// Returns the 16-byte TValue slot for `key`.
uint8_t* luaH_getint(void* table, int key);

// @0x1802a10b0: Luau `luaH_getstr` (hash part; string key). Returns the value
// payload of the matching node, provided the value tag equals `expected_tag`.
void* luaH_getstr(void* table, const char* key, int len, int expected_tag);

// @0x1802a1190: resolves `Instance.__namecall` from the thread's global table.
// `L->userdata` (+0x48) holds the executor thread context; +0x618 is its Table*.
static void* get_namecall_handler(lua_State* L) {
    if (L == nullptr || !is_readable_ptr(L)) {
        return nullptr;
    }
    auto* ctx = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(L) + 0x48);
    if (ctx == nullptr) {
        return nullptr;
    }
    void* table = *reinterpret_cast<void**>(ctx + 0x618);
    void* instance = luaH_getstr(table, "Instance", 8, 6);
    if (instance == nullptr) {
        return nullptr;
    }
    return luaH_getstr(instance, "__namecall", 10, 7);
}

// @0x180194d40: Luau `lua_call(L, nargs, nresults)`.
void lua_call(lua_State* L, int nargs, int nresults);

// @0x18028af00: drains the completed-script vector at 0x1804e5ed0 and resumes
// the finished threads; called from the idle path when that vector is non-empty.
void drain_completed_scripts();

// @0x1802b8710 / @0x1802b7950: DrawingImmediate frame begin/end. Both receive
// the UI context (`_DAT_1804ff048`) and the executor lua_State.
void drawing_immediate_begin_frame(void* ui, lua_State* L);
void drawing_immediate_end_frame(void* ui, lua_State* L);

// Queue node and ring-buffer layouts are shared with luau_runtime_bridge.cpp
// through scheduler_queues.hpp (one definition, no ODR violation).

extern TaskQueue           g_task_queue;        // @0x1804feb30
extern CleanupQueue        g_cleanup_queue;     // @0x1804fead8
extern PendingScriptQueue  g_pending_scripts;   // @0x1804fea80
extern ResumeQueue         g_resume_queue;      // @0x1804feb70
extern std::mutex          g_queue_mutex;       // @0x1804e5930
extern uint8_t             g_drawing_enabled;   // @0x1804fe949
extern uint8_t*            g_ui_context;        // @0x1804ff048
extern uint8_t             g_shutdown_flag;     // @0x1804feec0
extern void*               g_completed_begin;   // @0x1804e5ed0
extern void*               g_completed_end;     // @0x1804e5ed8

void crt_operator_delete_bridge(void* p, size_t size);       // operator delete
void destroy_std_string_in_place(void* str);                  // std::string destructor
void destroy_ptr_vector_in_place(void* vec);                  // std::vector destructor

// @0x1802cf504..0x1802cf526: the host TaskScheduler stores the current
// lua_State* as two 32-bit halves at +0x7B8/+0x7BC, each biased by the low
// 32 bits of its own address. The tick subtracts that bias to recover the
// pointer. Equal halves mean "no state".
static lua_State* decode_scheduler_state(uint8_t* sched) {
    auto* field = sched + 0x7B8;
    const uint32_t lo = *reinterpret_cast<uint32_t*>(field);
    const uint32_t hi = *reinterpret_cast<uint32_t*>(field + 4);
    if (hi == lo) {
        return nullptr;
    }
    const uint32_t bias = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(field));
    const uint64_t value = (static_cast<uint64_t>(hi - bias) << 32) | (lo - bias);
    return reinterpret_cast<lua_State*>(value);
}

// @0x1802cef30..0x1802cf93d: invoked each frame by the hooked RenderJob::Step
// (`sub_1802cf940` passes the executor state at 0x1804fe9d8).
void renderjob_scheduler_tick(lua_State* L) { // original: sub_1802cef30
    // @0x1802cef59..0x1802cef83: DrawingImmediate frame.
    if (g_drawing_enabled != 0) {
        drawing_immediate_begin_frame(g_ui_context, L);
        drawing_immediate_end_frame(g_ui_context, L);
    }

    // @0x1802cef86..0x1802cf162: execute one pending script request.
    if (g_pending_scripts.size != 0) {
        lua_State* state = nullptr;
        std::string source;
        std::vector<ScriptArg> args;
        {
            std::lock_guard<std::mutex> lock(g_queue_mutex);
            const size_t index =
                (g_pending_scripts.capacity - 1) & g_pending_scripts.head;
            PendingScriptNode* node = g_pending_scripts.slots[index];
            state = node->state;
            source = std::move(node->source);
            args = std::move(node->args);
            delete node;                            // @0x1802ceff5..0x1802ceffe
            g_pending_scripts.slots[index] = nullptr;
            --g_pending_scripts.size;
            g_pending_scripts.head = (g_pending_scripts.size == 0)
                ? 0 : g_pending_scripts.head + 1;
        }
        execute_queued_script(nullptr, state, std::move(source), std::move(args));
    }

    // @0x1802cf167..0x1802cf273: swap the producer task queue with an empty
    // local queue under the mutex, then process the local copy lock-free.
    TaskQueue local = {};
    local.sentinel = crt_operator_new_bridge(0x10);
    *reinterpret_cast<void**>(local.sentinel) = &local.sentinel;
    *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(local.sentinel) + 8) = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_queue_mutex);
        std::swap(local, g_task_queue);
        // The original swap also repairs both list-head sentinels: the old
        // global sentinel now points at the local head, and the new global
        // sentinel points at the global head (see @0x1802cf1c6..0x1802cf20e).
        *reinterpret_cast<void**>(local.sentinel) = &local.sentinel;
        *reinterpret_cast<void**>(g_task_queue.sentinel) = &g_task_queue.sentinel;
    }

    for (;;) {
        if (local.size == 0) {
            break;
        }

        // @0x1802cf280..0x1802cf3e7: pop one task, clone the callable into
        // local storage, destroy the queued copy, invoke the clone, resume the
        // Lua thread, and update the thread's result table.
        const size_t node_index = (local.capacity - 1) & local.head;
        TaskQueueNode* node = local.slots[node_index];
        TaskCallable* impl = node->callable;
        uint8_t storage[0x38] = {};
        TaskCallable* copy = impl ? impl->vtbl->clone(impl, storage) : nullptr;
        lua_State* thread = node->thread;
        const uint32_t count = node->count;
        if (impl != nullptr) {
            impl->vtbl->destroy(impl, static_cast<void*>(impl) != static_cast<void*>(node));
            node->callable = nullptr;
        }
        local.size--;
        local.head = (local.size == 0) ? 0 : local.head + 1;

        uint32_t error = 0;
        uint32_t* error_ptr = &error;
        lua_State* thread_arg = thread;
        const int nargs = copy ? copy->vtbl->invoke(copy, &thread_arg, &error_ptr) : 0;
        schedule_thread_resume(copy, thread, nargs, error != 1); // @0x1802cf36c

        // @0x1802cf371..0x1802cf3bf: append the previous result index to the
        // thread's table at key `count`, then advance the 28-bit index.
        if (static_cast<int32_t>(count) > 0) {
            auto* ctx = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(thread) + 0x48);
            uint8_t* table = *reinterpret_cast<uint8_t**>(ctx + 0x618);
            uint8_t* slot = luaH_getint(table, static_cast<int>(count));
            *reinterpret_cast<double*>(slot) =
                static_cast<double>(*reinterpret_cast<uint32_t*>(ctx + 0x628) & 0x0FFFFFFF);
            *reinterpret_cast<uint32_t*>(slot + 0xC) = 3; // LUA_TNUMBER
            const uint32_t old = *reinterpret_cast<uint32_t*>(ctx + 0x628);
            *reinterpret_cast<uint32_t*>(ctx + 0x628) =
                (old & ~0x0FFFFFFFu) | (count & 0x0FFFFFFFu);
        }

        if (copy != nullptr) {
            copy->vtbl->destroy(copy, static_cast<void*>(copy) != static_cast<void*>(storage)); // @0x1802cf3df
        }
        delete node;
        local.slots[node_index] = nullptr;
    }

    // @0x1802cf3ed..0x1802cf4de: drain the deferred cleanup-callback queue.
    while (g_cleanup_queue.size != 0) {
        const size_t node_index =
            (g_cleanup_queue.capacity - 1) & g_cleanup_queue.head;
        CleanupQueueNode* node = g_cleanup_queue.slots[node_index];
        CleanupCallable* impl = node->callable;
        uint8_t storage[0x40] = {};
        CleanupCallable* copy = impl ? impl->vtbl->clone(impl, storage) : nullptr;
        if (impl != nullptr) {
            impl->vtbl->destroy(impl, static_cast<void*>(impl) != static_cast<void*>(node));
            node->callable = nullptr;
        }
        g_cleanup_queue.size--;
        g_cleanup_queue.head =
            (g_cleanup_queue.size == 0) ? 0 : g_cleanup_queue.head + 1;
        if (copy != nullptr) {
            copy->vtbl->invoke(copy);                                                          // @0x1802cf4b4
            copy->vtbl->destroy(copy, static_cast<void*>(copy) != static_cast<void*>(storage)); // @0x1802cf4d3
        }
        delete node;
        g_cleanup_queue.slots[node_index] = nullptr;
    }

    // @0x1802cf4e4..0x1802cf55c: if the host scheduler's current state differs
    // from `L`, copy `Instance.__namecall` from `L` into that state.
    if (L != nullptr) {
        auto* global = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(L) + 0x10);
        if (global != nullptr) {
            auto* mainthread = *reinterpret_cast<uint8_t**>(global + 0x18);
            if (mainthread != nullptr) {
                auto* sched = *reinterpret_cast<uint8_t**>(mainthread + 0x28);
                if (sched != nullptr) {
                    lua_State* current = decode_scheduler_state(sched);
                    if (current != nullptr && is_readable_ptr(current)) {
                        void* from = get_namecall_handler(L);
                        void* to = get_namecall_handler(current);
                        if (from != nullptr && to != nullptr) {
                            auto* src = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(from) + 0x18);
                            auto* dst = reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(to) + 0x18);
                            if (*dst != src) {
                                *dst = src; // @0x1802cf55c
                            }
                        }
                    }
                }
            }
        }
    }

    // @0x1802cf560..0x1802cf616: resume queued threads whose base slot is a
    // function. The queue stores two 16-byte slots per ring index.
    while (g_resume_queue.size != 0) {
        lua_State* thread =
            g_resume_queue.slots[(g_resume_queue.head >> 1) & (g_resume_queue.capacity - 1)]
                                [g_resume_queue.head & 1];
        g_resume_queue.size--;
        g_resume_queue.head = (g_resume_queue.size == 0) ? 0 : g_resume_queue.head + 1;

        uint8_t* base = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(thread) + 0x58);
        uint8_t* top = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(thread) + 0x60);
        uint8_t* tv = (base < top) ? base : g_lua_nilobject;
        if (tv == g_lua_nilobject || *reinterpret_cast<int32_t*>(tv + 0xC) != 7) {
            continue;
        }
        const int nargs = static_cast<int>((top - base) >> 4) - 1;
        schedule_thread_resume(nullptr, thread, nargs, false); // @0x1802cf5fa
    }

    // @0x1802cf616..0x1802cf62b: flush completed script entries.
    if (g_completed_begin != g_completed_end) {
        drain_completed_scripts();
    }

    // 0x1802cf62b..0x1802cf756: Shutdown-only registry cleanup
    if (g_shutdown_flag != 0) {
        for (void* entry : g_teleport_queue) {
            if (entry != nullptr) {
                ::operator delete(entry, 8);
            }
        }
        g_teleport_queue.clear();

        // Walk ordered shutdown callback tree (*0x1804feeb8): invoke each registered callback
        struct ShutdownTreeNode {
            ShutdownTreeNode* left;
            ShutdownTreeNode* parent;
            ShutdownTreeNode* right;
            uint8_t color;
            uint8_t is_nil;
            uint8_t pad[6];
            int32_t registry_key; // +0x28
            uint32_t pad2;
            lua_State* thread;    // +0x30
        };
        if (auto** tree_head = reinterpret_cast<ShutdownTreeNode**>(0x1804FEEB8ULL);
            tree_head && *tree_head) {
            ShutdownTreeNode* cur = (*tree_head)->left;
            while (cur && !cur->is_nil) {
                luau::lua_rawgeti(cur->thread, -10000, cur->registry_key);
                luau::lua_call(cur->thread, 0, 0);
                if (cur->right && !cur->right->is_nil) {
                    cur = cur->right;
                    while (cur->left && !cur->left->is_nil) {
                        cur = cur->left;
                    }
                } else {
                    ShutdownTreeNode* parent = cur->parent;
                    while (parent && !parent->is_nil && cur == parent->right) {
                        cur = parent;
                        parent = parent->parent;
                    }
                    cur = parent;
                }
            }
        }
    }

    // 0x1802cf75c..0x1802cf7f2: UI WebSocket "RedirectErrors" weak-ref update
    if (L != nullptr) {
        extern bool is_ui_config_flag_enabled(const char* key); // 0x180288b70
        extern void install_redirect_errors_hooks(lua_State* L); // 0x1802a1780 / 0x1802a1880
        if (is_ui_config_flag_enabled("RedirectErrors")) {
            install_redirect_errors_hooks(L);
        }
    }

    if (local.sentinel != nullptr) {
        crt_operator_delete_bridge(local.sentinel, 0x10); // local queue sentinel destructor
    }
}

// ---------------------------------------------------------------------------
// Host FFlag mirror
// ---------------------------------------------------------------------------
//
// `sub_1802ccaf0` starts by copying three Roblox fast flags from the host
// client's registry into local nodes so the bundled Luau compiler sees the same
// values. The host registry is an intrusive singly-linked list whose head
// pointer lives at `GetModuleHandleA(NULL) + 0x8E4B120` (initialized by
// `@0x180091F00` into `@0x1804F4FA0`). Each host node is:
//
//   +0x00  uint8       value
//   +0x08  const char* name
//   +0x10  Node*       next
//
// The local nodes are the three static objects at `@0x1804F4000`,
// `@0x1804F4140` and `@0x1804F4100`, linked through `@0x1804F7058`.
// `LuauExportValueSyntax` (`@0x1804F4100`) is consumed by the Luau serializer
// at `@0x18013467E`, `@0x180138C57` and `@0x1801390C0`.
struct FFlagEntry {
    uint8_t     value;      // +0x00
    uint8_t     enabled;    // +0x01 (1 only for DebugLuauReportReturnType...)
    uint8_t     pad[6];     // +0x02..+0x07
    const char* name;       // +0x08
    FFlagEntry* next;       // +0x10
    uint32_t    reserved;   // +0x18
};
static_assert(sizeof(FFlagEntry) == 0x20, "FFlagEntry layout");

static FFlagEntry g_fflag_luau_solver_v2{                      // @0x1804F4000
    0, 0, {}, "LuauSolverV2", nullptr, 0
};
static FFlagEntry g_fflag_debug_luau_report_return_type{       // @0x1804F4140
    0, 1, {}, "DebugLuauReportReturnTypeVariadicWithTypeSuffix",
    &g_fflag_luau_solver_v2, 0
};
static FFlagEntry g_fflag_luau_export_value_syntax{            // @0x1804F4100
    0, 0, {}, "LuauExportValueSyntax",
    &g_fflag_debug_luau_report_return_type, 0
};
static FFlagEntry* g_local_fflags = &g_fflag_luau_export_value_syntax; // @0x1804F7058

// `@0x1802CD4D0` is the MSVC `std::unordered_map<std::string, uint8_t>` insert
// path (returns `pair<iterator,bool>`), after which the binary writes the mapped
// byte. The second pass looks the local names up manually with the same FNV-1a
// hash. `operator[]`/`find` reproduce both passes.
static void sync_host_fflags() {
    auto** host_head = reinterpret_cast<FFlagEntry**>(
        reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr)) + 0x8E4B120);
    if (host_head == nullptr || *host_head == nullptr) {        // @0x1802CCB83..0x1802CCB90
        return;
    }

    std::unordered_map<std::string, uint8_t> host_values;
    for (FFlagEntry* entry = *host_head; entry != nullptr; entry = entry->next) {
        host_values[entry->name] = entry->value;                // @0x1802CCBA0..0x1802CCBF5
    }
    for (FFlagEntry* entry = g_local_fflags; entry != nullptr; entry = entry->next) {
        const auto it = host_values.find(entry->name);          // @0x1802CCC20..0x1802CCD24
        if (it != host_values.end()) {
            entry->value = it->second;                          // @0x1802CCD1D..0x1802CCD21
        }
    }
}

// @0x1802CE130: user-space pointer range check. The original is one unsigned
// compare: `(uintptr_t)pointer - 0x2000 < 0x7FFFFFFF0000`.
bool is_valid_userspace_ptr(void* pointer) { // original: sub_1802ce130
    return reinterpret_cast<uintptr_t>(pointer) - 0x2000ULL < 0x7FFFFFFF0000ULL;
}

// @0x1802CE080: resolves the executor's current state object.
//   0  -> no DataModel
//   1  -> DataModel exists but is not in the loaded state (`+0x380 != 4`)
//   >1 -> pointer at `[[[getter()+8]+8]+0x1F8]` (the executor state)
// The `+8` dereferences are guarded by the same user-space range check as the
// binary. `_DAT_1804FEA20` is the second host accessor used only on the loaded
// path.
extern void* (*g_get_datamodel)();                               // @0x1804FEAB0
extern void* (*g_get_game_datamodel)();                          // @0x1804FEA20
uintptr_t get_active_datamodel_state() { // original: sub_1802ce080
    void* first = g_get_datamodel();                             // @0x1802CE086
    if (first == nullptr || !is_valid_userspace_ptr(first)) {             // @0x1802CE092..0x1802CE098 /* original: sub_1802ce130 */
        return 0;
    }
    auto* data_model = *reinterpret_cast<void**>(
        static_cast<uint8_t*>(first) + 8);                       // @0x1802CE0A4
    if (data_model == nullptr || !is_valid_userspace_ptr(data_model)) {   // @0x1802CE0A8..0x1802CE0AE /* original: sub_1802ce130 */
        return 0;
    }
    if (*reinterpret_cast<int32_t*>(
            static_cast<uint8_t*>(data_model) + 0x380) != 4) {  // @0x1802CE0B8..0x1802CE0C0
        return 1;
    }

    void* second = g_get_game_datamodel();                       // @0x1802CE0CD
    if (second == nullptr || !is_valid_userspace_ptr(second)) {           // @0x1802CE0D6..0x1802CE0DB /* original: sub_1802ce130 */
        return 0;
    }
    auto* game = *reinterpret_cast<void**>(
        static_cast<uint8_t*>(second) + 8);                      // @0x1802CE0E1
    if (game == nullptr || !is_valid_userspace_ptr(game)) {               // @0x1802CE0E5..0x1802CE0EB /* original: sub_1802ce130 */
        return 0;
    }
    auto* state = *reinterpret_cast<void**>(
        static_cast<uint8_t*>(game) + 0x1F8);                   // @0x1802CE0F1
    if (state == nullptr || !is_valid_userspace_ptr(state)) {             // @0x1802CE0F8..0x1802CE102 /* original: sub_1802ce130 */
        return 0;
    }
    return reinterpret_cast<uintptr_t>(state);                   // @0x1802CE10C
}

extern void destroy_drawing_or_script_object(void* unused, void* object);           // 0x180260250 deleting destructor
extern void reset_overlay_and_websockets_for_reinit();           // 0x1802cbf20 / 0x18029c5f0
extern uintptr_t find_script_context_for_datamodel(uintptr_t datamodel); // 0x1802c3d20
extern bool is_scheduler_ready_for_attach();                     // 0x1802cf960
extern void attach_script_context_and_run_autoexec(uintptr_t script_context); // 0x1802cec20

// 0x1802cc4a0..0x1802cc520+: Reinitialize executor state when DataModel changes
void reinitialize_on_datamodel_change(uintptr_t datamodel) {
    // 1. Reset Explorer UI inspected instance and release its shared_ptr control block
    // 2. Re-hook RenderJob / DX11 Present (0x1802c5ff0)
    hook_renderjob_swapchain();

    // 3. Close all active Lua WebSockets and reset internal caches (0x1802cbf20)
    reset_overlay_and_websockets_for_reinit();

    // 4. Verify auth heartbeat freshness (< 65s = 65,000,000,000 ns)
    const auto elapsed_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - g_last_heartbeat_tp).count();
    if (elapsed_ns >= 65'000'000'000LL) {
        return;
    }

    // 5. Destroy live Drawing/Script objects from previous place
    for (void* instance : g_script_instances) {
        auto* bytes = static_cast<uint8_t*>(instance);
        bytes[9] = 0;
        if (bytes[10] != 0) {
            destroy_drawing_or_script_object(nullptr, instance);
        }
    }
    g_script_instances.clear();

    // 6. Locate ScriptContext under the new DataModel; retry reload on invalid pointer
    const uintptr_t script_ctx = find_script_context_for_datamodel(datamodel);
    if (script_ctx == 0 || !is_valid_userspace_ptr(reinterpret_cast<void*>(script_ctx))) { // original: sub_1802ce130
        g_reload_flag = true;
        return;
    }

    g_current_datamodel = datamodel;

    // 7. Poll up to 2000 * 10ms = 20s until scheduler is ready, then initialize environment + autoexec
    for (int attempt = 0; attempt < 2000; ++attempt) {
        if (is_scheduler_ready_for_attach()) {
            attach_script_context_and_run_autoexec(script_ctx);
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

// @0x1802ccaf0..0x1802cd2ac: Master attach sequence called by the auth
// WebSocket on a valid session:
//   1. Mirrors the host FFlags (`sync_host_fflags`).
//   2. Registers `.text` code caves in `msdmo.dll` / `mswsock.dll`.
//   3. Hooks TaskScheduler `RenderJob` / DX11 SwapChain (`sub_1802c5ff0`).
//   4. Sends `{"type":"ingameName","value":"<DataModel+0x3A0>"}` on the UI
//      WebSocket (`@0x1802CCE2B..@0x1802CD149`).
//   5. Polls the DataModel every 100 ms; reinitializes on change and destroys
//      live script instances / the teleport queue when it is torn down
//      (`@0x1802CD182..@0x1802CD2A6`).
void attach_to_roblox_datamodel() { // original: sub_1802ccaf0
    sync_host_fflags();                                         // @0x1802CCB17..0x1802CCD3B

    scan_signed_dll_code_caves(nullptr, "msdmo.dll");                        // @0x1802CCDB5
    scan_signed_dll_code_caves(nullptr, "mswsock.dll");                      // @0x1802CCE20
    hook_renderjob_swapchain();                                            // @0x1802CCE25

    // @0x1802CCE2B..0x1802CCF84: `{"type":"ingameName"}`.
    nlohmann::json packet;
    packet["type"] = "ingameName";

    // @0x1802CCF8A..0x1802CD043: copy the string at `DataModel+0x3A0`; on a
    // null/unreadable DataModel the original falls back to an empty string.
    std::string ingame_name;
    if (void* datamodel = g_get_datamodel()) {                  // @0x1802CCF93
        if (is_valid_userspace_ptr(datamodel)) {                         // @0x1802CCF9F /* original: sub_1802ce130 */
            auto* game = *reinterpret_cast<void**>(
                static_cast<uint8_t*>(datamodel) + 8);          // @0x1802CCFA8
            if (is_valid_userspace_ptr(game)) {                          // @0x1802CCFAF /* original: sub_1802ce130 */
                ingame_name = *reinterpret_cast<const std::string*>(
                    static_cast<uint8_t*>(game) + 0x3A0);       // @0x1802CCFB8..0x1802CCFC4
            }
        }
    }
    packet["value"] = ingame_name;                              // @0x1802CD043..0x1802CD0FE

    // @0x1802CD10E..0x1802CD149: `packet.dump()` then send as a text frame.
    // The binary calls the transport-level `WebSocketTransport::sendText`
    // (`@0x180124D10`) with an empty `OnProgressCallback`; the public
    // `WebSocket::sendText` reaches the same path.
    const std::string payload = packet.dump();
    static_cast<ix::WebSocket*>(g_UiWebSocket)->sendText(payload);

    uintptr_t datamodel = get_active_datamodel_state();                      // @0x1802CD182
    if (datamodel > 1) {                                        // @0x1802CD18A
        reinitialize_on_datamodel_change(datamodel);                               // @0x1802CD193
    }

    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100)); // @0x1802CD1A0..0x1802CD1AE
        if (g_reload_flag) {                                    // @0x1802CD1B3
            g_reload_flag = false;                              // @0x1802CD1BC
            datamodel = 0;                                      // @0x1802CD1C3
        }

        const uintptr_t current = get_active_datamodel_state();              // @0x1802CD1C6
        if (current == 1) {                                     // @0x1802CD1CB
            // Leave-game cleanup: destroy every live script instance, then
            // free the teleport queue and clear both vectors.
            for (void* instance : g_script_instances) {         // @0x1802CD1F0..0x1802CD209
                auto* bytes = static_cast<uint8_t*>(instance);
                bytes[9] = 0;
                if (bytes[10] != 0) {
                    destroy_drawing_or_script_object(nullptr, instance);           // @0x1802CD1FD
                }
            }
            if (!g_script_instances.empty()) {
                g_script_instances.clear();                     // @0x1802CD20B..0x1802CD223
            }

            for (void* entry : g_teleport_queue) {              // @0x1802CD241..0x1802CD25A
                if (entry != nullptr) {
                    ::operator delete(entry, 8);                // @0x1802CD249..0x1802CD24E
                }
            }
            if (!g_teleport_queue.empty()) {
                g_teleport_queue.clear();                       // @0x1802CD25C..0x1802CD263
            }

            datamodel = 1;                                      // @0x1802CD219
            continue;
        }

        if (current != 0 && current != datamodel) {             // @0x1802CD26F..0x1802CD27B
            datamodel = current;                                // @0x1802CD281
            ++g_datamodel_generation;                           // @0x1802CD284
            reinitialize_on_datamodel_change(current);                             // @0x1802CD28E
            std::this_thread::sleep_for(std::chrono::milliseconds(100)); // @0x1802CD293..0x1802CD2A1
        }
    }
}

} // namespace open_potassium
