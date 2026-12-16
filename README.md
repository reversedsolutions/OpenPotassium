<p align="center">
  <a href="https://discord.gg/dH9WcTNTTU">
    <img src="assets/banner.png" alt="Reversed Solutions" width="350" />
  </a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-20_Win64-3f3f46?style=for-the-badge&logo=cplusplus&logoColor=ffffff&labelColor=09090b" alt="C++20 Win64" />
  <img src="https://img.shields.io/badge/Rust-Tauri_2-52525b?style=for-the-badge&logo=rust&logoColor=ffffff&labelColor=09090b" alt="Rust Tauri 2" />
  <img src="https://img.shields.io/badge/Vue.js-3-3f3f46?style=for-the-badge&logo=vuedotjs&logoColor=ffffff&labelColor=09090b" alt="Vue 3" />
  <img src="https://img.shields.io/badge/CMake-3.20%2B-52525b?style=for-the-badge&logo=cmake&logoColor=ffffff&labelColor=09090b" alt="CMake 3.20+" />
  <a href="LICENSE">
    <img src="https://img.shields.io/badge/License-MIT-18181b?style=for-the-badge&labelColor=09090b" alt="MIT License" />
  </a>
</p>

# OpenPotassium

**Reconstructed by Reversed — https://discord.gg/dH9WcTNTTU**

Clean, self-contained open-source distribution of the statically reconstructed
**Potassium** source code. Everything needed to build the six components from
source lives in this tree: application sources, vendored dependencies, build
scripts, license texts and original placeholder artwork.

No original binary, unpacked payload, static-analysis corpus, proprietary
driver blob or unrelated third-party file is included.

> [!WARNING]
> **Driver load can cause a BSOD (Blue Screen of Death) or system crash.**
> The reconstructed kernel driver (`src/driver/`) is not runtime-tested and is
> not production-ready. Loading it can crash or corrupt the operating system.
> Review and harden the source before use, test only in a disposable virtual
> machine with snapshots, and **never load it on a production machine**.

## Components

| ID | Component | Source | Language / stack | Artifact |
|---|---|---|---|---|
| B1 | Frontend | `src/frontend/` | Vue 3 + Vite | `dist/` |
| B1 | Desktop host | `src/tauri/` | Rust + Tauri 2 | `potassium-tauri.exe` |
| B2 | Decompiler | `src/decompiler/` | Rust workspace + C++ wrapper | `Decompiler.exe` |
| B3 | Injector | `src/injector/` | C++20 | `PotassiumInjector.exe` |
| B4 | Kernel driver | `src/driver/` | C (WDK) | `potassium_driver.sys` |
| B5 | Executor | `src/executor/` | C++20 | `Potassium.dll` |

All dependencies are built from source under `third_party/` (Crypto++ 8.9.0,
Dear ImGui 1.91.6-docking, ImGuiColorTextEdit, IXWebSocket 11.4.6, mbedTLS
3.6.2, zstd 1.5.7, zlib 1.3.1, Luau 0.747, mimalloc 2.1.7, nlohmann/json, cpp-httplib,
LPeg 1.1.0, Lua 5.1.5). No prebuilt `.lib` files are used.

## Repository layout

```text
OpenPotassium/
├── .editorconfig              Editor conventions
├── .gitattributes             Line-ending and binary rules
├── .gitignore                 Build outputs and local-only files
├── AUTHORS.md                 Credits (Reversed)
├── LICENSE                    MIT license
├── NOTICE.md                  Affiliation and redistribution notice
├── THIRD_PARTY.md             Dependency licenses, attributions and provenance
├── README.md
├── docs/
│   ├── ARCHITECTURE.md        Component responsibilities and relationships
│   ├── BUILDING.md            Full build instructions and build options
│   ├── RECONSTRUCTION.md      Method, coverage and documented fidelity gaps
│   └── evidence/              Upstream fingerprints used during reconstruction
├── LICENSES/                  Additional third-party license texts
├── assets/
│   └── banner.png             Reversed Solutions banner
├── cmake/
│   └── PotassiumDeps.cmake    Shared build definitions for vendored deps
├── public/
│   └── icon.svg               MIT placeholder favicon
├── src/
│   ├── frontend/              Vue/Vite UI
│   ├── tauri/                 Rust/Tauri desktop host
│   ├── decompiler/            Luau decompiler (Rust + C++ wrapper)
│   ├── injector/              Injector and embedded driver blobs
│   ├── driver/                Kernel driver
│   └── executor/              Executor DLL, APIs, overlay and embedded Lua payloads
├── third_party/               Pinned upstream dependency sources
├── tools/
│   ├── build_all.ps1          Builds selected components
│   ├── gen_lua_inc.py         Generates embedded Lua payload headers
│   └── regen_embedded_potassium.py  Re-embeds the rebuilt custom driver
├── index.html
├── package.json
├── package-lock.json
└── vite.config.js
```

## Quick start

Requirements: Visual Studio 2022 (MSVC + CMake), Node.js/npm, Rust (`cargo`),
Python 3, Windows SDK 10.0.26100. The driver additionally needs the WDK
(10.0.26100 or the official `Microsoft.Windows.WDK.x64` NuGet package).
Full details and alternative generators are in [`docs/BUILDING.md`](docs/BUILDING.md).

```powershell
# Build every component (or pass -Component injector,executor,...)
powershell -File tools\build_all.ps1

# Or build individual components from a vcvars64 shell:
cmake -G "Visual Studio 17 2022" -A x64 -S src\executor  -B build\executor
cmake --build build\executor --config Release --target PotassiumExecutor

cmake -G "Visual Studio 17 2022" -A x64 -S src\injector  -B build\injector
cmake --build build\injector --config Release

# Frontend (generates dist/, required by the Tauri host)
npm ci
npm run build
```

### Optional proprietary Intel BYOVD driver (`iqvw64e.sys`)

The original injector embedded a signed Intel `iqvw64e.sys` (34,568 bytes).
That binary is proprietary third-party data and is **not redistributed** here.
The injector builds without it: CMake generates a placeholder with
`g_EmbeddedIntelDriverSize == 0`, and the BYOVD path fails cleanly with a
message. To embed a copy you are legally allowed to use:

```powershell
cmake -S src\injector -B build\injector -DPOTASSIUM_IQVW64E_PATH=C:\path\to\iqvw64e.sys
```

The custom Potassium driver (`g_EmbeddedPotassiumDriver`) is source-first:
build `src/driver/` and refresh the embedded blob with
`python tools\regen_embedded_potassium.py <path-to-potassium_driver.sys>`.

## Documentation

| Document | Contents |
|---|---|
| [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | Component roles, interactions and dependency graph |
| [`docs/BUILDING.md`](docs/BUILDING.md) | Prerequisites, build commands, WDK setup, generated files |
| [`docs/RECONSTRUCTION.md`](docs/RECONSTRUCTION.md) | Static-analysis method, reconstruction status and known gaps |
| [`THIRD_PARTY.md`](THIRD_PARTY.md) | Vendored library licenses and third-party provenance |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | Contribution rules and source policy |
| [`SECURITY.md`](SECURITY.md) | Risk notice and vulnerability reporting |

## Licensing

- Project source is licensed under the MIT license — see [`LICENSE`](LICENSE).
- Vendored dependencies keep their own licenses (license texts in each
  `third_party/<component>/` folder); additional texts are in `LICENSES/`.
- Frontend fonts are SIL OFL 1.1 (`LICENSES/OFL-1.1.txt`). Artwork and Tauri
  icons are original MIT-licensed placeholders — see
  `src/frontend/assets/ASSETS.txt`.
- `src/executor/src/lua/saveinstance.lua` carries the DexSerializer MIT
  attribution (`LICENSES/DexSerializer-MIT.txt`); `copypath.lua` is a
  clean-room rewrite covered by the project MIT license.
- Roblox class/property/method tables and `src/tauri/defs/globalTypes.d.luau`
  are factual API metadata recovered for autocomplete; they contain no
  implementation code.

## Validation status

This tree is the product of **static analysis and compilation only**. No
original or rebuilt binary was executed or loaded, so runtime behavior is
unverified. See [`docs/RECONSTRUCTION.md`](docs/RECONSTRUCTION.md) for the
documented data gaps and limits.
