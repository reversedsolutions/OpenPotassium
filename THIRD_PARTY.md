# Third-party components and provenance

OpenPotassium source is MIT-licensed (see `LICENSE`). This file records the
licenses of the bundled dependencies and the provenance of recovered data.
Full license texts live in `third_party/<component>/` and in `LICENSES/`.

## Vendored libraries (`third_party/`)

| Component | Version | License | License file |
|---|---|---|---|
| Crypto++ | 8.9.0 | Boost Software License 1.0 | `third_party/cryptopp/License.txt` |
| Dear ImGui (docking) | 1.91.6-docking | MIT | `third_party/imgui-1.91.6-docking/LICENSE.txt` |
| ImGuiColorTextEdit | pinned | MIT | `third_party/imgui-colortextedit/LICENSE` |
| IXWebSocket | 11.4.6 | BSD-3-Clause | `third_party/ixwebsocket-11.4.6/LICENSE.txt` |
| mbedTLS | 3.6.2 | Apache-2.0 OR GPL-2.0-or-later | `third_party/mbedtls-3.6.2/LICENSE` |
| Luau | 0.747 | MIT | `third_party/luau-0.747/LICENSE.txt` |
| mimalloc | 2.1.7 | MIT | `third_party/mimalloc-2.1.7/LICENSE` |
| zstd | 1.5.7 | BSD-3-Clause (plus GPLv2 for CLI) | `third_party/zstd-1.5.7/LICENSE` |
| zlib | 1.3.1 | zlib | `third_party/zlib-1.3.1/LICENSE` |
| nlohmann/json | 3.12.0 | MIT | `third_party/nlohmann/LICENSE` |
| cpp-httplib | vendored header | MIT | `third_party/cpp-httplib/LICENSE` |
| LPeg | 1.1.0 | MIT | `third_party/lpeg-1.1.0/LICENSE` |
| Lua | 5.1.5 | MIT | `third_party/lua-5.1.5/LICENSE.txt` |

Upstream test vectors under `third_party/cryptopp/TestData`, `third_party/`
documentation folders and similar files remain under the respective component's
license; they are not required to build the project.

Rust and npm dependencies listed in `src/tauri/Cargo.lock`,
`src/decompiler/Cargo.lock`, `src/decompiler/crates/*/Cargo.toml` and
`package-lock.json` are downloaded from their registries at build time and keep
their own licenses (MIT, Apache-2.0, BSD, ISC, etc.).

## Code and assets derived from open-source projects

Full license texts are in `LICENSES/`.

- **KDMapper** (TheCruZ, MIT) — `LICENSES/kdmapper-MIT.txt`. The injector's
  manual-mapping and trace-cleaning logic in `src/injector/src/kdmapper.cpp`
  follows KDMapper, including its recovered byte signatures.
- **medal / luau-lifter** (Jujhar Singh, Mathias Pedersen, MIT) —
  `LICENSES/medal-MIT.txt`. `src/decompiler/` reconstructs the medal Rust
  workspace and its Luau lifter.
- **MoonScript** (Leaf Corcoran, MIT) — `LICENSES/moonscript-MIT.txt`.
  `src/tauri/native/moonscript/` is the embedded MoonScript compiler.
- **DexSerializer** (LorekeeperZinnia, MIT) — `LICENSES/DexSerializer-MIT.txt`.
  `src/executor/src/lua/saveinstance.lua` is the serializer embedded in the
  original executor, derived from DexSerializer and carrying the MIT notice in
  its header.
- **Lucide Icons** (ISC) and **Feather** icons (Cole Bemis, MIT) —
  `LICENSES/Lucide-ISC.txt`. The icon path data embedded in
  `src/frontend/components/AppIcon.vue` comes from Lucide/Feather.
- **Fonts** (JetBrains Mono, Rubik, Noto Color Emoji) — SIL OFL 1.1,
  `LICENSES/OFL-1.1.txt`. See `src/frontend/assets/ASSETS.txt`.
- **SVG/PNG/JPG artwork and Tauri window icons** — original MIT-licensed
  placeholders generated for this repository (see `src/frontend/assets/ASSETS.txt`);
  they are not copies of the original application's unlicensed artwork.

## Project branding

- `assets/banner.png` — Reversed Solutions banner supplied by the project
  author for this repository.

## Recovered factual data

- `src/executor/src/roblox/class_tables.cpp`, `class_icons.cpp`, `src/tauri/defs/potassium.d.luau`
  and `src/tauri/defs/globalTypes.d.luau` contain factual Roblox API names,
  signatures, class/property/method tables and autocomplete metadata recovered
  by static analysis. They contain no implementation code.
- `src/executor/src/lua/copypath.lua` is a clean-room readable rewrite that
  preserves the behaviour of the tiny path-formatting script embedded at
  `0x18008f4e0`; it is covered by the project MIT license.
- `src/driver/` and `src/injector/src/embedded_drivers.cpp`'s
  `g_EmbeddedPotassiumDriver` (regenerated with
  `tools/regen_embedded_potassium.py` from `src/driver/`) are source-first and
  covered by the project MIT license.

## Not redistributed (proprietary or unlicensed original material)

- **Intel `iqvw64e.sys`** (signed BYOVD driver, 34,568 B, SHA-256
  `4429f32d...`): not included. The injector build accepts
  `-DPOTASSIUM_IQVW64E_PATH=<path>` to embed a copy supplied by the user; without
  it `g_EmbeddedIntelDriverSize` is 0 and the BYOVD path fails cleanly.
- **Original Potassium binaries** (`OpXOyuApWKTlFzrV/` including `Potassium.exe`
  and the Microsoft VC runtime DLLs) and the static-analysis corpus generated
  from them (`analysis/`): not part of this repository and excluded via
  `.gitignore` if generated locally.
- Original application artwork without a license file is not included; it was
  replaced with original MIT-licensed placeholder artwork, and Tauri window
  icons were regenerated as original placeholders.
- `src/executor/src/auth/request_signing.cpp` documents `.rdata` constants that
  were not retained in the corpus (the 8-byte fixed block at `0x180411F68`, the
  HWID seed dwords at `0x180493B00/B10/B20` and mask at `0x1804940A0`); these are
  caller/host supplied parameters, not invented values.
