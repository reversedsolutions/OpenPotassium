/*
 * [OpenPotassium] Request signing - see request_signing.hpp for the address map.
 *
 * Two CryptoAPI paths live here:
 *   - 0x1803669f0 imports a per-block DES key built from 7 seed bytes as a
 *     PLAINTEXTKEYBLOB (CALG_DES) and encrypts one 8-byte block in place.
 *   - 0x180368a00 hashes a buffer with CALG_MD4 through CryptCreateHash /
 *     CryptHashData / CryptGetHashParam; 0x180366920 feeds it the UTF-16LE
 *     widening of the input string.
 *
 * The DES wire format is legacy; it is reproduced byte for byte: transpose,
 * scrub at 0x180368990, blob layout, in-place CryptEncrypt, and the original's
 * silent failure paths (copy to output happens only after key import succeeds).
 */

#include "request_signing.hpp"

#include <windows.h>
#include <wincrypt.h>

#include <cstdlib>
#include <cstring>

namespace open_potassium::signing {
namespace {

// @0x1803669F0: PROV_RSA_FULL with CRYPT_VERIFYCONTEXT | CRYPT_SILENT
// (0xF0000040 in the disassembly). No key container is needed because the key
// is imported as plaintext.
constexpr DWORD kProviderType = PROV_RSA_FULL;
constexpr DWORD kProviderFlags = CRYPT_VERIFYCONTEXT | CRYPT_SILENT;

constexpr int kHashOk = 0;
constexpr int kHashApiFailure = 2;   // @0x180368A83: provider/hash creation failed
constexpr int kHashAllocFailure = 0x1B; // @0x1803669CE: size overflow or malloc failure

#pragma pack(push, 1)
struct PlaintextKeyBlob {
    BLOBHEADER header;  // bType = PLAINTEXTKEYBLOB, bVersion = 2, aiKeyAlg = CALG_DES
    DWORD      key_length;
    BYTE       key[kBlockBytes];
};
#pragma pack(pop)

static_assert(sizeof(PlaintextKeyBlob) == 20, "PLAINTEXTKEYBLOB is 20 bytes on the wire");

// @0x1803217a0 is a leaf helper in a gap outside the .pdata index. Every call
// site passes a size_t length and stores/hands on the 32-bit EAX result as a
// DWORD length (here CryptHashData's dwDataLen). For every allocatable buffer
// this is the narrowing cast below.
std::uint32_t narrow_length(std::size_t length) {
    return static_cast<std::uint32_t>(length);
}

// @0x180368a00: CALG_MD4 digest of `data` into `out[0..15]` (16 bytes).
// Returns 0 when the provider and hash are created (even if CryptHashData or
// CryptGetHashParam report failure, whose results the original ignores) and 2
// when provider/hash creation fails.
int hash_md4(const std::uint8_t* data, std::size_t length, std::uint8_t out[16]) {
    HCRYPTPROV provider = 0;
    if (!::CryptAcquireContextW(&provider, nullptr, nullptr, kProviderType,
                                kProviderFlags)) {
        return kHashApiFailure; // @0x180368A83
    }

    HCRYPTHASH hash = 0;
    if (!::CryptCreateHash(provider, CALG_MD4, 0, 0, &hash)) {
        ::CryptReleaseContext(provider, 0);
        return kHashApiFailure; // @0x180368A76..A83
    }

    ::CryptHashData(hash, data, narrow_length(length), 0); // @0x180368ABB

    DWORD digest_length = 0; // HP_HASHVAL = 2
    ::CryptGetHashParam(hash, HP_HASHVAL, nullptr, &digest_length, 0); // @0x180368ADB
    if (digest_length == 16) {
        ::CryptGetHashParam(hash, HP_HASHVAL, out, &digest_length, 0); // @0x180368AFE
    }

    if (hash != 0) {
        ::CryptDestroyHash(hash); // @0x180368B0E
    }
    if (provider != 0) {
        ::CryptReleaseContext(provider, 0); // @0x180368B20
    }
    return kHashOk;
}

} // namespace

// @0x180368990: closed-form parity repair described in the reference
// module-map. The 102-byte / 31-instruction body is not present in the local
// corpus, but the transform is fully pinned by its stated algorithm and the
// three invariants (idempotent, 128 fixed points, odd popcount parity for all
// 256 outputs), all of which this implementation reproduces.
void scrub_key_bytes(std::uint8_t* key, std::size_t length) {
    if (!key) return;
    for (std::size_t i = 0; i < length; ++i) {
        const std::uint8_t v = key[i];
        std::uint8_t r9 = static_cast<std::uint8_t>(~(v >> 1) ^ v);
        for (int round = 0; round < 5; ++round) {
            r9 = static_cast<std::uint8_t>(r9 >> 1);
            r9 = static_cast<std::uint8_t>(r9 ^ v);
        }
        key[i] = (r9 & 0x02) ? static_cast<std::uint8_t>(v | 0x01)
                             : static_cast<std::uint8_t>(v & 0xFE);
    }
}

void expand_key(const std::uint8_t seed[kSeedBytes], std::uint8_t key[kBlockBytes]) {
    // Transcribed from the shift sequence at 0x180366A45..0x180366AD0:
    //   key[0] = seed[0]
    //   key[i] = (seed[i-1] << (8-i)) | (seed[i] >> i)   for i = 1..6
    //   key[7] = seed[6] << 1
    key[0] = seed[0];
    key[1] = static_cast<std::uint8_t>((seed[0] << 7) | (seed[1] >> 1));
    key[2] = static_cast<std::uint8_t>((seed[1] << 6) | (seed[2] >> 2));
    key[3] = static_cast<std::uint8_t>((seed[2] << 5) | (seed[3] >> 3));
    key[4] = static_cast<std::uint8_t>((seed[3] << 4) | (seed[4] >> 4));
    key[5] = static_cast<std::uint8_t>((seed[4] << 3) | (seed[5] >> 5));
    key[6] = static_cast<std::uint8_t>((seed[5] << 2) | (seed[6] >> 6));
    key[7] = static_cast<std::uint8_t>(seed[6] << 1);
}

bool encrypt_block(const std::uint8_t seed[kSeedBytes],
                   const std::uint8_t src[kBlockBytes],
                   std::uint8_t out[kBlockBytes]) {
    HCRYPTPROV provider = 0;
    if (!::CryptAcquireContextW(&provider, nullptr, nullptr, kProviderType,
                                kProviderFlags)) {
        return false; // @0x180366A3F -> 0x180366B2A
    }

    std::uint8_t key_bytes[kBlockBytes] = {};
    expand_key(seed, key_bytes);                     // @0x180366A45..AD0
    scrub_key_bytes(key_bytes, sizeof(key_bytes));   // @0x180366AE8

    PlaintextKeyBlob blob{};
    blob.header.bType = PLAINTEXTKEYBLOB;            // 0x208 dword
    blob.header.bVersion = CUR_BLOB_VERSION;
    blob.header.reserved = 0;
    blob.header.aiKeyAlg = CALG_DES;                 // 0x6601 dword
    blob.key_length = static_cast<DWORD>(kBlockBytes); // 8 dword
    std::memcpy(blob.key, key_bytes, kBlockBytes);

    HCRYPTKEY key = 0;
    if (!::CryptImportKey(provider, reinterpret_cast<const BYTE*>(&blob),
                          static_cast<DWORD>(sizeof(blob)), 0, 0, &key)) {
        ::CryptReleaseContext(provider, 0);          // @0x180366B22
        return false;                                // @0x180366B2A
    }

    // @0x180366B2E..0x180366B3B: copy the plaintext block only after import
    // succeeds. A 64-bit load/store mirrors the original MOV pair and keeps
    // src == out aliasing safe.
    std::uint64_t word = 0;
    std::memcpy(&word, src, sizeof(word));
    std::memcpy(out, &word, sizeof(word));

    // @0x180366B50..0x180366B55: one block, fFinal = FALSE, dwBufLen = 8,
    // in place on `out`. The return value is intentionally ignored, exactly
    // like the original, which returns true after CryptEncrypt returns.
    DWORD length = static_cast<DWORD>(kBlockBytes);
    ::CryptEncrypt(key, 0, FALSE, 0, out, &length, static_cast<DWORD>(kBlockBytes));

    ::CryptDestroyKey(key);                          // @0x180366B5F
    ::CryptReleaseContext(provider, 0);              // @0x180366B6B
    return true;                                     // @0x180366B71
}

void encrypt_three_blocks(const std::uint8_t key_material[kKeyMaterialBytes],
                          const std::uint8_t src[kBlockBytes],
                          std::uint8_t out[kSignatureBytes]) {
    // @0x1803667F0: (RCX=key21, RDX=src8, R8=out24); each call reverses the
    // arguments into (RCX=src, RDX=out, R8=seed) of 0x1803669F0.
    encrypt_block(key_material + 0,  src, out + 0);
    encrypt_block(key_material + 7,  src, out + 8);
    encrypt_block(key_material + 14, src, out + 16);
}

void derive_text_key(const char* seed_text,
                     const std::uint8_t fixed_block[kBlockBytes],
                     std::uint8_t out[kKeyMaterialBytes]) {
    std::uint8_t padded[14] = {}; // @0x180366850 stack seed buffer
    std::size_t length = seed_text ? std::strlen(seed_text) : 0;
    if (length > sizeof(padded)) length = sizeof(padded); // cap at 0xE
    if (length > 0) {
        std::memcpy(padded, seed_text, length); // @0x1803668AC (memcpy)
    }
    // Remaining bytes are already zero (@0x1803668C1 memset).

    // @0x1803668C6..0x1803668EA: encrypt the fixed .rdata block twice, first
    // with padded[0..6] and then with padded[7..13].
    encrypt_block(padded,      fixed_block, out + 0);
    encrypt_block(padded + 7,  fixed_block, out + 8);

    // @0x1803668EF..0x1803668F4: trailing five bytes cleared.
    out[16] = 0;
    out[17] = 0;
    out[18] = 0;
    out[19] = 0;
    out[20] = 0;
}

int md4_utf16_key(const char* text, std::uint8_t out[kKeyMaterialBytes]) {
    const std::size_t length = text ? std::strlen(text) : 0;
    if (length >= (std::size_t{1} << 63)) {
        return kHashAllocFailure; // @0x1803669CE: size overflow guard
    }

    std::uint8_t stack_empty = 0;
    const std::uint8_t* buffer = &stack_empty;
    std::uint8_t* heap = nullptr;
    std::size_t byte_length = 0;

    if (length != 0) {
        byte_length = length * 2; // @0x180366964: 2 bytes per input byte
        heap = static_cast<std::uint8_t*>(std::malloc(byte_length));
        if (!heap) {
            return kHashAllocFailure; // @0x1803669CE
        }
        // @0x180366990..0x1803669A3: UTF-16LE widening of each raw byte.
        for (std::size_t i = 0; i < length; ++i) {
            heap[i * 2] = static_cast<std::uint8_t>(text[i]);
            heap[i * 2 + 1] = 0;
        }
        buffer = heap;
    }

    const int result = hash_md4(buffer, byte_length, out); // @0x1803669AE
    if (result == kHashOk) {
        // @0x1803669B9..0x1803669BE: clear trailing five bytes on success.
        out[16] = 0;
        out[17] = 0;
        out[18] = 0;
        out[19] = 0;
        out[20] = 0;
    }

    std::free(heap); // @0x1803669C4 (free is a no-op for null)
    return result;
}

} // namespace open_potassium::signing
