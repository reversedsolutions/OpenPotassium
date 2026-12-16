# Building OpenPotassiun3

Everything is built from source in this repository using the vendored
dependencies under `third_party/`.

## Prerequisites

| Tool | Purpose |
|---|---|
| Visual Studio 2022 with MSVC, CMake and Windows SDK 10.0.26100 | C/C++ components (injector, driver, executor, decompiler wrapper) |
| Node.js + npm | Frontend (`npm ci && npm run build`) |
| Rust toolchain (`cargo`, nightly as noted in `src/decompiler/WORKSPACE_LAYOUT.txt`) | Tauri host and Luau lifter static library |
| Python 3 | Build-time Lua payload generator `.inc` files |
| Windows Driver Kit 10.0.26100 (`km/` headers and libs) | Kernel driver only |

The driver build also supports an extracted copy of the official
`Microsoft.Windows.WDK.x64` NuGet package (it is not vendored here). Download
the package from NuGet, extract it as a zip, and point
`-DPOTASSIUM_WDK_NUGET_DIR=<extracted-dir>` at it:

```text
https://api.nuget.org/v3-flatcontainer/microsoft.windows.wdk.x64/10.0.26100.6584/microsoft.windows.wdk.x64.10.0.26100.6584.nupkg
```

## One-shot build script

`tools/build_all.ps1` configures and builds components with the Visual Studio
17 2022 generator. Missing toolchains fail fast with the component named.

```powershell
powershell -File tools\build_all.ps1
powershell -File tools\build_all.ps1 -Component injector,executor -Jobs 8
powershell -File tools\build_all.ps1 -Component frontend,tauri
```

Default build outputs:

| Component | Output |
|---|---|
| frontend | `dist/` |
| tauri | `src/tauri/target/release/potassium-tauri.exe` |
| decompiler | `build/decompiler/Release/Decompiler.exe` |
| injector | `build/injector/Release/PotassiumInjector.exe` |
| driver | `build/driver/Release/potassium_driver.sys` |
| executor | `build/executor/Release/Potassium.dll` |

## Manual builds

Prerequisite for all CMake CLI builds: run from a `vcvars64` environment if you
use Ninja, so `cl.exe` and `link.exe` are visible. The Visual Studio generator
does not need it (except for `cargo` invoked by the decompiler build).

### Frontend

```powershell
npm ci
npm run build
```

Generates `dist/`, which the Tauri build expects at `../../dist` relative to
`src/tauri`.

### Executor (Potassium.dll)

```powershell
cmake -G Ninja -S src\executor -B build\executor-check -DCMAKE_BUILD_TYPE=Release
cmake --build build\executor-check --target PotassiumExecutor -j 8
```

Or with the Visual Studio generator:

```powershell
cmake -G "Visual Studio 17 2022" -A x64 -S src\executor -B build\executor
cmake --build build\executor --config Release --target PotassiumExecutor
```

The build compiles Crypto++, ImGui, zstd, mbedTLS, IXWebSocket, Luau, zlib and
zstd from `third_party/`, generates the Lua `.inc` payloads in the build tree,
and produces `Potassium.dll` (target name `PotassiumExecutor`, output name
`Potassium`).

### Injector (PotassiumInjector.exe)

```powershell
cmake -G Ninja -S src\injector -B build\injector-check -DCMAKE_BUILD_TYPE=Release
cmake --build build\injector-check -j 8
```

Or with the Visual Studio generator:

```powershell
cmake -G "Visual Studio 17 2022" -A x64 -S src\injector -B build\injector
cmake --build build\injector --config Release
```

#### Optional Intel BYOVD blob

The signed Intel `iqvw64e.sys` is proprietary and not redistributed. By
default CMake writes a placeholder header (`g_EmbeddedIntelDriverSize == 0`)
and the BYOVD path fails cleanly at runtime with an explanatory message. To
embed a copy you are allowed to use:

```powershell
cmake -G "Visual Studio 17 2022" -A x64 -S src\injector -B build\injector `
  -DPOTASSIUM_IQVW64E_PATH=C:\path\to\iqvw64e.sys
```

#### Re-embedding the rebuilt Potassium driver

After building `src/driver/`:

```powershell
python tools\regen_embedded_potassium.py build\driver\Release\potassium_driver.sys
python tools\regen_embedded_potassium.py --check
```

This updates `g_EmbeddedPotassiumDriver` in
`src/injector/src/embedded_drivers.cpp`.

### Driver (potassium_driver.sys)

Requires WDK kernel headers/libraries, either installed or from the NuGet
package:

```powershell
cmake -G Ninja -S src\driver -B build\driver-check `
  -DPOTASSIUM_WDK_NUGET_DIR=%CD%\build\wdk-nuget
cmake --build build\driver-check -j 8
```

> [!WARNING]
> **BSOD risk:** the reconstructed driver has not been runtime-tested and is
> not production-ready. Loading it can cause a Blue Screen of Death (BSOD) or
> corrupt the operating system. Review and harden the source first, test only
> in a disposable VM with snapshots, and never load it on a production machine.
> See `src/driver/README.md`.

### Decompiler (Decompiler.exe)

```powershell
cmake -G Ninja -S src\decompiler -B build\decompiler-check -DCMAKE_BUILD_TYPE=Release
cmake --build build\decompiler-check -j 8
```

CMake invokes `cargo build --release -p luau-lifter` to build the Rust static
library and builds `mimalloc-static` from `third_party/mimalloc-2.1.7`.

### Tauri host

The frontend `dist/` must exist first. Build from `src/tauri` with `cargo` in
PATH:

```powershell
Set-Location src\tauri
cargo build --release
```

## Generated files

Never edit generated files by hand; they are produced in the build directory:

- `gen/saveinstance_lua.inc` and `gen/copypath_lua.inc` — generated from
  `src/executor/src/lua/*.lua` by `tools/gen_lua_inc.py`.
- `intel_driver_blob.inc` — generated by the injector CMake configure step
  from `POTASSIUM_IQVW64E_PATH` (or a placeholder when unset).

## Build directory policy

`build/`, `dist/`, `node_modules/`, `target/` and local WDK caches are
git-ignored build artifacts and are not part of the source distribution.
