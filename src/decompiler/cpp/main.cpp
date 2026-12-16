/*
 * [OpenPotassium] Reconstructed 1:1 from B2 Stage-2 (`Potassium_stage2/stage2_Decompiler.exe.gz`)
 * Source SHA-256 : eb9cdc2394b3a807de2edb19d7dc1b8115227e4bc5686a93cd9f712de5b4952f
 * ImageBase      : 0x140000000 | EntryPoint: 0x1401e2570 -> main @0x1401bbe80
 * Origin VA      : @0x1401bbe80..0x1401bc1fb (`main`, `handle_decompile_post`)
 * Third-party VA : @0x1401bbdc0..0x1401bbe79 (compiler-generated destructor for `httplib::Server`
 *                  internal `std::basic_streambuf<char>` / `std::basic_ostream<char>` and four
 *                  `std::function` slots — third-party/STL cleanup, not first-party code)
 * Confidence     : HIGH (instruction-by-instruction match against x64 disassembly)
 */

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "httplib.h"

extern "C" {
    // @0x140009700 (original: sub_140009700):
    // `mov ecx, 0xf; xor edx, edx; jmp 0x1401e0090` (`mi_option_set(15, 0)`)
    void init_mimalloc_options();

    // @0x140008b30..0x140009226 (original: sub_140008b30):
    // Rust FFI export in `crates/luau-lifter/src/lib.rs`.
    // Runs Luau bytecode decompilation synchronously on the lazy Rayon thread pool,
    // escapes embedded NUL bytes (`0x305c` -> "\0" @0x140008f0d), and returns a
    // heap-allocated CString (`char*`).
    char* decompile_luau_bytecode(const uint8_t* bytecode_ptr,
                                  size_t bytecode_len,
                                  uint8_t bytecode_encode_key);

    // @0x1400095d0..0x140009603 (original: sub_1400095d0):
    // Reclaims a heap CString returned by `decompile_luau_bytecode`.
    void free_decompiled_string(char* cstr_ptr);
}

// @0x14021c330: literal bind address in .rdata
static constexpr const char* kBindAddress = "127.0.0.1";

// @0x1401b790f: port 56535 (0xDCD7) bound inside httplib::Server::bind_to_port_internal (@0x1401b77e0)
static constexpr int kBindPort = 56535;

// @0x1401bc186: `mov r8b, 0xCB` (203; multiplicative opcode key for Roblox client: 203 * 41 == 1 mod 256)
static constexpr uint8_t kRobloxBytecodeKey = 0xCB;

// @0x1401bc160..0x1401bc1fb (original: sub_1401bc160): `POST /decompile` handler body
static void handle_decompile_post(const httplib::Request& req, httplib::Response& res) {
    // @0x1401bc172..0x1401bc189: extract std::string SSO buffer & size at req+0x90 / req+0xa0
    const auto* bytecode_data = reinterpret_cast<const uint8_t*>(req.body.data());
    const size_t bytecode_size = req.body.size();

    // @0x1401bc186..0x1401bc195: call decompile_luau_bytecode(data, size, 0xCB)
    char* decompiled = decompile_luau_bytecode(bytecode_data, bytecode_size, kRobloxBytecodeKey);

    // @0x1401bc1af..0x1401bc1d7: res.set_content(decompiled, strlen(decompiled), "text/plain" @0x14021bd20)
    res.set_content(decompiled, std::strlen(decompiled), "text/plain");

    // @0x1401bc1e7..0x1401bc1ea: call free_decompiled_string(decompiled)
    free_decompiled_string(decompiled);
}

// @0x1401bbe80..0x1401bc152 (original: FUN_1401bbe80): C++ `main`
// Note: @0x1401bbdc0..0x1401bbe79 (185 bytes) is the compiler-generated destructor for
// `httplib::Server` sub-objects (`~basic_streambuf<char>`, `_vbase_destructor_` for
// `basic_ostream<char>`, and four `std::function` callable vtable-slot teardowns).
int main() {
    // @0x1401bbea6: call init_mimalloc_options (@0x140009700)
    init_mimalloc_options();

    // @0x1401bbeb3..0x1401bbec6: zero-init + httplib::Server::Server() (@0x1401b4020, sizeof=0x460)
    httplib::Server svr;

    // @0x1401bc056..0x1401bc0ab: svr.Post("/decompile" @0x14021c320, &handle_decompile_post)
    svr.Post("/decompile", &handle_decompile_post);

    // @0x1401bc0cc..0x1401bc118: bind("127.0.0.1", 56535) -> listen_after_bind() (@0x1401b7940)
    if (svr.bind_to_port(kBindAddress, kBindPort)) {
        svr.listen_after_bind();
    }

    // @0x1401bc124..0x1401bc151: ~Server() (@0x1401b4320) & return 0
    return 0;
}
