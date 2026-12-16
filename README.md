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

<p align="center">
  <img src="assets/divider.svg" alt="" width="720" />
</p>

<p align="center">
  <img src="assets/jak.jpg" alt="jak" height="150" />
  <img src="assets/hack.jpg" alt="hack" height="150" />
  <img src="assets/deobf2.png" alt="deobf2" height="150" />
  <img src="assets/deobf.jpg" alt="deobf" height="150" />
</p>

<p align="center">
  <img src="assets/divider.svg" alt="" width="720" />
</p>

# OpenPotassium

Clean, self-contained open-source distribution of the statically reconstructed **Potassium v1.8.0** source. Every component builds from source in this tree; native dependencies are vendored under `third_party/`. No original binary, unpacked payload or prebuilt library is included.

> [!WARNING]
> **Kernel driver: BSOD risk.** `src/driver/` runs in kernel mode and its loader uses the Intel `iqvw64e.sys` BYOVD path. The reconstructed driver has been runtime-tested on Windows 11 build 26200 (manual mapping plus all five IOCTLs), but kernel code can still crash or corrupt the system depending on OS build, mitigations and configuration. Test only in a disposable VM with snapshots, and never load it on a production machine.

Runtime validation currently covers the injector's driver mapping and driver IOCTL paths; the frontend, Tauri host, decompiler and executor are analysis/compilation only.

## Structure

```text
OpenPotassium/
├── .github/workflows/           # Windows CI build
├── assets/                      # Banner, divider & media
├── cmake/
│   └── PotassiumDeps.cmake      # Shared CMake targets for every vendored dependency
├── src/
│   ├── frontend/                # B1 Vue 3 + Vite UI (index.html, package.json, public/)
│   ├── tauri/                   # B1 Rust + Tauri 2 desktop host
│   ├── decompiler/              # B2 Luau decompiler (Rust workspace + C++ wrapper)
│   ├── injector/                # B3 Injector (embedded driver blobs, manual mapper)
│   ├── driver/                  # B4 Kernel driver (WDK)
│   └── executor/                # B5 Executor DLL, API modules, overlay & Lua payloads
├── third_party/                 # Pinned upstream dependency sources
├── tools/
│   ├── build_all.ps1            # Builds selected components
│   ├── gen_lua_inc.py           # Generates embedded Lua payload headers
│   └── regen_embedded_potassium.py  # Re-embeds the rebuilt kernel driver
├── .editorconfig
├── .gitattributes
├── .gitignore
├── LICENSE                      # MIT
└── README.md
```

## Build

Requires Visual Studio 2022 (MSVC + CMake), Node.js/npm, Rust (`cargo`), Python 3 and Windows SDK 10.0.26100. The kernel driver additionally needs the WDK 10.0.26100 (`km/` headers and libs), installed or extracted from the official `Microsoft.Windows.WDK.x64` NuGet package and pointed with `-DPOTASSIUM_WDK_NUGET_DIR=<dir>`.

```powershell
# Build every component (or pass -Component frontend,tauri,decompiler,injector,driver,executor)
powershell -File tools\build_all.ps1

# Frontend only
cd src\frontend
npm ci
npm run build
```

Manual component builds from a `vcvars64` shell (or use the `Visual Studio 17 2022` generator):

```powershell
# Executor -> build/executor/Release/Potassium.dll
cmake -G Ninja -S src\executor -B build\executor -DCMAKE_BUILD_TYPE=Release
cmake --build build\executor --target PotassiumExecutor -j 8

# Injector -> build/injector/Release/PotassiumInjector.exe
cmake -G Ninja -S src\injector -B build\injector -DCMAKE_BUILD_TYPE=Release
cmake --build build\injector -j 8

# Decompiler -> build/decompiler/Release/Decompiler.exe
cmake -G Ninja -S src\decompiler -B build\decompiler -DCMAKE_BUILD_TYPE=Release
cmake --build build\decompiler -j 8

# Driver -> build/driver/Release/potassium_driver.sys (needs WDK)
cmake -G Ninja -S src\driver -B build\driver -DCMAKE_BUILD_TYPE=Release
cmake --build build\driver -j 8

# Desktop host (frontend dist must exist first) -> src/tauri/target/release/potassium-tauri.exe
Set-Location src\tauri
cargo build --release
```

Outputs: `src/frontend/dist/`, `src/tauri/target/release/potassium-tauri.exe`, `build/decompiler/Release/Decompiler.exe`, `build/injector/Release/PotassiumInjector.exe`, `build/driver/Release/potassium_driver.sys`, `build/executor/Release/Potassium.dll`.

The signed Intel `iqvw64e.sys` blob is proprietary and not redistributed; build the injector with `-DPOTASSIUM_IQVW64E_PATH=<path>` to embed a local copy. Without it the BYOVD path reports a clean error. After rebuilding `src/driver/`, refresh the embedded driver blob:

```powershell
python tools\regen_embedded_potassium.py build\driver\Release\potassium_driver.sys
python tools\regen_embedded_potassium.py --check
```

Generated `.inc` payload headers are produced in the build directory from `src/executor/src/lua/*.lua` by `tools/gen_lua_inc.py`; never edit generated files. `build/`, `dist/`, `node_modules/`, `target/` and local WDK caches are git-ignored.

## Run

```powershell
# Frontend dev server (Vite, http://localhost:1420)
cd src\frontend
npm run dev

# Desktop host
.\src\tauri\target\release\potassium-tauri.exe
```

## License

Released under the [MIT License](LICENSE).
