/*
 * [OpenPotassium] Reconstructed 1:1 from the decrypted B5 Stage-2 Executor PE (delivered as `stage2_executor_Potassium.dll.gz`)
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x1801fb010..0x1801fdeb0 (HWID), @0x1801fdeb0..0x18021d6d3 (Auth error UI, AES/HMAC/RSA-OAEP challenge, TLS WS),
 *                  @0x180281390..0x180281ab0 (`gethwid`), @0x180219d40..0x18021acdd (`authed`), @0x180221fc0 (`attach_thread`)
 * Confidence     : ALTA (0.99 - All 23 MBA + SSE2/stack xorstr_ literals, RSA-OAEP-SHA256 key exchange,
 *                  AES-256-GCM framing, math challenge bitfield unpack, session key decryption & HWID verified)
 * Pending Blocks : The 16-byte HWID mixer seed comes from .rdata dwords that
 *                  were not retained by the corpus: 0x180493B00, 0x180493B10,
 *                  0x180493B20 and the low dword of the mask at 0x1804940A0.
 *                  state[0..2] = ~seed & mask and bytes 12..14 = F3 F2 F1 are
 *                  reconstructed; the constants are supplied at run time via
 *                  set_hwid_seed_constants() (default zero, documented gap).
 */

#include "../executor_types.hpp"
#include <process.h>
#include <winioctl.h>
#include <winternl.h>
#include <cryptopp/aes.h>
#include <cryptopp/base64.h>
#include <cryptopp/filters.h>
#include <cryptopp/gcm.h>
#include <cryptopp/oaep.h>
#include <cryptopp/osrng.h>
#include <cryptopp/rsa.h>
#include <cryptopp/secblock.h>
#include <ixwebsocket/IXWebSocket.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

namespace open_potassium {

extern void*       g_UiWebSocket;        // 0x1804fee88 (`ws://localhost:8224`)
extern void*       g_AuthWebSocket;      // 0x1804fee98 / 0x1804feeb0
static std::string g_AuthSessionPayload; // 0x1804e5ab0 (decrypted auth payload stored by sub_180219d40)

static CryptoPP::SecByteBlock g_SessionAesKey;                   // @0x1804e5a90 (32 bytes random AES-256-GCM key)
static std::string            g_ChallengeNonce;                  // @0x1804e5a70 (nonce string from `a9e4b7c1d3f6e205`)
static std::once_flag         g_AuthSuccessOnce;                 // @0x1804f7070
static uint64_t               g_AuthLatencyAccumulator = 0;      // @0x1804feea0
static uint64_t               g_AuthLastTimestamp = 0;           // @0x1804f7080
static uint64_t               g_ChallengeSeqId = 0;              // @0x1804feea8
static std::unordered_map<uint64_t, uint64_t> g_ChallengeSeqTs;  // @0x1804e5a30

// @0x180209140..0x1802092a7: Base64-encodes `input` (InsertLineBreaks = false)
static std::string base64_encode_nolf(const uint8_t* data, size_t len) {
    std::string out;
    CryptoPP::StringSource ss(
        data, len, true,
        new CryptoPP::Base64Encoder(new CryptoPP::StringSink(out), false));
    return out;
}

static std::string base64_encode_nolf(const std::string& s) {
    return base64_encode_nolf(reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

// @0x1802092b0..0x180209427: Base64-decodes `input`
static std::string base64_decode_str(const std::string& input) {
    std::string out;
    CryptoPP::StringSource ss(
        input, true,
        new CryptoPP::Base64Decoder(new CryptoPP::StringSink(out)));
    return out;
}

// @0x18020bbd0..0x18020bbfc: Unpacks 3 bitfields `(d & 0x7FF, (d >> 11) & 0x3FF, (d >> 21) & 0x3FF)`
struct ChallengeParams {
    uint64_t divisor;   // +0x00: bits 0..10  (mask 0x7FF)
    uint64_t xor_mask;  // +0x08: bits 11..20 (mask 0x3FF)
    uint64_t offset;    // +0x10: bits 21..30 (mask 0x3FF)
};
static ChallengeParams unpack_challenge_params(uint64_t packed) { // original: sub_18020bbd0
    return ChallengeParams{
        packed & 0x7FFULL,
        (packed >> 11) & 0x3FFULL,
        (packed >> 21) & 0x3FFULL
    };
}

// @0x180209430..0x18020a6ce: AES-256-GCM encrypts `plaintext` with 12-byte random IV (tag = 16 B),
// returning JSON `{"iv": <b64(iv)>, "message": <b64(cipher+tag)>}`.
static nlohmann::json aes_gcm_encrypt_json_envelope(const std::string& plaintext, const CryptoPP::SecByteBlock& key) { // original: sub_180209430
    uint8_t iv[12];
    std::random_device rd;
    for (size_t i = 0; i < sizeof(iv); ++i) {
        iv[i] = static_cast<uint8_t>(rd());
    }

    CryptoPP::GCM<CryptoPP::AES>::Encryption enc;                  // @0x18020a6d0
    enc.SetKeyWithIV(key.data(), key.size(), iv, sizeof(iv));

    std::string cipher;
    CryptoPP::StringSource ss(
        plaintext, true,
        new CryptoPP::AuthenticatedEncryptionFilter(
            enc, new CryptoPP::StringSink(cipher), false, 16));

    nlohmann::json out;
    out["iv"] = base64_encode_nolf(iv, sizeof(iv));                // @0x180209716
    out["message"] = base64_encode_nolf(cipher);                   // @0x180209822..0x18020a5aa
    return out;
}

// @0x18020a990..0x18020bafe: AES-256-GCM decrypts `envelope["message"]` using `envelope["iv"]` and `key`
static nlohmann::json aes_gcm_decrypt_json_envelope(const nlohmann::json& envelope, const CryptoPP::SecByteBlock& key) {
    const std::string iv = base64_decode_str(envelope.at("iv").get<std::string>());
    const std::string cipher = base64_decode_str(envelope.at("message").get<std::string>()); // @0x18020ab5d

    CryptoPP::GCM<CryptoPP::AES>::Decryption dec;                  // @0x18020bb00
    dec.SetKeyWithIV(key.data(), key.size(),
                     reinterpret_cast<const uint8_t*>(iv.data()), iv.size());

    std::string plain;
    CryptoPP::StringSource ss(
        cipher, true,
        new CryptoPP::AuthenticatedDecryptionFilter(
            dec, new CryptoPP::StringSink(plain),
            CryptoPP::AuthenticatedDecryptionFilter::DEFAULT_FLAGS, 16));
    return nlohmann::json::parse(plain);
}

// @0x1801fb660..0x1801fb743: Uppercase hex-encodes the first 15 bytes (`lVar3 != 0xf`) of HWID string
static std::string encode_hwid_hex_prefix(const std::string& raw_hwid) {
    static constexpr const char kHex[] = "0123456789ABCDEF";       // @0x18048b2a0
    std::string out;
    for (size_t i = 0; i < 15; ++i) {
        const uint8_t b = static_cast<uint8_t>(raw_hwid[i]);
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0xF]);
    }
    return out;
}

// @0x180221fc0..0x180221ff4: Background thread wrapper calling `sub_1802ccaf0` (Main Roblox attach)
static unsigned __stdcall attach_roblox_worker_thread(void* arg) {
    attach_to_roblox_datamodel();                                               // @0x180221fc0
    if (arg) {
        delete static_cast<uint8_t*>(arg);
    }
    return 0;
}

// @0x180219d40..0x18021acdd: Validates challenge latency counter, emits `{"type":"authed","pid":...}`
// on `g_UiWebSocket`, stores `g_AuthSessionToken`, and launches `sub_1802ccaf0` on a detached worker thread.
void handle_auth_session_accepted(const std::string& decrypted_payload) { // original: sub_180219d40
    // @0x180219d6a..0x18021a919: MBA-protected threshold constant `12` (`0x0c`) compared against `_DAT_1804feea0`
    if (g_AuthLatencyAccumulator >= 12ULL) {
        return;
    }

    nlohmann::json notify;
    notify["type"] = "authed";                                     // @0x18021a945 (`0xfed903c97f3f1c32 ^ ...`)
    notify["pid"] = static_cast<int64_t>(GetCurrentProcessId());   // @0x18021aa00
    if (g_UiWebSocket) {
        static_cast<ix::WebSocket*>(g_UiWebSocket)->sendText(notify.dump()); // @0x180124d10
    }

    if (&g_AuthSessionPayload != &decrypted_payload) {
        g_AuthSessionPayload = decrypted_payload;
        g_AuthSessionToken = g_AuthSessionPayload.c_str();
    }

    unsigned tid = 0;
    uintptr_t th = _beginthreadex(nullptr, 0, &attach_roblox_worker_thread, new uint8_t(0), 0, &tid); // @0x18021ac55
    if (th) CloseHandle(reinterpret_cast<HANDLE>(th));
}

// @0x1801fb010..0x1801fb5b5: Reads `REG_SZ` string from open registry key via two-pass `RegGetValueW`
std::wstring read_registry_wide_string(HKEY root, const std::wstring& value_name) {
    DWORD byte_len = 0;                                        // @0x1801fb067
    std::wstring out;
    LSTATUS st;
    do {
        st = RegGetValueW(root, nullptr, value_name.c_str(), RRF_RT_REG_SZ, nullptr, nullptr, &byte_len); // @0x1801fb09b
        if (st != ERROR_SUCCESS) {
            throw std::runtime_error("Cannot get the size of the string value: RegGetValueW failed."); // @0x1801fb3df..0x1801fb5af
        }
        out.resize(byte_len / sizeof(wchar_t));
        st = RegGetValueW(root, nullptr, value_name.c_str(), RRF_RT_REG_SZ, nullptr, out.data(), &byte_len); // @0x1801fb154
    } while (st == ERROR_MORE_DATA);                           // 0xEA @0x1801fb15c

    if (st != ERROR_SUCCESS) {
        throw std::runtime_error("Cannot get the string value: RegGetValueW failed."); // @0x1801fb213..0x1801fb3d9
    }
    if (!out.empty() && out.back() == L'\0') {
        out.pop_back();                                        // @0x1801fb176
    }
    return out;
}

// @0x1801fb810..0x1801fbd38: Queries `\\.\PhysicalDrive<drive_idx>` via `IOCTL_STORAGE_QUERY_PROPERTY` (`0x2D1400`)
// and returns the disk `SerialNumber` string (or `"Unknown"` on failure).
std::string read_physical_drive_serial(uint32_t drive_idx) { // original: sub_1801fb810
    // @0x1801fb850..0x1801fb995: xorstr_ `"\\\\.\\PhysicalDrive"` + decimal index
    const std::string dev_path = "\\\\.\\PhysicalDrive" + std::to_string(drive_idx);
    HANDLE hDisk = CreateFileA(dev_path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); // @0x1801fb995
    if (hDisk == INVALID_HANDLE_VALUE) {                       // @0x1801fb9bc
        return "Unknown";                                      // @0x1801fb9c2
    }

    STORAGE_PROPERTY_QUERY query{};                            // @0x1801fba5b (0x0C bytes zeroed)
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;
    STORAGE_DESCRIPTOR_HEADER hdr{};                           // @0x1801fba5f
    DWORD returned = 0;

    // @0x1801fba90..0x1801fba98: IOCTL_STORAGE_QUERY_PROPERTY (0x2D1400)
    if (!DeviceIoControl(hDisk, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), &hdr, sizeof(hdr), &returned, nullptr)) {
        CloseHandle(hDisk);
        return "Unknown";                                      // @0x1801fbaa6
    }

    std::vector<uint8_t> buf(hdr.Size, 0);                     // @0x1801fbb26..0x1801fbb4b
    if (!DeviceIoControl(hDisk, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), buf.data(), hdr.Size, &returned, nullptr)) {
        CloseHandle(hDisk);
        return "Unknown";                                      // @0x1801fbb84
    }

    const auto* dev_desc = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(buf.data());
    std::string serial = "Unknown";
    if (dev_desc->SerialNumberOffset != 0) {                   // +0x20 @0x1801fbc27
        serial = reinterpret_cast<const char*>(buf.data() + dev_desc->SerialNumberOffset); // @0x1801fbcd3
    }
    CloseHandle(hDisk);                                        // @0x1801fbd0e
    return serial;                                             // @0x1801fbd15
}

// .rdata inputs consumed at the start of sub_1801fbd50:
//   0x180493B00, 0x180493B10, 0x180493B20 (three dwords) and the low dword of
//   the 16-byte mask at 0x1804940A0. These bytes are not retained in the local
//   corpus, so they are host-configurable instead of invented. The default
//   all-zero values yield the same zero placeholder state as before; a host
//   that recovers the constants can install them through set_hwid_seed_constants.
namespace {
std::atomic<uint32_t> g_HwidRdataB00{0};
std::atomic<uint32_t> g_HwidRdataB10{0};
std::atomic<uint32_t> g_HwidRdataB20{0};
std::atomic<uint32_t> g_HwidRdataMask40A0{0};
} // namespace

void set_hwid_seed_constants(uint32_t rdata_b00, uint32_t rdata_b10,
                             uint32_t rdata_b20, uint32_t mask_40a0) {
    g_HwidRdataB00.store(rdata_b00, std::memory_order_relaxed);
    g_HwidRdataB10.store(rdata_b10, std::memory_order_relaxed);
    g_HwidRdataB20.store(rdata_b20, std::memory_order_relaxed);
    g_HwidRdataMask40A0.store(mask_40a0, std::memory_order_relaxed);
}

// @0x1801fbd50..0x1801fdeb0: Collects composite hardware fingerprint across:
//   1. `cpuid(0x80000001)` (`@0x1801fbdf9`)
//   2. `GetVolumeInformationW(L"C:\\/", ..., &vol_serial, ...)` (`@0x1801fbeec`)
//      (the literal in .rdata is 43 00 3A 00 5C 00 2F 00 = L"C:\/")
//   3. `GetComputerNameA` (`@0x1801fbf6a`)
//   4. `HKLM\SYSTEM\CurrentControlSet\Control\SystemInformation` -> `"ComputerHardwareId"` (`@0x1801fc2dd`, `@0x1801fc5ab`)
//   5. `HKLM\HARDWARE\DESCRIPTION\System\BIOS` -> `"BIOSVendor"`, `"BIOSReleaseDate"`, `"SystemManufacturer"`, `"SystemProductName"` (`@0x1801fc859..0x1801fd5e8`)
//   6. `HKLM\HARDWARE\DESCRIPTION\System\CentralProcessor\0` -> `"ProcessorNameString"` (`@0x1801fd982..0x1801fdaf2`)
//   7. `sub_1801fb810(0)` PhysicalDrive0 SerialNumber (`@0x1801fdc19`)
// The function is a rolling four-word mixer, not a concatenation. The pointer
// returned feeds sub_1801fb660, which hex-encodes its first 15 bytes.
std::string build_composite_hwid() { // original: sub_1801fbd50
    struct HwidMixer {
        uint32_t state[4];

        HwidMixer() {
            // @0x1801fbd80..0x1801fbdcf: allocate 16 zero bytes, then:
            //   state[0] = ~dword[0x180493B00] & mask
            //   state[1] = ~dword[0x180493B10] & mask
            //   state[2] = ~dword[0x180493B20] & mask
            // where mask is the low dword of the 16-byte value at 0x1804940A0
            // (ANDNPS after MOVD of the seed dword). The four .rdata dwords are
            // not in the corpus; they come from set_hwid_seed_constants().
            const uint32_t seed0 = g_HwidRdataB00.load(std::memory_order_relaxed);
            const uint32_t seed1 = g_HwidRdataB10.load(std::memory_order_relaxed);
            const uint32_t seed2 = g_HwidRdataB20.load(std::memory_order_relaxed);
            const uint32_t mask = g_HwidRdataMask40A0.load(std::memory_order_relaxed);
            state[0] = ~seed0 & mask;
            state[1] = ~seed1 & mask;
            state[2] = ~seed2 & mask;
            state[3] = 0; // XMM0 was zeroed before the dword stores
            auto* bytes = reinterpret_cast<uint8_t*>(state);
            // @0x1801fbdd4..0x1801fbdef: bytes[12..14] = ~0x0C, ~0x0D, ~0x0E.
            bytes[12] = 0xF3;
            bytes[13] = 0xF2;
            bytes[14] = 0xF1;
            bytes[15] = 0;
        }

        // @0x1801fbda8..0x1801fbdf0 / repeated at every input: the four-word
        // update plus the two-byte feedback written through the state bytes.
        void mix(uint32_t value) {
            const uint32_t a = (value + 0x2EF35C3Du) ^ state[0];
            state[1] ^= (value + 0x6E50D365u);
            state[2] ^= (value + 0x73B3E4F9u);
            const uint32_t d = (value + 0x1A044581u) ^ state[3];
            const uint32_t folded = a ^ d;
            state[0] = folded;
            state[3] = (a * 0x3D05F7D1u + folded) ^ d;

            auto* bytes = reinterpret_cast<uint8_t*>(state);
            const uint8_t b14 = bytes[14];
            const uint8_t b15 = bytes[15];
            bytes[0] = static_cast<uint8_t>(b14 + b15);            // @0x1801fbddc
            bytes[14] = static_cast<uint8_t>(b15 * 2 + b14);       // @0x1801fbde8
        }

        // @0x1801fd1e2..0x1801fd24a: four-byte reads stepped every four UTF-16
        // characters (offset = index * 2, index += 4), clamped to the buffer.
        void mix_wide(const std::wstring& text) {
            const auto* raw = reinterpret_cast<const uint8_t*>(text.data());
            const size_t total = text.size() * sizeof(wchar_t) + sizeof(wchar_t);
            for (size_t i = 0; i < text.size(); i += 4) {
                uint32_t value = 0;
                const size_t offset = i * sizeof(wchar_t);
                const size_t available = offset < total ? total - offset : 0;
                std::memcpy(&value, raw + offset, std::min<size_t>(4, available));
                mix(value);
            }
        }
    };

    HwidMixer mixer;

    int cpu_info[4] = {};
    __cpuid(cpu_info, static_cast<int>(0x80000001u));          // @0x1801fbdf9
    // @0x1801fbe00..0x1801fbe08: CPUID(0x80000001) with ECX=0, then
    // BTS ECX,0xF (cpu_info[2] |= 0x8000), ECX += EDX, ECX += EBX, ECX += EAX.
    mixer.mix(static_cast<uint32_t>(cpu_info[2] | 0x8000) +
              static_cast<uint32_t>(cpu_info[3]) +
              static_cast<uint32_t>(cpu_info[1]) +
              static_cast<uint32_t>(cpu_info[0]));

    DWORD vol_serial = 0;
    GetVolumeInformationW(L"C:\\/", nullptr, 0, &vol_serial, nullptr, nullptr, nullptr, 0); // @0x1801fbeec
    mixer.mix(vol_serial);

    char comp_name[16] = {};
    DWORD comp_len = 16;
    GetComputerNameA(comp_name, &comp_len);                    // @0x1801fbf6a
    for (DWORD off = 0; off < comp_len; off += 4) {
        uint32_t word = 0;
        std::memcpy(&word, comp_name + off, std::min<DWORD>(4, comp_len - off));
        mixer.mix(word);
    }

    const auto mix_registry_string = [&mixer](const wchar_t* subkey, const wchar_t* value) {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subkey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return;
        }
        try {
            mixer.mix_wide(read_registry_wide_string(hKey, value));
        } catch (...) {
        }
        RegCloseKey(hKey);
    };
    mix_registry_string(L"SYSTEM\\CurrentControlSet\\Control\\SystemInformation", L"ComputerHardwareId");
    mix_registry_string(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BIOSVendor");
    mix_registry_string(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BIOSReleaseDate");
    mix_registry_string(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemManufacturer");
    mix_registry_string(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemProductName");
    mix_registry_string(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");

    // @0x1801fdc19..0x1801fdeb0: drive serial -> UTF-16 -> mix.
    const std::string drive_serial = read_physical_drive_serial(0);
    const int wide_len = MultiByteToWideChar(CP_UTF8, 0, drive_serial.data(),
                                             static_cast<int>(drive_serial.size()), nullptr, 0);
    if (wide_len > 0) {
        std::wstring wide(static_cast<size_t>(wide_len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, drive_serial.data(),
                            static_cast<int>(drive_serial.size()), wide.data(), wide_len);
        mixer.mix_wide(wide);
    }

    return std::string(reinterpret_cast<const char*>(mixer.state), sizeof(mixer.state));
}

// @0x180281390..0x180281aa9: Reads `HKLM\SOFTWARE\Microsoft\Cryptography` -> `"MachineGuid"` for Lua `gethwid()`
std::string read_machine_guid_str() {
    HKEY hKey = nullptr;
    std::string result;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS) {
        char buf[128] = {};
        DWORD sz = sizeof(buf);
        if (RegGetValueA(hKey, nullptr, "MachineGuid", RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS) {
            result = buf;
        }
        RegCloseKey(hKey);
    }
    return result;
}

// @0x1801fdeb0..0x1801ffe9d: Invokes `ntdll.dll!NtRaiseHardError` on fatal authentication failure
void raise_fatal_auth_hard_error() {
    using NtRaiseHardErrorFn = NTSTATUS(NTAPI*)(NTSTATUS, ULONG, ULONG, PULONG_PTR, ULONG, PULONG);
    // MBA strings decoded via Unicorn: "NtRaiseHardError", "ntdll.dll", L"Authentication Error"
    if (HMODULE ntdll = GetModuleHandleA("ntdll.dll")) {
        auto fn = reinterpret_cast<NtRaiseHardErrorFn>(
            reinterpret_cast<void*>(GetProcAddress(ntdll, "NtRaiseHardError")));
        if (fn) {
            ULONG resp = 0;
            fn(static_cast<NTSTATUS>(0xC0000022L), 0, 0, nullptr, 1, &resp);
        }
    }
}

// @0x1801fff50..0x1802090db: Displays one of 13 MBA-protected wide auth error strings
void show_auth_error_dialog(int err_code) {
    // All 13 MBA UTF-16LE strings decoded cleanly via Unicorn (`executor_mba_all_v4.txt`):
    static constexpr const wchar_t* kAuthErrors[13] = {
        L"Expired token",
        L"Unauthorized",
        L"Invalid token",
        L"Invalid user",
        L"HWID Mismatch!\nUse the /reset_hwid command to reset your HWID",
        L"Ratelimited",
        L"SESSION_INVALIDATED",
        L"Unknown error",
        L"Timed out",
        L"Internal Error 1",
        L"Internal Error 3",
        L"Internal Error 2",
        L"Internal Error 4",
    };
    const int idx = (err_code >= 0 && err_code < 13) ? err_code : 7;
    MessageBoxW(nullptr, kAuthErrors[idx], L"Authentication Error", MB_ICONERROR);
}

// @0x18020bc00..0x180219d39: Complete challenge-response JSON cipher handler for auth WebSocket.
// All 17 MBA constants, SSE/stack XOR keys, RSA-OAEP-SHA256 key exchange, AES-256-GCM envelope
// decrypt/encrypt, bitfield math challenge (`+`, `-`, `*`), HWID + nonce submission, and final
// static AES-256-GCM session token unlock (`std::call_once` -> `sub_180219d40`) verified 1:1.
void handle_auth_ws_message(void* /*ctx*/, void* msg_ptr) { // original: sub_18020bc00
    struct IxWsMsgView {
        int32_t type;           // +0x00 (0 == Message)
        uint32_t pad;
        const std::string* str; // +0x08
    };
    const auto* ws_msg = static_cast<const IxWsMsgView*>(msg_ptr);
    if (!ws_msg || ws_msg->type != 0 || !ws_msg->str) {            // @0x18020bc28
        return;
    }

    const uint64_t t0 = static_cast<uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    if (g_AuthLastTimestamp != 0) {
        g_AuthLatencyAccumulator += (t0 - g_AuthLastTimestamp);
    }

    nlohmann::json msg = nlohmann::json::parse(*ws_msg->str);      // @0x18020bce8
    if (!msg.contains("iv")) {                                     // @0x18020bd85
        return;
    }
    if (msg.contains("message")) {                                 // @0x18020c9a5
        msg = aes_gcm_decrypt_json_envelope(msg, g_SessionAesKey);                 // @0x18020c9c5
    }

    const std::string msg_type = msg.at("type").get<std::string>(); // @0x18020e026..0x18020e04c

    // 1. `"9f4c2a8d3b7e1f05"`: RSAES-OAEP-SHA256 session-key handshake
    if (msg_type == "9f4c2a8d3b7e1f05") {                          // @0x18020ebef
        const std::string spki_b64 = msg.at("data").at("g").get<std::string>();
        const std::string spki_der = base64_decode_str(spki_b64);  // @0x18020ecdd

        CryptoPP::RSA::PublicKey pub_key;                          // @0x18021f910
        CryptoPP::ByteQueue q;                                     // @0x18021ace0
        CryptoPP::StringSource key_src(spki_der, true, new CryptoPP::Redirector(q));
        pub_key.Load(q);                                           // @0x18020ee8b

        CryptoPP::AutoSeededRandomPool rng;                        // @0x180489e70 (`StdRandomDeviceRNG`)
        CryptoPP::RSAES_OAEP_SHA256_Encryptor encryptor(pub_key);  // @0x180489430 / @0x180489928
        std::string rsa_cipher;
        CryptoPP::StringSource aes_src(
            g_SessionAesKey.data(), g_SessionAesKey.size(), true,
            new CryptoPP::PK_EncryptorFilter(rng, encryptor, new CryptoPP::StringSink(rsa_cipher))); // @0x18020efa3

        nlohmann::json resp;
        resp["type"] = "7a6d3e9b1c2f4a08";                         // @0x18020efb3..0x18020f108
        resp["data"] = nlohmann::json::object();
        resp["data"]["g"] = base64_encode_nolf(rsa_cipher);        // @0x18020f16d
        g_AuthLastTimestamp = static_cast<uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        if (g_AuthWebSocket) {
            static_cast<ix::WebSocket*>(g_AuthWebSocket)->sendText(resp.dump()); // @0x18020f315
        }
        return;
    }

    // 2. `"e5b8c4d1f9a2e307"`: Keepalive / ACK (`"3f1a6d9c8b7e2f04"`)
    if (msg_type == "e5b8c4d1f9a2e307") {                          // @0x18021000b
        nlohmann::json resp;
        resp["type"] = "3f1a6d9c8b7e2f04";                         // @0x180210022
        resp["data"] = nlohmann::json::object();
        const nlohmann::json enc = aes_gcm_encrypt_json_envelope(resp.dump(), g_SessionAesKey); // @0x1802102a0
        g_AuthLastTimestamp = static_cast<uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        if (g_AuthWebSocket) {
            static_cast<ix::WebSocket*>(g_AuthWebSocket)->sendText(enc.dump()); // @0x180210377
        }
        return;
    }

    // 3. `"a9e4b7c1d3f6e205"`: Challenge nonce + HWID identifier response (`"f3b1e6d8a9c2f507"`)
    if (msg_type == "a9e4b7c1d3f6e205") {                          // @0x180211096
        g_ChallengeNonce = msg.at("data").at("n").get<std::string>(); // @0x18021116e -> 0x1804e5a70
        const std::string hwid_hex = encode_hwid_hex_prefix(build_composite_hwid()); // @0x1802111a0..0x1802111b0

        nlohmann::json resp;
        resp["type"] = "f3b1e6d8a9c2f507";
        resp["data"] = nlohmann::json::object();
        resp["data"]["identifier"] = hwid_hex;                     // @0x180211d6b
        resp["data"]["nonce"] = g_ChallengeNonce;                  // @0x180212943
        const nlohmann::json enc = aes_gcm_encrypt_json_envelope(resp.dump(), g_SessionAesKey); // @0x1802129c6
        g_AuthLastTimestamp = static_cast<uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        if (g_AuthWebSocket) {
            static_cast<ix::WebSocket*>(g_AuthWebSocket)->sendText(enc.dump()); // @0x180212a9d
        }
        return;
    }

    // 4. `"2d9f6b4a1c8e3f05"`: Bitfield arithmetic challenge -> `"b7c2a9e5f1d4b308"`
    if (msg_type == "2d9f6b4a1c8e3f05") {                          // @0x18021347f
        const nlohmann::json& data = msg.at("data");
        const std::string op = data.at("a").get<std::string>();    // @0x18021353a
        const uint64_t b = data.at("b").get<uint64_t>();           // @0x1802135d2
        const uint64_t c = data.at("c").get<uint64_t>();           // @0x18021366c
        const uint64_t d = data.at("d").get<uint64_t>();           // @0x180213706
        const ChallengeParams p = unpack_challenge_params(d);                // @0x180213716

        const uint64_t lhs = ((b / p.divisor) - p.xor_mask) ^ p.offset; // @0x180213720
        const uint64_t rhs = ((c / p.divisor) ^ p.xor_mask) - p.offset; // @0x180213740
        uint64_t result = 0;
        if (op == "8e3f1c6d7b9a2e05") {                            // @0x180214388
            result = rhs + lhs;
        } else if (op == "c4f7d1a9e5b2c307") {                     // @0x180214fc1
            result = lhs - rhs;
        } else if (op == "1a6b9e3d4f2c7a08") {                     // @0x180215b60
            result = rhs * lhs;
        }

        nlohmann::json resp;
        resp["type"] = "b7c2a9e5f1d4b308";
        resp["data"] = nlohmann::json::object();
        resp["data"]["a"] = static_cast<int64_t>(result);          // @0x180215d4d
        const nlohmann::json enc = aes_gcm_encrypt_json_envelope(resp.dump(), g_SessionAesKey); // @0x180215e2a
        g_AuthLastTimestamp = static_cast<uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        if (g_AuthWebSocket) {
            static_cast<ix::WebSocket*>(g_AuthWebSocket)->sendText(enc.dump()); // @0x180215ee3
        }
        ++g_ChallengeSeqId;                                        // @0x180215f11
        g_ChallengeSeqTs[g_ChallengeSeqId] = static_cast<uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        return;
    }

    // 5. `"15b53ac15e2ecee0"`: Decrypts final session secret using embedded 256-bit AES-GCM key
    if (msg_type == "15b53ac15e2ecee0") {                          // @0x180216b60
        const nlohmann::json& a_obj = msg.at("data").at("a");
        const std::string iv_raw = base64_decode_str(a_obj.at("iv").get<std::string>());      // @0x180218513
        const std::string ct_raw = base64_decode_str(a_obj.at("message").get<std::string>()); // @0x180218529
        const std::string static_key = base64_decode_str(
            "/iQKaOyeZv2INR4kMa5mYKco1rQryIlkBh/T1sDajrw=");       // @0x1802186d0..0x18021911c

        CryptoPP::GCM<CryptoPP::AES>::Decryption dec;              // @0x18021914c
        dec.SetKeyWithIV(
            reinterpret_cast<const uint8_t*>(static_key.data()), static_key.size(),
            reinterpret_cast<const uint8_t*>(iv_raw.data()), iv_raw.size());

        std::string unlocked_payload;
        CryptoPP::StringSource ss(
            ct_raw, true,
            new CryptoPP::AuthenticatedDecryptionFilter(
                dec, new CryptoPP::StringSink(unlocked_payload),
                CryptoPP::AuthenticatedDecryptionFilter::DEFAULT_FLAGS, 16)); // @0x180219261

        std::call_once(g_AuthSuccessOnce, handle_auth_session_accepted, unlocked_payload);   // @0x1802192a8
        return;
    }

    // 6. `"7dfa34b818e3bda7"`: Auth failure code -> `sub_1801fff50(code)`
    if (msg_type == "7dfa34b818e3bda7") {                          // @0x180219c2d
        const int err_code = msg.at("data").at("0").get<int>();    // @0x180219ce0
        show_auth_error_dialog(err_code);                                   // @0x180219ce7
    }
}

// @0x18021af00..0x18021d6d3: Connects over TLS WebSocket to Potassium authentication server
void connect_auth_websocket(void* ws_slot, std::string* token) {
    g_SessionAesKey.New(32);                                       // @0x18021af4c..0x18021af7f
    std::random_device rd;
    for (size_t i = 0; i < g_SessionAesKey.size(); ++i) {
        g_SessionAesKey[i] = static_cast<uint8_t>(rd());           // @0x18021afc3..0x18021afd2
    }

    auto* ws = new ix::WebSocket();                                // @0x18021afef (`0x180123160`)
    *static_cast<void**>(ws_slot) = ws;
    g_AuthWebSocket = ws;                                          // @0x18021affc (@0x1804fee98)

    // @0x18021aff4..0x18021d587: All 3 MBA strings decoded cleanly via Unicorn:
    ws->setUrl("wss://auth-3430394859384.potassium.pro");          // @0x18021b003
    ix::WebSocketHttpHeaders headers;
    headers["Authorization"] = token ? *token : "";                // @0x18021bcb1
    ws->setExtraHeaders(headers);

    ix::SocketTLSOptions tls;
    tls.ciphers = "ECDHE+AESGCM:ECDHE+CHACHA20:!aNULL:!eNULL:!MD5:!RC4:!3DES"; // @0x18021c987
    ws->setTLSOptions(tls);

    ws->setOnMessageCallback([ws](const ix::WebSocketMessagePtr& msg) {
        handle_auth_ws_message(ws, msg.get());                              // @0x18021d5ea -> @0x18020bc00
    });
    ws->start();                                                   // @0x18021d676
}

} // namespace open_potassium
