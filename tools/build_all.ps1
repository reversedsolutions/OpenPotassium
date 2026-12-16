<#
.SYNOPSIS
  Build every OpenPotassium component from source in this repo.

.DESCRIPTION
  B1 frontend : npm --prefix src/frontend run build -> src/frontend/dist/
  B1 tauri    : cargo build --release (src/tauri)  -> src/tauri/target/release/potassium-tauri.exe
  B2 decompiler: cmake src/decompiler              -> build/decompiler/Decompiler.exe (cargo+mimalloc from source)
  B3 injector : cmake src/injector                 -> build/injector/Release/PotassiumInjector.exe (Crypto++ from source)
  B4 driver   : cmake src/driver                   -> build/driver/Release/potassium_driver.sys (needs WDK km/)
  B5 executor : cmake src/executor                 -> build/executor/Release/Potassium.dll (all deps from source)

  Requires: Visual Studio 2022 (MSVC + CMake), Node, Rust (rustup), Windows SDK.
  The driver additionally requires the WDK (10.0.26100.0+, km/ headers).
  Missing toolchains fail fast with the component named, never silently.

.EXAMPLE
  powershell -File tools\build_all.ps1
  powershell -File tools\build_all.ps1 -Component injector,executor
#>
param(
    [string[]]$Component = @('frontend','tauri','decompiler','injector','driver','executor'),
    [string]$Configuration = 'Release',
    [int]$Jobs = 6
)
$ErrorActionPreference = 'Continue'
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

$VsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$VsPath = if (Test-Path $VsWhere) { & $VsWhere -latest -products * -property installationPath } else { $null }
$CMake = if ($VsPath) { Join-Path $VsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' } else { 'cmake' }
$Cargo = if (Test-Path "$env:USERPROFILE\.cargo\bin\cargo.exe") { "$env:USERPROFILE\.cargo\bin\cargo.exe" } else { 'cargo' }

function Invoke-Step([string]$Name, [scriptblock]$Body) {
    Write-Host "`n=== $Name ===" -ForegroundColor Cyan
    Push-Location $Root
    try { & $Body; $code = $LASTEXITCODE }
    catch { Write-Host "ERROR: $_" -ForegroundColor Red; $code = 1 }
    Pop-Location
    if ($code -ne 0) { Write-Host "FAILED ($Name, exit $code)" -ForegroundColor Red; return $false }
    Write-Host "OK ($Name)" -ForegroundColor Green
    return $true
}

$results = @{}

if ($Component -contains 'frontend') {
    $results.frontend = Invoke-Step 'B1 frontend (npm run build)' {
        npm --prefix src\frontend run build
    }
}

if ($Component -contains 'injector') {
    $results.injector = Invoke-Step 'B3 injector (Crypto++ from source)' {
        & $CMake -G "Visual Studio 17 2022" -A x64 -S src\injector -B build\injector
        if ($LASTEXITCODE -eq 0) { & $CMake --build build\injector --config $Configuration -j $Jobs }
    }
}

if ($Component -contains 'executor') {
    $results.executor = Invoke-Step 'B5 executor (all deps from source)' {
        & $CMake -G "Visual Studio 17 2022" -A x64 -S src\executor -B build\executor
        if ($LASTEXITCODE -eq 0) { & $CMake --build build\executor --config $Configuration -j $Jobs }
    }
}

if ($Component -contains 'driver') {
    $results.driver = Invoke-Step 'B4 driver (needs WDK km/)' {
        & $CMake -G "Visual Studio 17 2022" -A x64 -S src\driver -B build\driver
        if ($LASTEXITCODE -eq 0) { & $CMake --build build\driver --config $Configuration -j $Jobs }
    }
}

if ($Component -contains 'decompiler') {
    $results.decompiler = Invoke-Step 'B2 decompiler (cargo + mimalloc from source)' {
        # cargo needs link.exe from vcvars; run the whole step inside it.
        $vcvars = Join-Path $VsPath 'VC\Auxiliary\Build\vcvars64.bat'
        cmd /c "`"$vcvars`" && `"$CMake`" -G `"Visual Studio 17 2022`" -A x64 -S src\decompiler -B build\decompiler && `"$CMake`" --build build\decompiler --config $Configuration -j $Jobs"
    }
}

if ($Component -contains 'tauri') {
    $results.tauri = Invoke-Step 'B1 tauri (cargo build --release)' {
        $vcvars = Join-Path $VsPath 'VC\Auxiliary\Build\vcvars64.bat'
        cmd /c "`"$vcvars`" && cd src\tauri && `"$Cargo`" build --release"
    }
}

Write-Host "`n=== summary ==="
foreach ($k in $results.Keys) { Write-Host ("{0,-12} {1}" -f $k, $(if ($results[$k]) { 'PASS' } else { 'FAIL' })) }
if ($results.Values -contains $false) { exit 1 }
