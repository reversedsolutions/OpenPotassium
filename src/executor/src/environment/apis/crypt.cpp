#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "../api_modules.hpp"
#include "../luau_internal.hpp"
#include "../../roblox/roblox_types.hpp"

namespace open_potassium::apis {

using namespace open_potassium::luau;
using namespace open_potassium::roblox;

namespace {

inline const LuauTValue* stack_slot_or_null(lua_State* L, int arg_idx) noexcept {
    auto* base = read_field<LuauTValue*>(L, lua_state_offsets::kStackBase);
    auto* top  = read_field<LuauTValue*>(L, lua_state_offsets::kStackTop);
    LuauTValue* slot = base + (arg_idx - 1);
    return (slot < top) ? slot : nullptr;
}

// ============================================================================
// Base64 & Hex codec (Crypto++ Base64Encoder(insertLineBreaks=false) / Decoder / HexEncoder)
// ============================================================================

std::string base64_encode(const uint8_t* data, size_t len) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        const uint32_t b0 = data[i];
        const uint32_t b1 = (i + 1 < len) ? data[i + 1] : 0;
        const uint32_t b2 = (i + 2 < len) ? data[i + 2] : 0;
        const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kAlphabet[(triple >> 18) & 0x3F]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? kAlphabet[(triple >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? kAlphabet[triple & 0x3F] : '=');
    }
    return out;
}

std::string base64_decode(const char* data, size_t len) {
    static constexpr auto kDecTable = []() {
        std::array<int8_t, 256> t{};
        t.fill(-1);
        for (int c = 'A'; c <= 'Z'; ++c) t[c] = static_cast<int8_t>(c - 'A');
        for (int c = 'a'; c <= 'z'; ++c) t[c] = static_cast<int8_t>(c - 'a' + 26);
        for (int c = '0'; c <= '9'; ++c) t[c] = static_cast<int8_t>(c - '0' + 52);
        t['+'] = 62;
        t['/'] = 63;
        return t;
    }();

    std::string out;
    out.reserve((len * 3) / 4);
    uint32_t val = 0;
    int bits = -8;
    for (size_t i = 0; i < len; ++i) {
        const uint8_t c = static_cast<uint8_t>(data[i]);
        if (c == '=') break;
        const int8_t d = kDecTable[c];
        if (d < 0) continue;
        val = (val << 6) | static_cast<uint32_t>(d);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<char>((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

std::string hex_decode(const char* data, size_t len) {
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string out;
    out.reserve(len / 2);
    int hi = -1;
    for (size_t i = 0; i < len; ++i) {
        const int n = nibble(data[i]);
        if (n < 0) continue;
        if (hi < 0) {
            hi = n;
        } else {
            out.push_back(static_cast<char>((hi << 4) | n));
            hi = -1;
        }
    }
    return out;
}

std::string to_lower_hex(const uint8_t* data, size_t len) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(kHex[(data[i] >> 4) & 0x0F]);
        out.push_back(kHex[data[i] & 0x0F]);
    }
    return out;
}

// ============================================================================
// Pure-C++20 SHA-224 + Keccak/SHA3-224/256/384/512 + CNG MD5/SHA1/SHA256/SHA384/SHA512
// Matches all 10 Crypto++ algorithms recovered from 0x18005f620 & 0x180245d80..0x180248ed0
// ============================================================================

enum class HashAlgo : int32_t {
    MD5      = 0,
    SHA1     = 1,
    SHA224   = 2,
    SHA256   = 3,
    SHA384   = 4,
    SHA512   = 5,
    SHA3_224 = 6,
    SHA3_256 = 7,
    SHA3_384 = 8,
    SHA3_512 = 9,
};

// Recovered exact map from static initializer @0x18005f620 (_DAT_1804f47c0)
const std::map<std::string, HashAlgo> g_hash_algo_map = {
    {"md5",      HashAlgo::MD5},
    {"sha1",     HashAlgo::SHA1},
    {"sha224",   HashAlgo::SHA224},
    {"sha256",   HashAlgo::SHA256},
    {"sha384",   HashAlgo::SHA384},
    {"sha512",   HashAlgo::SHA512},
    {"sha3-224", HashAlgo::SHA3_224},
    {"sha3_224", HashAlgo::SHA3_224},
    {"sha3-256", HashAlgo::SHA3_256},
    {"sha3_256", HashAlgo::SHA3_256},
    {"sha3-384", HashAlgo::SHA3_384},
    {"sha3_384", HashAlgo::SHA3_384},
    {"sha3-512", HashAlgo::SHA3_512},
    {"sha3_512", HashAlgo::SHA3_512},
};

inline uint32_t rotr32(uint32_t x, unsigned n) noexcept { return (x >> n) | (x << (32 - n)); }
inline uint64_t rotl64(uint64_t x, unsigned n) noexcept { return (x << n) | (x >> (64 - n)); }

std::vector<uint8_t> sha224_raw(const uint8_t* msg, size_t len) {
    static constexpr uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2,
    };
    uint32_t h[8] = {
        0xc1059ed8, 0x367cd507, 0x3070dd17, 0xf70e5939,
        0xffc00b31, 0x68581511, 0x64f98fa7, 0xbefa4fa4,
    };
    const uint64_t bit_len = static_cast<uint64_t>(len) * 8ULL;
    const size_t pad_len = ((len + 9 + 63) / 64) * 64;
    std::vector<uint8_t> buf(pad_len, 0);
    if (len) std::memcpy(buf.data(), msg, len);
    buf[len] = 0x80;
    for (int i = 0; i < 8; ++i) {
        buf[pad_len - 1 - i] = static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFF);
    }

    for (size_t off = 0; off < pad_len; off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            const uint8_t* p = buf.data() + off + i * 4;
            w[i] = (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
                   (static_cast<uint32_t>(p[2]) << 8)  |  static_cast<uint32_t>(p[3]);
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            const uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    std::vector<uint8_t> digest(28);
    for (int i = 0; i < 7; ++i) {
        digest[i * 4 + 0] = static_cast<uint8_t>((h[i] >> 24) & 0xFF);
        digest[i * 4 + 1] = static_cast<uint8_t>((h[i] >> 16) & 0xFF);
        digest[i * 4 + 2] = static_cast<uint8_t>((h[i] >> 8) & 0xFF);
        digest[i * 4 + 3] = static_cast<uint8_t>(h[i] & 0xFF);
    }
    return digest;
}

void keccak_f1600(uint64_t s[25]) noexcept {
    static constexpr uint64_t RC[24] = {
        0x0000000000000001ULL,0x0000000000008082ULL,0x800000000000808aULL,0x8000000080008000ULL,
        0x000000000000808bULL,0x0000000080000001ULL,0x8000000080008081ULL,0x8000000000008009ULL,
        0x000000000000008aULL,0x0000000000000088ULL,0x0000000080008009ULL,0x000000008000000aULL,
        0x000000008000808bULL,0x800000000000008bULL,0x8000000000008089ULL,0x8000000000008003ULL,
        0x8000000000008002ULL,0x8000000000000080ULL,0x000000000000800aULL,0x800000008000000aULL,
        0x8000000080008081ULL,0x8000000000008080ULL,0x0000000080000001ULL,0x8000000080008008ULL,
    };
    static constexpr unsigned RHO[24] = {
        1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44
    };
    static constexpr unsigned PI[24] = {
        10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1
    };

    for (int r = 0; r < 24; ++r) {
        uint64_t bc[5];
        for (int i = 0; i < 5; ++i) bc[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
        for (int i = 0; i < 5; ++i) {
            const uint64_t t = bc[(i + 4) % 5] ^ rotl64(bc[(i + 1) % 5], 1);
            for (int j = 0; j < 25; j += 5) s[j + i] ^= t;
        }
        uint64_t t = s[1];
        for (int i = 0; i < 24; ++i) {
            const unsigned j = PI[i];
            const uint64_t tmp = s[j];
            s[j] = rotl64(t, RHO[i]);
            t = tmp;
        }
        for (int j = 0; j < 25; j += 5) {
            for (int i = 0; i < 5; ++i) bc[i] = s[j + i];
            for (int i = 0; i < 5; ++i) s[j + i] ^= (~bc[(i + 1) % 5]) & bc[(i + 2) % 5];
        }
        s[0] ^= RC[r];
    }
}

std::vector<uint8_t> sha3_raw(const uint8_t* msg, size_t len, size_t digest_bytes) {
    const size_t rate = 200 - 2 * digest_bytes;
    uint64_t state[25] = {};
    auto* bytes = reinterpret_cast<uint8_t*>(state);

    size_t pos = 0;
    while (len > 0) {
        const size_t chunk = (std::min)(len, rate - pos);
        for (size_t i = 0; i < chunk; ++i) bytes[pos + i] ^= msg[i];
        msg += chunk;
        len -= chunk;
        pos += chunk;
        if (pos == rate) {
            keccak_f1600(state);
            pos = 0;
        }
    }
    bytes[pos] ^= 0x06;
    bytes[rate - 1] ^= 0x80;
    keccak_f1600(state);

    std::vector<uint8_t> out(digest_bytes);
    std::memcpy(out.data(), bytes, digest_bytes);
    return out;
}

std::vector<uint8_t> bcrypt_hash_raw(const wchar_t* alg_id, const uint8_t* msg, size_t len) {
    std::vector<uint8_t> out;
    BCRYPT_ALG_HANDLE h_alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&h_alg, alg_id, nullptr, 0) != 0) return out;

    DWORD hash_len = 0, cb = 0;
    if (BCryptGetProperty(h_alg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hash_len), sizeof(hash_len), &cb, 0) == 0) {
        BCRYPT_HASH_HANDLE h_hash = nullptr;
        if (BCryptCreateHash(h_alg, &h_hash, nullptr, 0, nullptr, 0, 0) == 0) {
            if (len == 0 || BCryptHashData(h_hash, const_cast<PUCHAR>(msg), static_cast<ULONG>(len), 0) == 0) {
                out.resize(hash_len);
                if (BCryptFinishHash(h_hash, out.data(), hash_len, 0) != 0) {
                    out.clear();
                }
            }
            BCryptDestroyHash(h_hash);
        }
    }
    BCryptCloseAlgorithmProvider(h_alg, 0);
    return out;
}

size_t hash_block_size(HashAlgo algo) noexcept {
    switch (algo) {
        case HashAlgo::MD5:
        case HashAlgo::SHA1:
        case HashAlgo::SHA224:
        case HashAlgo::SHA256:   return 64;
        case HashAlgo::SHA384:
        case HashAlgo::SHA512:   return 128;
        case HashAlgo::SHA3_224: return 144;
        case HashAlgo::SHA3_256: return 136;
        case HashAlgo::SHA3_384: return 104;
        case HashAlgo::SHA3_512: return 72;
    }
    return 64;
}

std::vector<uint8_t> compute_hash_raw(HashAlgo algo, const uint8_t* msg, size_t len) {
    switch (algo) {
        case HashAlgo::MD5:      return bcrypt_hash_raw(BCRYPT_MD5_ALGORITHM, msg, len);
        case HashAlgo::SHA1:     return bcrypt_hash_raw(BCRYPT_SHA1_ALGORITHM, msg, len);
        case HashAlgo::SHA224:   return sha224_raw(msg, len);
        case HashAlgo::SHA256:   return bcrypt_hash_raw(BCRYPT_SHA256_ALGORITHM, msg, len);
        case HashAlgo::SHA384:   return bcrypt_hash_raw(BCRYPT_SHA384_ALGORITHM, msg, len);
        case HashAlgo::SHA512:   return bcrypt_hash_raw(BCRYPT_SHA512_ALGORITHM, msg, len);
        case HashAlgo::SHA3_224: return sha3_raw(msg, len, 28);
        case HashAlgo::SHA3_256: return sha3_raw(msg, len, 32);
        case HashAlgo::SHA3_384: return sha3_raw(msg, len, 48);
        case HashAlgo::SHA3_512: return sha3_raw(msg, len, 64);
    }
    return {};
}

std::vector<uint8_t> compute_hmac_raw(HashAlgo algo, const uint8_t* key, size_t key_len,
                                      const uint8_t* msg, size_t msg_len) {
    const size_t bs = hash_block_size(algo);
    std::vector<uint8_t> k_block(bs, 0);
    if (key_len > bs) {
        auto hashed_key = compute_hash_raw(algo, key, key_len);
        std::memcpy(k_block.data(), hashed_key.data(), (std::min)(hashed_key.size(), bs));
    } else if (key_len > 0) {
        std::memcpy(k_block.data(), key, key_len);
    }

    std::vector<uint8_t> inner(bs + msg_len);
    for (size_t i = 0; i < bs; ++i) inner[i] = static_cast<uint8_t>(k_block[i] ^ 0x36);
    if (msg_len > 0) std::memcpy(inner.data() + bs, msg, msg_len);
    auto inner_digest = compute_hash_raw(algo, inner.data(), inner.size());

    std::vector<uint8_t> outer(bs + inner_digest.size());
    for (size_t i = 0; i < bs; ++i) outer[i] = static_cast<uint8_t>(k_block[i] ^ 0x5C);
    std::memcpy(outer.data() + bs, inner_digest.data(), inner_digest.size());
    return compute_hash_raw(algo, outer.data(), outer.size());
}

// ============================================================================
// AES-128/192/256 via Windows CNG (CBC, CFB, CTR, OFB, ECB, GCM)
// ============================================================================

bool aes_ecb_block(BCRYPT_KEY_HANDLE h_key, const uint8_t in[16], uint8_t out[16]) noexcept {
    ULONG cb = 0;
    return BCryptEncrypt(h_key, const_cast<PUCHAR>(in), 16, nullptr, nullptr, 0, out, 16, &cb, 0) == 0;
}

bool aes_cng_crypt_chaining(const std::string& key, const std::string& iv,
                            const std::string& input, const wchar_t* chain_mode,
                            bool encrypt, bool use_pkcs7, std::string& output) {
    BCRYPT_ALG_HANDLE h_alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&h_alg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0) return false;

    const ULONG mode_cb = static_cast<ULONG>((std::wcslen(chain_mode) + 1) * sizeof(wchar_t));
    if (BCryptSetProperty(h_alg, BCRYPT_CHAINING_MODE,
                          reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(chain_mode)), mode_cb, 0) != 0) {
        BCryptCloseAlgorithmProvider(h_alg, 0);
        return false;
    }

    BCRYPT_KEY_HANDLE h_key = nullptr;
    if (BCryptGenerateSymmetricKey(h_alg, &h_key, nullptr, 0,
                                   reinterpret_cast<PUCHAR>(const_cast<char*>(key.data())),
                                   static_cast<ULONG>(key.size()), 0) != 0) {
        BCryptCloseAlgorithmProvider(h_alg, 0);
        return false;
    }

    std::vector<uint8_t> iv_copy;
    PUCHAR iv_ptr = nullptr;
    ULONG iv_len = 0;
    if (std::wcscmp(chain_mode, BCRYPT_CHAIN_MODE_ECB) != 0) {
        iv_copy.assign(16, 0);
        if (!iv.empty()) {
            std::memcpy(iv_copy.data(), iv.data(), (std::min)(iv.size(), static_cast<size_t>(16)));
        }
        iv_ptr = iv_copy.data();
        iv_len = 16;
    }

    const ULONG flags = use_pkcs7 ? BCRYPT_BLOCK_PADDING : 0;
    ULONG out_len = 0;
    NTSTATUS st = 0;
    if (encrypt) {
        st = BCryptEncrypt(h_key, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                           static_cast<ULONG>(input.size()), nullptr, iv_ptr, iv_len,
                           nullptr, 0, &out_len, flags);
        if (st == 0) {
            output.resize(out_len);
            if (iv_ptr) {
                iv_copy.assign(16, 0);
                if (!iv.empty()) std::memcpy(iv_copy.data(), iv.data(), (std::min)(iv.size(), static_cast<size_t>(16)));
            }
            st = BCryptEncrypt(h_key, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                               static_cast<ULONG>(input.size()), nullptr, iv_ptr, iv_len,
                               reinterpret_cast<PUCHAR>(output.data()), out_len, &out_len, flags);
            if (st == 0) output.resize(out_len);
        }
    } else {
        st = BCryptDecrypt(h_key, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                           static_cast<ULONG>(input.size()), nullptr, iv_ptr, iv_len,
                           nullptr, 0, &out_len, flags);
        if (st == 0) {
            output.resize(out_len);
            if (iv_ptr) {
                iv_copy.assign(16, 0);
                if (!iv.empty()) std::memcpy(iv_copy.data(), iv.data(), (std::min)(iv.size(), static_cast<size_t>(16)));
            }
            st = BCryptDecrypt(h_key, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                               static_cast<ULONG>(input.size()), nullptr, iv_ptr, iv_len,
                               reinterpret_cast<PUCHAR>(output.data()), out_len, &out_len, flags);
            if (st == 0) output.resize(out_len);
        }
    }

    BCryptDestroyKey(h_key);
    BCryptCloseAlgorithmProvider(h_alg, 0);
    return st == 0;
}

// Stream modes (CTR, OFB, full-block CFB) implemented directly over AES-ECB keystream
bool aes_stream_mode(const std::string& key, const std::string& iv,
                     const std::string& input, const std::string& mode,
                     bool encrypt, std::string& output) {
    BCRYPT_ALG_HANDLE h_alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&h_alg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0) return false;

    const ULONG mode_cb = static_cast<ULONG>((std::wcslen(BCRYPT_CHAIN_MODE_ECB) + 1) * sizeof(wchar_t));
    if (BCryptSetProperty(h_alg, BCRYPT_CHAINING_MODE,
                          reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_ECB)), mode_cb, 0) != 0) {
        BCryptCloseAlgorithmProvider(h_alg, 0);
        return false;
    }

    BCRYPT_KEY_HANDLE h_key = nullptr;
    if (BCryptGenerateSymmetricKey(h_alg, &h_key, nullptr, 0,
                                   reinterpret_cast<PUCHAR>(const_cast<char*>(key.data())),
                                   static_cast<ULONG>(key.size()), 0) != 0) {
        BCryptCloseAlgorithmProvider(h_alg, 0);
        return false;
    }

    uint8_t state[16] = {};
    if (!iv.empty()) {
        std::memcpy(state, iv.data(), (std::min)(iv.size(), static_cast<size_t>(16)));
    }

    output.resize(input.size());
    bool ok = true;
    for (size_t off = 0; off < input.size(); off += 16) {
        uint8_t keystream[16] = {};
        if (!aes_ecb_block(h_key, state, keystream)) {
            ok = false;
            break;
        }
        const size_t chunk = (std::min)(static_cast<size_t>(16), input.size() - off);
        for (size_t i = 0; i < chunk; ++i) {
            output[off + i] = static_cast<char>(static_cast<uint8_t>(input[off + i]) ^ keystream[i]);
        }

        if (mode == "CTR") {
            // Big-endian 128-bit counter increment (matches Crypto++ CTR_Mode)
            for (int b = 15; b >= 0; --b) {
                if (++state[b] != 0) break;
            }
        } else if (mode == "OFB") {
            std::memcpy(state, keystream, 16);
        } else if (mode == "CFB") {
            if (encrypt) {
                std::memcpy(state, output.data() + off, chunk);
            } else {
                std::memcpy(state, input.data() + off, chunk);
            }
        }
    }

    BCryptDestroyKey(h_key);
    BCryptCloseAlgorithmProvider(h_alg, 0);
    return ok;
}

bool aes_gcm_crypt(const std::string& key, const std::string& iv,
                   const std::string& input, bool encrypt, std::string& output) {
    BCRYPT_ALG_HANDLE h_alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&h_alg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0) return false;

    const ULONG mode_cb = static_cast<ULONG>((std::wcslen(BCRYPT_CHAIN_MODE_GCM) + 1) * sizeof(wchar_t));
    if (BCryptSetProperty(h_alg, BCRYPT_CHAINING_MODE,
                          reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)), mode_cb, 0) != 0) {
        BCryptCloseAlgorithmProvider(h_alg, 0);
        return false;
    }

    BCRYPT_KEY_HANDLE h_key = nullptr;
    if (BCryptGenerateSymmetricKey(h_alg, &h_key, nullptr, 0,
                                   reinterpret_cast<PUCHAR>(const_cast<char*>(key.data())),
                                   static_cast<ULONG>(key.size()), 0) != 0) {
        BCryptCloseAlgorithmProvider(h_alg, 0);
        return false;
    }

    NTSTATUS st = 0;
    if (encrypt) {
        uint8_t tag[16] = {};
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = reinterpret_cast<PUCHAR>(const_cast<char*>(iv.data()));
        info.cbNonce = static_cast<ULONG>(iv.size());
        info.pbTag   = tag;
        info.cbTag   = sizeof(tag);

        output.resize(input.size() + sizeof(tag));
        ULONG out_len = 0;
        st = BCryptEncrypt(h_key, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                           static_cast<ULONG>(input.size()), &info, nullptr, 0,
                           reinterpret_cast<PUCHAR>(output.data()), static_cast<ULONG>(input.size()),
                           &out_len, 0);
        if (st == 0) {
            std::memcpy(output.data() + input.size(), tag, sizeof(tag));
        }
    } else {
        const size_t ct_len = input.size() - 16;
        uint8_t tag[16] = {};
        std::memcpy(tag, input.data() + ct_len, 16);

        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = reinterpret_cast<PUCHAR>(const_cast<char*>(iv.data()));
        info.cbNonce = static_cast<ULONG>(iv.size());
        info.pbTag   = tag;
        info.cbTag   = sizeof(tag);

        output.resize(ct_len);
        ULONG out_len = 0;
        st = BCryptDecrypt(h_key, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())),
                           static_cast<ULONG>(ct_len), &info, nullptr, 0,
                           reinterpret_cast<PUCHAR>(output.data()), static_cast<ULONG>(ct_len),
                           &out_len, 0);
    }

    BCryptDestroyKey(h_key);
    BCryptCloseAlgorithmProvider(h_alg, 0);
    return st == 0;
}

// Random alphanumeric generator (@0x180244350, charset from @0x180060160)
std::string generate_random_alnum_bytes(int count) {
    static constexpr const char kCharset[] =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZbcdefghijklmnopqrstuvwxyz";
    const size_t mod_len = std::strlen(kCharset) - 1;
    std::string out;
    out.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        out.push_back(kCharset[static_cast<size_t>(std::rand()) % mod_len]);
    }
    return out;
}

} // namespace

// 0x18023e2f0
int crypt_encrypt(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 2, LUA_TSTRING);
    }

    size_t data_len = 0, key_len = 0;
    const char* data_ptr = lua_tolstring(L, 1, &data_len);
    if (!data_ptr) luaL_typeerrorL(L, 1, LUA_TSTRING);
    const char* key_ptr  = lua_tolstring(L, 2, &key_len);
    if (!key_ptr) luaL_typeerrorL(L, 2, LUA_TSTRING);

    // Base64-decode key; if decoded length is 48 (0x30), fallback to hex-decoding the original key arg.
    std::string decoded_key = base64_decode(key_ptr, key_len);
    if (decoded_key.size() == 48) {
        decoded_key = hex_decode(key_ptr, key_len);
    }
    if (decoded_key.size() != 16 && decoded_key.size() != 24 && decoded_key.size() != 32) {
        luaL_error(L, "Key must be 16/24/32 bytes, given: %i", static_cast<int>(decoded_key.size()));
    }

    // Arg 3 (optional IV): if omitted or nil, generate 16 random bytes using mt19937 seeded from random_device.
    std::string iv;
    const LuauTValue* arg3 = stack_slot_or_null(L, 3);
    const bool iv_omitted = (!arg3 || arg3->tt <= LUA_TNIL);
    if (iv_omitted) {
        iv.resize(16);
        std::random_device rd;
        std::mt19937 rng(rd());
        std::uniform_int_distribution<int> dist(0, 255);
        for (char& c : iv) c = static_cast<char>(dist(rng));
    } else {
        size_t iv_len = 0;
        const char* iv_ptr = lua_tolstring(L, 3, &iv_len);
        if (!iv_ptr) luaL_typeerrorL(L, 3, LUA_TSTRING);
        iv = base64_decode(iv_ptr, iv_len);
    }

    // Arg 4 (optional mode, default "CBC"), uppercased.
    std::string mode = "CBC";
    const LuauTValue* arg4 = stack_slot_or_null(L, 4);
    if (arg4 && arg4->tt > LUA_TNIL) {
        const char* mode_ptr = lua_tolstring(L, 4, nullptr);
        if (!mode_ptr) luaL_typeerrorL(L, 4, LUA_TSTRING);
        mode = mode_ptr;
    }
    for (char& c : mode) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    const std::string plaintext(data_ptr, data_len);
    std::string ciphertext;

    if (mode == "CBC") {
        aes_cng_crypt_chaining(decoded_key, iv, plaintext, BCRYPT_CHAIN_MODE_CBC, true, true, ciphertext);
    } else if (mode == "CFB") {
        aes_stream_mode(decoded_key, iv, plaintext, "CFB", true, ciphertext);
    } else if (mode == "CTR") {
        aes_stream_mode(decoded_key, iv, plaintext, "CTR", true, ciphertext);
    } else if (mode == "OFB") {
        aes_stream_mode(decoded_key, iv, plaintext, "OFB", true, ciphertext);
    } else if (mode == "ECB") {
        aes_cng_crypt_chaining(decoded_key, iv, plaintext, BCRYPT_CHAIN_MODE_ECB, true, true, ciphertext);
    } else if (mode == "GCM") {
        if (iv_omitted) {
            // Re-generate 12-byte GCM nonce when IV was not provided (@0x180240415..0x180240505).
            iv.resize(12);
            std::random_device rd;
            std::mt19937 rng(rd());
            std::uniform_int_distribution<int> dist(0, 255);
            for (char& c : iv) c = static_cast<char>(dist(rng));
        }
        if (iv.empty()) {
            luaL_error(L, "IV must be non-empty for GCM");
        }
        aes_gcm_crypt(decoded_key, iv, plaintext, true, ciphertext);
    } else {
        luaL_error(L, "'%s' is not a supported decryption mode", mode.c_str());
    }

    const std::string ct_b64 = base64_encode(reinterpret_cast<const uint8_t*>(ciphertext.data()), ciphertext.size());
    const std::string iv_b64 = base64_encode(reinterpret_cast<const uint8_t*>(iv.data()), iv.size());
    lua_pushlstring(L, ct_b64.data(), ct_b64.size());
    lua_pushlstring(L, iv_b64.data(), iv_b64.size());
    return 2;
}

// 0x180240f80
int crypt_decrypt(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) luaL_typeerrorL(L, 1, LUA_TSTRING);
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) luaL_typeerrorL(L, 2, LUA_TSTRING);
    const LuauTValue* arg3 = stack_slot_or_null(L, 3);
    if (!arg3 || arg3->tt != LUA_TSTRING) luaL_typeerrorL(L, 3, LUA_TSTRING);

    size_t ct_len = 0, key_len = 0, iv_len = 0;
    const char* ct_ptr  = lua_tolstring(L, 1, &ct_len);
    if (!ct_ptr) luaL_typeerrorL(L, 1, LUA_TSTRING);
    const char* key_ptr = lua_tolstring(L, 2, &key_len);
    if (!key_ptr) luaL_typeerrorL(L, 2, LUA_TSTRING);
    const char* iv_ptr  = lua_tolstring(L, 3, &iv_len);
    if (!iv_ptr) luaL_typeerrorL(L, 3, LUA_TSTRING);

    std::string mode = "CBC";
    const LuauTValue* arg4 = stack_slot_or_null(L, 4);
    if (arg4 && arg4->tt > LUA_TNIL) {
        const char* mode_ptr = lua_tolstring(L, 4, nullptr);
        if (!mode_ptr) luaL_typeerrorL(L, 4, LUA_TSTRING);
        mode = mode_ptr;
    }
    for (char& c : mode) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    const std::string decoded_ct  = base64_decode(ct_ptr, ct_len);
    const std::string decoded_key = base64_decode(key_ptr, key_len);
    const std::string decoded_iv  = base64_decode(iv_ptr, iv_len);

    if (decoded_key.size() != 16 && decoded_key.size() != 24 && decoded_key.size() != 32) {
        luaL_error(L, "Key must be 16/24/32 bytes, given: %i", static_cast<int>(decoded_key.size()));
    }

    std::string plaintext;

    if (mode == "CBC") {
        if (decoded_ct.empty() || (decoded_ct.size() & 0x0F) != 0) {
            luaL_error(L, "ciphertext length must be a non-zero multiple of 16");
        }
        // Raw decrypt without CNG auto-unpadding so we validate PKCS#7 padding identically to B5 (@0x1802419a8).
        aes_cng_crypt_chaining(decoded_key, decoded_iv, decoded_ct, BCRYPT_CHAIN_MODE_CBC, false, false, plaintext);
        if (plaintext.empty()) {
            luaL_error(L, "bad PKCS padding");
        }
        const uint8_t pad = static_cast<uint8_t>(plaintext.back());
        if (pad < 1 || pad > 16 || pad > plaintext.size()) {
            luaL_error(L, "bad PKCS padding");
        }
        for (size_t i = plaintext.size() - pad; i < plaintext.size(); ++i) {
            if (static_cast<uint8_t>(plaintext[i]) != pad) {
                luaL_error(L, "bad PKCS padding");
            }
        }
        plaintext.resize(plaintext.size() - pad);
    } else if (mode == "CFB") {
        aes_stream_mode(decoded_key, decoded_iv, decoded_ct, "CFB", false, plaintext);
    } else if (mode == "CTR") {
        aes_stream_mode(decoded_key, decoded_iv, decoded_ct, "CTR", false, plaintext);
    } else if (mode == "OFB") {
        aes_stream_mode(decoded_key, decoded_iv, decoded_ct, "OFB", false, plaintext);
    } else if (mode == "ECB") {
        aes_cng_crypt_chaining(decoded_key, decoded_iv, decoded_ct, BCRYPT_CHAIN_MODE_ECB, false, true, plaintext);
    } else if (mode == "GCM") {
        if (decoded_iv.empty()) {
            luaL_error(L, "IV must be non-empty for GCM");
        }
        if (decoded_ct.size() < 16) {
            luaL_error(L, "ciphertext too short for GCM tag");
        }
        if (!aes_gcm_crypt(decoded_key, decoded_iv, decoded_ct, false, plaintext)) {
            luaL_error(L, "GCM authentication failed");
        }
    } else {
        luaL_error(L, "'%s' is not a supported decryption mode", mode.c_str());
    }

    lua_pushlstring(L, plaintext.data(), plaintext.size());
    return 1;
}

// 0x180243df0
int crypt_hash(lua_State* L) {
    size_t data_len = 0, algo_len = 0;
    const char* data_ptr = lua_tolstring(L, 1, &data_len);
    if (!data_ptr) luaL_typeerrorL(L, 1, LUA_TSTRING);
    const char* algo_ptr = lua_tolstring(L, 2, &algo_len);
    if (!algo_ptr) luaL_typeerrorL(L, 2, LUA_TSTRING);

    std::string algo_name(algo_ptr, algo_len);
    for (char& c : algo_name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    auto it = g_hash_algo_map.find(algo_name);
    if (it == g_hash_algo_map.end()) {
        luaL_argerror(L, 1, "invalid hash algorithm");
    }

    const auto digest = compute_hash_raw(it->second, reinterpret_cast<const uint8_t*>(data_ptr), data_len);
    if (digest.empty()) {
        luaL_argerror(L, 1, "invalid hash algorithm");
    }

    const std::string hex = to_lower_hex(digest.data(), digest.size());
    lua_pushlstring(L, hex.data(), hex.size());
    return 1;
}

// 0x180244560
int crypt_generatebytes(lua_State* L) {
    const int size = luaL_checkinteger(L, 1);
    if (size > 1024) {
        luaL_argerror(L, 1, "exceeded maximum size");
    }
    if (size < 0) {
        luaL_argerror(L, 1, "negative size specified");
    }

    const std::string raw = generate_random_alnum_bytes(size);
    const std::string encoded = base64_encode(reinterpret_cast<const uint8_t*>(raw.data()), raw.size());
    lua_pushlstring(L, encoded.data(), encoded.size());
    return 1;
}

// 0x1802447c0
int crypt_generatekey(lua_State* L) {
    const std::string raw = generate_random_alnum_bytes(32);
    const std::string encoded = base64_encode(reinterpret_cast<const uint8_t*>(raw.data()), raw.size());
    lua_pushlstring(L, encoded.data(), encoded.size());
    return 1;
}

// 0x180244860
int crypt_base64encode(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    size_t len = 0;
    const char* data = lua_tolstring(L, 1, &len);
    const std::string encoded = base64_encode(reinterpret_cast<const uint8_t*>(data), len);
    lua_pushlstring(L, encoded.data(), encoded.size());
    return 1;
}

// 0x180244a30
int crypt_base64decode(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    size_t len = 0;
    const char* data = lua_tolstring(L, 1, &len);
    const std::string decoded = base64_decode(data, len);
    lua_pushlstring(L, decoded.data(), decoded.size());
    return 1;
}

// 0x180244c10
int lz4compress(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }

    size_t src_len = 0;
    const char* src = lua_tolstring(L, 1, &src_len);
    const uint32_t src_size = static_cast<uint32_t>(src_len);
    const int dst_cap = (src_size <= 0x7E000000U)
        ? static_cast<int>(src_size + (src_size / 255U) + 16U)
        : 0;

    std::string out(static_cast<size_t>(dst_cap), '\0');
    const int written = lz4_compress_default(src, out.data(), static_cast<int>(src_size), dst_cap);
    out.resize(written > 0 ? static_cast<size_t>(written) : 0);
    lua_pushlstring(L, out.data(), out.size());
    return 1;
}

// 0x180244d50
int lz4decompress(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) {
        luaL_typeerrorL(L, 1, LUA_TSTRING);
    }
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TNUMBER) {
        luaL_typeerrorL(L, 2, LUA_TNUMBER);
    }

    size_t comp_len = 0;
    const char* comp = lua_tolstring(L, 1, &comp_len);
    const int dst_size = lua_tointegerx(L, 2, nullptr);

    std::string out(dst_size > 0 ? static_cast<size_t>(dst_size) : 0, '\0');
    lz4_decompress_safe(comp, out.data(), static_cast<int>(comp_len), dst_size);
    lua_pushlstring(L, out.data(), out.size());
    return 1;
}

// 0x180244e90
int crypt_random(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    const int size = (!arg1 || arg1->tt <= LUA_TNIL) ? 1024 : luaL_checkinteger(L, 1);

    if (size > 1024) {
        luaL_argerror(L, 1, "exceeded maximum size");
    }
    if (size < 0) {
        luaL_argerror(L, 1, "negative size specified");
    }

    std::string out(static_cast<size_t>(size), '\0');
    const NTSTATUS status = BCryptGenRandom(
        nullptr,
        reinterpret_cast<PUCHAR>(out.data()),
        static_cast<ULONG>(size),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (status != 0) {
        luaL_error(L, "random generation failed");
    }

    lua_pushlstring(L, out.data(), out.size());
    return 1;
}

// 0x1802452f0
int crypt_hmac(lua_State* L) {
    const LuauTValue* arg1 = stack_slot_or_null(L, 1);
    if (!arg1 || arg1->tt != LUA_TSTRING) luaL_typeerrorL(L, 1, LUA_TSTRING);
    const LuauTValue* arg2 = stack_slot_or_null(L, 2);
    if (!arg2 || arg2->tt != LUA_TSTRING) luaL_typeerrorL(L, 2, LUA_TSTRING);
    const LuauTValue* arg3 = stack_slot_or_null(L, 3);
    if (!arg3 || arg3->tt != LUA_TSTRING) luaL_typeerrorL(L, 3, LUA_TSTRING);

    const char* key_ptr = lua_tolstring(L, 1, nullptr);
    size_t data_len = 0;
    const char* data_ptr = lua_tolstring(L, 2, &data_len);
    const char* algo_ptr = lua_tolstring(L, 3, nullptr);

    std::string algo_name(algo_ptr);
    for (char& c : algo_name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    auto it = g_hash_algo_map.find(algo_name);
    if (it == g_hash_algo_map.end()) {
        luaL_argerror(L, 3, "invalid hash algorithm");
    }

    const auto mac = compute_hmac_raw(
        it->second,
        reinterpret_cast<const uint8_t*>(key_ptr), std::strlen(key_ptr),
        reinterpret_cast<const uint8_t*>(data_ptr), data_len);
    if (mac.empty()) {
        luaL_argerror(L, 3, "invalid hash algorithm");
    }

    const std::string b64 = base64_encode(mac.data(), mac.size());
    lua_pushlstring(L, b64.data(), b64.size());
    return 1;
}

} // namespace open_potassium::apis
