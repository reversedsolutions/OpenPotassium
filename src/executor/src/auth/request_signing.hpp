/*
 * [OpenPotassium] Request signing - reconstructed from B5 Stage-2 Executor DLL
 * Source SHA-256 : 06edf15d861ba1b8d9e1e4040a2549f8e6fd7fcdc7ea3493a668fd464f0a18a3
 * Origin VA      : @0x180368990 (per-byte key parity scrub),
 *                  @0x1803669f0 (DES key transpose + one-block encrypt),
 *                  @0x1803667f0 (three-block DES over a 21-byte key schedule),
 *                  @0x180366850 (14-byte seed string -> two encrypted fixed blocks, 21 bytes),
 *                  @0x180366920 (MD4 over a UTF-16LE widened string -> 21 bytes),
 *                  @0x180368a00 (CryptoAPI CALG_MD4 helper)
 * Confidence     : ALTA (0.99 - Every instruction of 0x1803667f0/6850/6920/69f0/68a00
 *                  recovered; the 0x180368990 transform is closed by the reference
 *                  module-map description and verified over all 256 byte values:
 *                  idempotent, 128 fixed points, odd popcount parity for every output).
 * Pending Blocks : The 8-byte fixed plaintext block at 0x180411F68 is .rdata that the
 *                  surviving corpus does not contain, so it is supplied by the caller
 *                  instead of invented. 0x1803217a0 is a leaf helper outside the .pdata
 *                  index (called with a size_t and returning the 32-bit length passed to
 *                  CryptHashData); it is modelled as a narrowing cast, which is exact
 *                  for every length that can be allocated in practice.
 * Caller         : The only recovered caller is the RakNet handshake/request path:
 *                  FUN_180350a50 (split body at 0x180350ad4) is invoked from
 *                  FUN_18034fab0 @0x18034fc1c and performs, in order:
 *                    derive_text_key([rdi+0x200], fixed_block, stack_key)
 *                    encrypt_three_blocks(stack_key, [rdi+0x688], stack_sig_a)
 *                    md4_utf16_key([rdi+0x200], stack_md4_key)
 *                    encrypt_three_blocks(stack_md4_key, [rdi+0x688], stack_sig_b)
 *                  then packs both 24-byte signatures into the 0x73-tagged frame.
 *                  The frame builder itself is not reconstructed as a standalone
 *                  module in src/, so these primitives are compiled and linked into
 *                  PotassiumExecutor (advapi32 is already linked in CMakeLists.txt).
 *                  The 8-byte plaintext at [rdi+0x688] is the source block encrypted
 *                  by both encrypt_three_blocks calls; the separate .rdata block at
 *                  0x180411F68 is consumed only inside derive_text_key.
 */

#pragma once

#include <cstddef>
#include <cstdint>

namespace open_potassium::signing {

inline constexpr std::size_t kSeedBytes = 7;
inline constexpr std::size_t kBlockBytes = 8;
inline constexpr std::size_t kKeyMaterialBytes = 21;
inline constexpr std::size_t kSignatureBytes = 24;

// @0x180368990: per-byte DES key parity repair. For each byte:
//   r9 = ~(v >> 1) ^ v; repeat 5x: r9 >>= 1; r9 ^= v;
//   result = (r9 & 0x02) ? (v | 0x01) : (v & 0xFE)
// Applied to 8 expanded key bytes before CryptImportKey.
void scrub_key_bytes(std::uint8_t* key, std::size_t length);

// @0x1803669f0 first half: 7 seed bytes -> 8 DES key bytes. Each output byte is
// a sliding window over the seed; the bits that would fall off the top of the
// 7-byte value are discarded. This is a transpose, not a hash.
void expand_key(const std::uint8_t seed[kSeedBytes], std::uint8_t key[kBlockBytes]);

// @0x1803669f0: expands+scrubs the 7-byte seed, imports it as a
// PLAINTEXTKEYBLOB (CALG_DES) and encrypts one 8-byte block. `src` is copied to
// `out` only after CryptImportKey succeeds, then CryptEncrypt runs in place on
// `out`. Returns false only when the provider or key import fails; matching the
// original, the CryptEncrypt return value itself is not checked.
bool encrypt_block(const std::uint8_t seed[kSeedBytes],
                   const std::uint8_t src[kBlockBytes],
                   std::uint8_t out[kBlockBytes]);

// @0x1803667f0: encrypts the same 8-byte plaintext block three times with the
// 7-byte seeds at key_material+0, +7 and +14, writing three 8-byte blocks into
// `out` (24 bytes). Each block is independent; failures leave that block as-is.
void encrypt_three_blocks(const std::uint8_t key_material[kKeyMaterialBytes],
                          const std::uint8_t src[kBlockBytes],
                          std::uint8_t out[kSignatureBytes]);

// @0x180366850: takes a seed string of at most 14 bytes, zero-pads it to 14
// bytes, then encrypts the fixed 8-byte .rdata plaintext block at 0x180411F68
// with the first seven bytes (-> out[0..7]) and with the last seven bytes
// (-> out[8..15]), clearing out[16..20]. `fixed_block` stands in for the .rdata
// constant that is missing from the corpus; `out` must hold 21 bytes.
void derive_text_key(const char* seed_text,
                     const std::uint8_t fixed_block[kBlockBytes],
                     std::uint8_t out[kKeyMaterialBytes]);

// @0x180366920 + @0x180368a00: widens every input byte to a little-endian
// UTF-16 code unit (high byte 0), hashes the raw bytes with CALG_MD4, writes
// the 16-byte digest to out[0..15] and clears out[16..20] on success.
// Returns 0 on success, 2 when the CryptoAPI provider/hash cannot be created,
// and 0x1B (27) when the input is too large or allocation fails, matching the
// original return codes. `out` must hold 21 bytes.
int md4_utf16_key(const char* text, std::uint8_t out[kKeyMaterialBytes]);

} // namespace open_potassium::signing
