/*
 * [OpenPotassium] Reconstructed 1:1 from B3 Stage-2 Injector (`stage2_injector_Potassium.exe.gz`)
 * Source SHA-256 : 12fe0e2720df0f258a99ff6be63512008949cd1e2b4b551d5b9011d85602d934
 * Origin VA      : @0x140004270..0x14000482e
 * Confidence     : ALTA (0.97 - SHA-256 digest and Crypto++ filter chain confirmed from
 *                  constructors, RTTI and the pumped FileSource)
 * Pending Blocks : 0
 */

#include "injector_types.hpp"
#include <psapi.h>
#include <cryptopp/files.h>
#include <cryptopp/filters.h>
#include <cryptopp/hex.h>
#include <cryptopp/sha.h>
#include <string>

// @0x140004270..0x14000482e: Opens target Roblox PID, retrieves executable path via
// `K32GetModuleFileNameExA`, computes SHA-256 via `CryptoPP::SHA256` (`0x14001c100`) +
// `HashFilter` (`0x14001e080`) + `HexEncoder` (`0x140003990`) + `StringSink`, pumped by
// `FileSource` (`0x140003d90`), and compares against the pinned digest
// `"4011637BB0C8F167A263224CE1D2DC931F8B72FC325B7F57F29C1DEEF8DB62B9"`.
//
// Returns `false` (`0`, @0x140004793) when the target hash matches the allowed hash
// (execution proceeds in `main`), or `true` (`1`, @0x140004797) on mismatch (abort with exit code 5).
bool verify_roblox_sha256_mismatch() { // original: sub_140004270
    char module_path[MAX_PATH] = {};               // @0x1400042be (0x104 bytes)
    // @0x1400042a1..0x1400042b4: OpenProcess(PROCESS_QUERY_INFORMATION = 0x400, FALSE, g_DriverClient->target_pid)
    HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, g_DriverClient->target_pid);
    // @0x1400042d0..0x1400042e2
    K32GetModuleFileNameExA(hProc, nullptr, module_path, MAX_PATH);
    // @0x1400042e8..0x1400042ec
    CloseHandle(hProc);

    // @0x1400042f1..0x140004530: CryptoPP::SHA256 -> HashFilter -> HexEncoder -> StringSink,
    // driven by FileSource(module_path, true, ...). RTTI strings "SHA256", "HashFilter",
    // "HexEncoder", "StringSink", "FileSource" are all present in .rdata.
    std::string digest_hex;
    CryptoPP::SHA256 sha;
    CryptoPP::FileSource file(
        module_path,
        true,
        new CryptoPP::HashFilter(
            sha,
            new CryptoPP::HexEncoder(
                new CryptoPP::StringSink(digest_hex),
                true)));

    // @0x140004535..0x14000474e: SSE2 xorstr_ `"4011637BB0C8F167A263224CE1D2DC931F8B72FC325B7F57F29C1DEEF8DB62B9"`
    static constexpr const char* kExpectedSha256 =
        "4011637BB0C8F167A263224CE1D2DC931F8B72FC325B7F57F29C1DEEF8DB62B9";

    // @0x14000475d..0x140004797: returns false (0) on exact match, true (1) on mismatch
    return digest_hex != kExpectedSha256;
}
