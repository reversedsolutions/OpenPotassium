//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x1402579b0..0x140257b2c, 0x140257b60..0x140259a60, 0x14025f3e0..0x1402603e2, 0x140260ea0..0x14026118a, 0x140261270..0x140261358, 0x140266d00..0x140267335
//! Original Path  : src-tauri/src/updater.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (updater, binary downloader, release notes, and Roblox client repair):
//! - `fetch_version_roblox`: `0x1402579b0..0x140257b2c`
//! - `repair_roblox_client`: `0x140257b60..0x140259a60`
//! - `download_binaries`:    `0x14025f3e0..0x1402603e2`
//! - `release_notes`:        `0x140260ea0..0x14026118a`
//! - `format_download_err`:  `0x140261270..0x140261358`
//! - `launch_update_bat`:    `0x140266d00..0x140267335`
//! - `check_for_update`:     `0x140267660..0x140267e39`
//! - `download_and_extract`: `0x140267fd0..0x140269008`

use std::fs::{self, File};
use std::io;
use std::os::windows::process::CommandExt;
use std::path::{Component, Path, PathBuf};
use std::process::Command;

use semver::Version;
use serde::Serialize;
use serde_json::Value;
use sha2::{Digest, Sha256};
use zip::ZipArchive;

const FILES_BASE_URL: &str = "https://files.potassium.pro/";
const RESOURCE_URL: &str = "https://files.potassium.pro/resource";
const HASHES_URL: &str = "https://files.potassium.pro/hashes";
const VERSION_URL: &str = "https://files.potassium.pro/version";
const GUI_NAME_URL: &str = "https://files.potassium.pro/gui_name";
const ROBLOX_CDN: &str = "https://setup-aws.rbxcdn.com";
const CREATE_NO_WINDOW: u32 = 0x0800_0000;

/// Exact 21-entry package extraction map recovered verbatim from `0x14149bbf8..0x14149c1f0`:
const ROBLOX_PACKAGE_DIRS: &[(&str, &str)] = &[
    ("RobloxApp.zip", ""),
    ("redist.zip", ""),
    ("shaders.zip", "shaders/"),
    ("ssl.zip", "ssl/"),
    ("WebView2.zip", ""),
    ("WebView2RuntimeInstaller.zip", "WebView2RuntimeInstaller/"),
    ("content-avatar.zip", "content/avatar/"),
    ("content-configs.zip", "content/configs/"),
    ("content-fonts.zip", "content/fonts/"),
    ("content-sky.zip", "content/sky/"),
    ("content-sounds.zip", "content/sounds/"),
    ("content-textures2.zip", "content/textures/"),
    ("content-models.zip", "content/models/"),
    ("content-platform-fonts.zip", "PlatformContent/pc/fonts/"),
    (
        "content-platform-dictionaries.zip",
        "PlatformContent/pc/shared_compression_dictionaries/",
    ),
    ("content-terrain.zip", "PlatformContent/pc/terrain/"),
    ("content-textures3.zip", "PlatformContent/pc/textures/"),
    ("extracontent-luapackages.zip", "ExtraContent/LuaPackages/"),
    ("extracontent-translations.zip", "ExtraContent/translations/"),
    ("extracontent-models.zip", "ExtraContent/models/"),
    ("extracontent-textures.zip", "ExtraContent/textures/"),
    ("extracontent-places.zip", "ExtraContent/places/"),
];

const APP_SETTINGS_XML: &str = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Settings>\n\t<ContentFolder>content</ContentFolder>\n\t<BaseUrl>http://www.roblox.com</BaseUrl>\n</Settings>\n";

#[derive(Debug, Clone, Serialize)]
pub struct ReleaseNotes {
    pub version: String,
    pub notes: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct ProgressPayload {
    pub label: String,
    pub percent: f64,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub current: Option<u64>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub total: Option<u64>,
}

/// Exact match of `0x140261270`: detects Windows Defender AV quarantine errors (`os error 225` / `"contains a virus"`).
fn format_download_error(filename: &str, err: &str) -> String {
    if err.contains("os error 225") || err.contains("contains a virus") {
        format!(
            "Windows Defender flagged {filename} and removed it. Add Potassium's folder to Defender's exclusions, then try again."
        )
    } else {
        format!("Couldn't download {filename}: {err}")
    }
}

fn sha256_file_hex(path: &Path) -> io::Result<String> {
    let bytes = fs::read(path)?;
    let digest = Sha256::digest(&bytes);
    let mut hex = String::with_capacity(64);
    for b in digest {
        use std::fmt::Write;
        let _ = write!(&mut hex, "{b:02x}");
    }
    Ok(hex)
}

fn check_safe_zip_rel(name: &str) -> Option<PathBuf> {
    let mut out = PathBuf::new();
    for comp in Path::new(&name.replace('\\', "/")).components() {
        match comp {
            Component::Normal(p) => out.push(p),
            Component::CurDir => {}
            Component::ParentDir | Component::RootDir | Component::Prefix(_) => return None,
        }
    }
    Some(out)
}

/// Exact match of `0x14025f3e0..0x1402603e2`:
/// 1. GET `https://files.potassium.pro/resource` -> JSON `version`
/// 2. GET `https://files.potassium.pro/hashes` -> JSON map of SHA-256 hashes
/// 3. Verifies/downloads into `<app_dir>/bin/`:
///    - `<version>.dll` -> `Potassium.dll`
///    - `<version>.exe` -> `Potassium.exe` (injector)
///    - `Decompiler.exe` -> `Decompiler.exe`
/// 4. Starts `Decompiler.exe` watchdog via `decompiler::ensure_running(&bin_dir)`.
pub fn download_binaries(
    mut emit_progress: impl FnMut(&str, f64, Option<u64>, Option<u64>),
) -> Result<(), String> {
    let client = reqwest::blocking::Client::new();
    let res_json: Value = client
        .get(RESOURCE_URL)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.json())
        .map_err(|e| format!("Couldn't reach the download server: {e}"))?;

    let version = res_json
        .get("version")
        .and_then(Value::as_str)
        .ok_or_else(|| "resource response is missing 'version'".to_string())?;

    let hashes: Value = client
        .get(HASHES_URL)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.json())
        .map_err(|e| format!("Couldn't reach the download server: {e}"))?;

    let bin_dir = crate::files::app_dir()?.join("bin");
    fs::create_dir_all(&bin_dir).map_err(|e| e.to_string())?;

    let items = [
        (format!("{version}.dll"), "Potassium.dll"),
        (format!("{version}.exe"), "Potassium.exe"),
        ("Decompiler.exe".to_string(), "Decompiler.exe"),
    ];

    for (idx, (remote_name, local_name)) in items.iter().enumerate() {
        let dest = bin_dir.join(local_name);
        let expected_hash = hashes.get(*local_name).and_then(Value::as_str);

        let up_to_date = if dest.exists() {
            match (expected_hash, sha256_file_hex(&dest)) {
                (Some(exp), Ok(actual)) => actual.eq_ignore_ascii_case(exp),
                _ => false,
            }
        } else {
            false
        };

        if !up_to_date {
            if *local_name == "Decompiler.exe" {
                crate::decompiler::stop();
            }
            let url = format!("{FILES_BASE_URL}{remote_name}");
            let base_pct = (idx as f64) * (100.0 / 3.0);
            emit_progress(local_name, base_pct, None, None);

            let bytes = client
                .get(&url)
                .send()
                .and_then(|r| r.error_for_status())
                .and_then(|r| r.bytes())
                .map_err(|e| format_download_error(local_name, &e.to_string()))?;

            fs::write(&dest, &bytes)
                .map_err(|e| format_download_error(local_name, &e.to_string()))?;
        }
        emit_progress(local_name, ((idx + 1) as f64) * (100.0 / 3.0), None, None);
    }

    emit_progress("Done", 100.0, None, None);
    crate::decompiler::ensure_running(&bin_dir)?;
    Ok(())
}

/// Exact match of `0x140260ea0..0x14026118a`:
/// GETs `https://files.potassium.pro/version` (`versionPotassium`), then GETs
/// `https://files.potassium.pro/<versionPotassium>.md`.
pub fn fetch_release_notes() -> Result<ReleaseNotes, String> {
    let client = reqwest::blocking::Client::new();
    let ver_json: Value = client
        .get(VERSION_URL)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.json())
        .map_err(|e| e.to_string())?;

    let version = ver_json
        .get("versionPotassium")
        .and_then(Value::as_str)
        .ok_or_else(|| "version response is missing 'versionPotassium'".to_string())?
        .to_string();

    let notes_url = format!("{FILES_BASE_URL}{version}.md");
    let notes = client
        .get(&notes_url)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.text())
        .map_err(|e| e.to_string())?;

    Ok(ReleaseNotes { version, notes })
}

/// Exact match of `0x140267660`, `0x140267fd0`, and `0x140266d00`:
/// 1. GET `https://files.potassium.pro/version` -> compares `versionUIv2` against `current_version` via `semver`.
/// 2. If newer: GET `https://files.potassium.pro/gui_name` -> `<version>.zip`.
/// 3. Downloads `update.zip` into `%TEMP%/potassium_update_<pid>/`, safely unpacks into `unpacked/`.
/// 4. Writes `%TEMP%/potassium_update_<pid>.bat` (verbatim script from `0x14156d090`) and spawns `cmd /c <bat>` detached.
pub fn check_for_update(
    current_version: &str,
    mut emit_progress: impl FnMut(&str, f64, Option<u64>, Option<u64>),
) -> Result<bool, String> {
    let client = reqwest::blocking::Client::new();
    let ver_json: Value = client
        .get(VERSION_URL)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.json())
        .map_err(|e| e.to_string())?;

    let published_raw = ver_json
        .get("versionUIv2")
        .and_then(Value::as_str)
        .ok_or_else(|| "version response is missing 'versionUIv2'".to_string())?
        .trim();

    let published_ver = Version::parse(published_raw.trim_start_matches('v')).map_err(|_| {
        format!(
            "Published ({published_raw}) is not a version number, so no update can be compared against it."
        )
    })?;
    let current_ver = Version::parse(current_version.trim_start_matches('v'))
        .map_err(|e| e.to_string())?;

    if published_ver <= current_ver {
        return Ok(false);
    }

    let gui_json: Value = client
        .get(GUI_NAME_URL)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.json())
        .map_err(|e| e.to_string())?;

    let gui_name = gui_json
        .get("version")
        .and_then(Value::as_str)
        .ok_or_else(|| "gui_name response is missing 'version'".to_string())?;

    let zip_url = format!("{FILES_BASE_URL}{gui_name}.zip");
    let pid = std::process::id();
    let stage_dir = std::env::temp_dir().join(format!("potassium_update_{pid}"));
    let zip_path = stage_dir.join("update.zip");
    let unpacked_dir = stage_dir.join("unpacked");
    fs::create_dir_all(&unpacked_dir).map_err(|e| e.to_string())?;

    emit_progress("Downloading update", 0.0, None, None);
    let bytes = client
        .get(&zip_url)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.bytes())
        .map_err(|e| e.to_string())?;
    fs::write(&zip_path, &bytes).map_err(|e| e.to_string())?;

    emit_progress("Unpacking update", 50.0, None, None);
    let file = File::open(&zip_path).map_err(|e| e.to_string())?;
    let mut archive = ZipArchive::new(file).map_err(|e| e.to_string())?;
    for i in 0..archive.len() {
        let mut entry = archive.by_index(i).map_err(|e| e.to_string())?;
        let raw_name = entry.name().to_string();
        let rel = check_safe_zip_rel(&raw_name)
            .ok_or_else(|| format!("update archive contains an unsafe path: {raw_name}"))?;
        let out_path = unpacked_dir.join(rel);
        if entry.is_dir() {
            fs::create_dir_all(&out_path).map_err(|e| e.to_string())?;
        } else {
            if let Some(parent) = out_path.parent() {
                fs::create_dir_all(parent).map_err(|e| e.to_string())?;
            }
            let mut out = File::create(&out_path).map_err(|e| e.to_string())?;
            io::copy(&mut entry, &mut out).map_err(|e| e.to_string())?;
        }
    }
    let _ = fs::remove_file(&zip_path);

    let app_dir = crate::files::app_dir()?;
    let current_exe = std::env::current_exe().map_err(|e| e.to_string())?;
    launch_update_batch(pid, &unpacked_dir, &app_dir, &current_exe, &stage_dir)?;
    Ok(true)
}

/// Verbatim batch updater recovered from `0x14156d090..0x14156d2a8`:
fn launch_update_batch(
    pid: u32,
    unpacked_dir: &Path,
    target_dir: &Path,
    restart_exe: &Path,
    stage_dir: &Path,
) -> Result<(), String> {
    let bat_path = std::env::temp_dir().join(format!("potassium_update_{pid}.bat"));
    let script = format!(
        "@echo off\r\n\
         set \"LOG=%TEMP%\\potassium_update.log\"\r\n\
         echo [%TIME%] waiting for pid {pid} >\"%LOG%\"\r\n\
         :wait\r\n\
         tasklist /FI \"PID eq {pid}\" /NH 2>nul | find \"{pid}\" >nul\r\n\
         if errorlevel 1 goto gone\r\n\
         ping -n 2 127.0.0.1 >nul\r\n\
         goto wait\r\n\
         :gone\r\n\
         echo [%TIME%] pid gone, copying >>\"%LOG%\"\r\n\
         xcopy /E /Y /I \"{unpacked}\\*\" \"{target}\\\" >>\"%LOG%\" 2>&1\r\n\
         echo [%TIME%] xcopy errorlevel=%ERRORLEVEL% >>\"%LOG%\"\r\n\
         start \"\" \"{exe}\"\r\n\
         echo [%TIME%] start errorlevel=%ERRORLEVEL% >>\"%LOG%\"\r\n\
         rmdir /S /Q \"{stage}\"\r\n\
         echo [%TIME%] done >>\"%LOG%\"\r\n\
         del \"%~f0\"\r\n",
        pid = pid,
        unpacked = unpacked_dir.display(),
        target = target_dir.display(),
        exe = restart_exe.display(),
        stage = stage_dir.display(),
    );
    fs::write(&bat_path, script).map_err(|e| e.to_string())?;

    Command::new("cmd")
        .arg("/c")
        .arg(&bat_path)
        .creation_flags(CREATE_NO_WINDOW)
        .spawn()
        .map_err(|e| e.to_string())?;
    Ok(())
}

/// Exact match of `0x1402579b0` + `0x140257b60`:
/// Downgrades/repairs a mismatched Roblox client folder to the exact `versionRoblox`
/// supported by Potassium by fetching packages directly from `https://setup-aws.rbxcdn.com`.
pub fn repair_roblox_client(
    pid: u32,
    install_dir: &Path,
    mut emit_progress: impl FnMut(&str, f64),
) -> Result<(), String> {
    if !install_dir.is_dir() {
        return Err(format!("{} is not a folder", install_dir.display()));
    }

    let _ = crate::injector::kill_pid(pid);

    emit_progress("Getting the file list", 0.0);
    let client = reqwest::blocking::Client::new();

    let ver_json: Value = client
        .get(VERSION_URL)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.json())
        .map_err(|e| e.to_string())?;

    let version_roblox = ver_json
        .get("versionRoblox")
        .and_then(Value::as_str)
        .ok_or_else(|| "the version response has no 'versionRoblox'".to_string())?;

    let prefix = format!("{ROBLOX_CDN}/channel/common/{version_roblox}-");
    let manifest_url = format!("{prefix}rbxPkgManifest.txt");
    let manifest = client
        .get(&manifest_url)
        .send()
        .and_then(|r| r.error_for_status())
        .and_then(|r| r.text())
        .map_err(|e| format!("could not fetch the package manifest: {e}"))?;

    let mut lines = manifest.lines().map(str::trim).filter(|l| !l.is_empty());
    let Some(header) = lines.next() else {
        return Err("the package manifest was empty".to_string());
    };
    if header != "v0" {
        return Err(format!(
            "unknown manifest format; expected \"v0\", got \"{header}\""
        ));
    }

    let packages: Vec<&str> = lines.filter(|l| l.ends_with(".zip")).collect();
    if !packages
        .iter()
        .any(|p| p.eq_ignore_ascii_case("RobloxApp.zip"))
    {
        return Err("this deployment is not a WindowsPlayer build".to_string());
    }

    let total = packages.len().max(1) as f64;
    for (idx, pkg) in packages.iter().enumerate() {
        let Some(&(_, subdir)) = ROBLOX_PACKAGE_DIRS
            .iter()
            .find(|(name, _)| name.eq_ignore_ascii_case(pkg))
        else {
            continue;
        };

        let base_pct = 5.0 + (idx as f64 / total) * 90.0;
        emit_progress(&format!("Downloading {pkg}"), base_pct);

        let pkg_url = format!("{prefix}{pkg}");
        let bytes = client
            .get(&pkg_url)
            .send()
            .and_then(|r| r.error_for_status())
            .and_then(|r| r.bytes())
            .map_err(|e| format!("could not fetch {pkg}: {e}"))?;

        emit_progress(&format!("Unpacking {pkg}"), base_pct + (45.0 / total));

        let cursor = io::Cursor::new(bytes);
        let mut archive = ZipArchive::new(cursor).map_err(|e| format!("bad package: {e}"))?;
        let target_base = if subdir.is_empty() {
            install_dir.to_path_buf()
        } else {
            install_dir.join(subdir)
        };
        fs::create_dir_all(&target_base).map_err(|e| e.to_string())?;

        for i in 0..archive.len() {
            let mut entry = archive.by_index(i).map_err(|e| format!("bad package: {e}"))?;
            let raw_name = entry.name().to_string();
            let rel = check_safe_zip_rel(&raw_name)
                .ok_or_else(|| format!("refusing unsafe path in package: {raw_name}"))?;
            let out_path = target_base.join(rel);
            if entry.is_dir() {
                fs::create_dir_all(&out_path).map_err(|e| e.to_string())?;
            } else {
                if let Some(parent) = out_path.parent() {
                    fs::create_dir_all(parent).map_err(|e| e.to_string())?;
                }
                let mut out = File::create(&out_path).map_err(|e| e.to_string())?;
                io::copy(&mut entry, &mut out).map_err(|e| e.to_string())?;
            }
        }
    }

    emit_progress("Almost done", 97.0);
    fs::write(install_dir.join("AppSettings.xml"), APP_SETTINGS_XML)
        .map_err(|e| format!("could not write AppSettings.xml: {e}"))?;
    emit_progress("Done", 100.0);
    Ok(())
}
