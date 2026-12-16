# Architecture

OpenPotassiun3 is split into six source components that reproduce the
corresponding stages of the original application. All compiled third-party
libraries come from `third_party/` through `cmake/PotassiumDeps.cmake` and use
the static `/MT` CRT, matching the original Stage-2 binaries.

## Components and responsibilities

### B1 — Frontend (`src/frontend/`) and Tauri host (`src/tauri/`)

- **Frontend:** Vue 3 + Vite single-page UI. Monaco-based script editor,
  console, file/workspace panels, login/onboarding views, chat and settings.
  Entry point `index.html` loads `src/frontend/main.js`; built static files go
  to `dist/`.
- **Tauri host:** Rust desktop application that embeds the built frontend and
  provides native commands and services. Modules under `src/tauri/src/` cover
  authentication, chat, workspace files, decompiler orchestration, injector
  invocation, Luau type definitions, MoonScript compilation, WebSocket bridge,
  MCP integration, singleton handling, telemetry and updates. Native bridge
  sources live in `src/tauri/native/`.

The Tauri configuration (`src/tauri/tauri.conf.json`) serves the frontend from
`../../dist` and uses placeholder window icons from `src/tauri/icons/`.

### B2 — Decompiler (`src/decompiler/`)

A Rust workspace (`crates/ast`, `crates/cfg`, `crates/luau-lifter`,
`crates/restructure`) derived from the open-source `medal` / luau-lifter
lineage, plus a small C++ wrapper (`cpp/main.cpp`) built as `Decompiler.exe`.
CMake invokes `cargo build --release -p luau-lifter` for the static library
and links `mimalloc-static` from `third_party/`. `WORKSPACE_LAYOUT.txt`
records the recovered workspace layout and provenance.

### B3 — Injector (`src/injector/`)

C++20 executable that loads the rebuilt kernel driver and maps the executor
into the target process. Its manual-mapping and trace-cleaning logic follows
KDMapper (`LICENSES/kdmapper-MIT.txt`). Two driver blobs are compiled in:

- `g_EmbeddedPotassiumDriver` — the rebuilt custom driver from `src/driver/`,
  kept in sync with `tools/regen_embedded_potassium.py` (source-first, project
  MIT license).
- `g_EmbeddedIntelDriver` — optional signed `iqvw64e.sys` for the BYOVD path,
  **not redistributed**. Without `-DPOTASSIUM_IQVW64E_PATH` its size is zero
  and the BYOVD path reports a clear error instead of executing.

### B4 — Kernel driver (`src/driver/`)

C kernel-mode driver built against the WDK (`km/` headers). Source files cover
driver entry, IOCTL dispatch, memory operations, page-table manipulation and
thread operations. It is a static reconstruction with hardening applied to
recovered unsafe paths and has **not** been runtime-tested.

### B5 — Executor (`src/executor/`, built as `Potassium.dll`)

C++20 DLL injected into the target process. Areas under
`src/executor/src/`:

| Area | Contents |
|---|---|
| `auth/` | Auth client/session handling and request signing (`request_signing.*`) |
| `bypass/` | Code-cave helpers |
| `environment/` | Registry, Luau/Lua API modules, runtime bridge, purchase gate, platform helpers |
| `ipc/` | UI WebSocket / IPC bridge |
| `net/` | RakNet probe (`raknet_send_backlog.*`) and API helpers |
| `overlay/` | D3D11 + ImGui overlay, drawing bridge, IME patch, raw input sink |
| `roblox/` | Roblox class/property metadata tables, offsets and type helpers |
| `scheduler/` | Task scheduler / DataModel integration |
| `unused/` | Traceability catalog for recovered engine functions supplied elsewhere |
| `lua/` | Source Lua payloads (`saveinstance.lua`, `copypath.lua`) compiled to `.inc` at build time |

The executor links Crypto++, ImGui, zstd, mbedTLS-backed IXWebSocket, Luau and
the vendored ImGuiColorTextEdit (`TextEditor.cpp`).

## Dependency and build graph

```text
cmake/PotassiumDeps.cmake
├── cryptopp           static /MT   (Crypto++, MASM x64 sources included)
├── imgui              static /MT   (core + Win32 + DX11 backends)
├── zstd_static        static /MT
├── Luau.{Ast,Bytecode,Compiler,VM,Common}  static /MT
├── mimalloc-static    static /MT   (decompiler)
└── IXWebSocket        static /MT   (TLS via mbedTLS 3.6.2)
    ├── mbedtls/mbedx509/mbedcrypto
    └── zlibstatic
```

| Consumer | Dependencies |
|---|---|
| Executor | Crypto++, ImGui, zstd, IXWebSocket (+ mbedTLS + zlib), Luau, ImGuiColorTextEdit, Win32/D3D11 |
| Injector | Crypto++ |
| Decompiler | mimalloc-static, Rust `luau-lifter`, cpp-httplib |
| Driver | WDK kernel headers/libs |
| Tauri host | Rust crates in `src/tauri/Cargo.lock`, embedded MoonScript compiler, Luau bridge |
| Frontend | npm packages in `package-lock.json` |

## Repository rules

- No prebuilt `.lib`, `.exe`, `.dll`, `.sys` files or unpacked original
  binaries are committed.
- Build outputs and caches are ignored (`.gitignore`).
- Third-party license obligations are catalogued in `THIRD_PARTY.md`.
