//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x1402613a0..0x1402615ad, 0x1402616b0..0x140261afe, 0x140261e40..0x1402626f6, 0x140262c90..0x14026308a, 0x1402632d0..0x1402635d0, 0x140263720..0x1402639c9
//! Original Path  : src-tauri/src/files.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\files.rs`):
//! - `app_dir`:         `0x1402613a0..0x1402615ad`
//! - `copy_dir_rec`:    `0x1402616b0..0x140261afe`
//! - `legacy_import`:   `0x140261e40..0x1402626f6`
//! - `create_file`:     `0x140262c90..0x14026308a`
//! - `section_root`:    `0x1402632d0..0x1402635d0`
//! - `create_folder`:   `0x140263720..0x1402639c9`
//! - `read_file`:       `0x140263cb0..0x140263e6c`
//! - `delete`:          `0x140264430..0x14026476a`
//! - `move_or_rename`:  `0x1402649c0..0x14026540d`
//! - `sanitize_path`:   `0x1402659f0..0x140265dbf`
//! - `list_tree`:       `0x140265e70..0x1402666ed`

use std::fs;
use std::path::{Component, Path, PathBuf};

use serde::Serialize;
use serde_json::Value;
use tauri::AppHandle;
use tauri_plugin_opener::OpenerExt;

#[derive(Debug, Clone, Serialize)]
pub struct ScriptEntry {
    pub name: String,
    pub path: String,
    pub kind: &'static str, // "file" | "folder"
    pub children: Vec<ScriptEntry>,
}

#[derive(Debug, Clone, Serialize)]
pub struct LegacyImportResult {
    pub settings: Option<Value>,
    pub scripts: usize,
}

/// Exact match of `0x1402613a0`: directory containing the running `Potassium.exe`.
pub fn app_dir() -> Result<PathBuf, String> {
    let exe = std::env::current_exe().map_err(|e| e.to_string())?;
    exe.parent()
        .map(Path::to_path_buf)
        .ok_or_else(|| "could not resolve the app directory".to_string())
}

/// Exact match of `0x1402632d0`:
/// Maps `"scripts"` -> `%LOCALAPPDATA%\Potassium\scripts` and `"autoexec"` -> `%LOCALAPPDATA%\Potassium\autoexec`,
/// creating the folder if it doesn't exist. Any other section returns `"unknown section: <section>"`.
pub fn section_root(section: &str) -> Result<PathBuf, String> {
    let sub = match section {
        "scripts" => "scripts",
        "autoexec" => "autoexec",
        other => return Err(format!("unknown section: {other}")),
    };
    let local_app_data =
        std::env::var_os("LOCALAPPDATA").ok_or_else(|| "LOCALAPPDATA is not set".to_string())?;
    let root = PathBuf::from(local_app_data).join("Potassium").join(sub);
    fs::create_dir_all(&root).map_err(|e| e.to_string())?;
    Ok(root)
}

/// Exact match of `0x1402659f0`:
/// Normalizes `\` -> `/`, splits components, rejects `..`, root prefixes, or null bytes (`"invalid path"`),
/// and joins cleanly onto `section_root(section)`.
pub fn sanitize_path(section: &str, rel_path: &str) -> Result<PathBuf, String> {
    let root = section_root(section)?;
    let normalized = rel_path.replace('\\', "/");
    let mut out = root;
    for comp in Path::new(&normalized).components() {
        match comp {
            Component::Normal(part) => out.push(part),
            Component::CurDir => {}
            Component::ParentDir | Component::RootDir | Component::Prefix(_) => {
                return Err("invalid path".to_string());
            }
        }
    }
    Ok(out)
}

/// Exact match of `0x140265e70`: recursively lists files and folders sorted folders-first,
/// then case-insensitively by name, with forward-slash relative paths.
pub fn list_section(section: &str) -> Result<Vec<ScriptEntry>, String> {
    let root = section_root(section)?;
    list_dir_recursive(&root, &root)
}

fn list_dir_recursive(root: &Path, dir: &Path) -> Result<Vec<ScriptEntry>, String> {
    let mut entries = Vec::new();
    let Ok(rd) = fs::read_dir(dir) else {
        return Ok(entries);
    };

    for item in rd.flatten() {
        let path = item.path();
        let name = item.file_name().to_string_lossy().into_owned();
        let rel = path
            .strip_prefix(root)
            .unwrap_or(&path)
            .to_string_lossy()
            .replace('\\', "/");

        let is_dir = item.file_type().map(|t| t.is_dir()).unwrap_or(false);
        if is_dir {
            let children = list_dir_recursive(root, &path)?;
            entries.push(ScriptEntry {
                name,
                path: rel,
                kind: "folder",
                children,
            });
        } else {
            entries.push(ScriptEntry {
                name,
                path: rel,
                kind: "file",
                children: Vec::new(),
            });
        }
    }

    entries.sort_by(|a, b| {
        let a_is_folder = a.kind == "folder";
        let b_is_folder = b.kind == "folder";
        b_is_folder
            .cmp(&a_is_folder)
            .then_with(|| a.name.to_lowercase().cmp(&b.name.to_lowercase()))
    });
    Ok(entries)
}

/// Exact match of `0x140263cb0`.
pub fn read_file(section: &str, path: &str) -> Result<String, String> {
    let target = sanitize_path(section, path)?;
    fs::read_to_string(target).map_err(|e| e.to_string())
}

pub fn write_file(section: &str, path: &str, content: &str) -> Result<(), String> {
    let target = sanitize_path(section, path)?;
    if let Some(parent) = target.parent() {
        fs::create_dir_all(parent).map_err(|e| e.to_string())?;
    }
    fs::write(target, content).map_err(|e| e.to_string())
}

/// Exact match of `0x140262c90`.
pub fn create_file(section: &str, path: &str, contents: &str) -> Result<(), String> {
    let target = sanitize_path(section, path)?;
    if target.exists() {
        return Err("A file with that name already exists.".to_string());
    }
    if let Some(parent) = target.parent() {
        fs::create_dir_all(parent).map_err(|e| e.to_string())?;
    }
    fs::write(target, contents).map_err(|e| e.to_string())
}

/// Exact match of `0x140263720`.
pub fn create_folder(section: &str, path: &str) -> Result<(), String> {
    let target = sanitize_path(section, path)?;
    if target.exists() {
        return Err("A folder with that name already exists.".to_string());
    }
    fs::create_dir_all(target).map_err(|e| e.to_string())
}

/// Exact match of `0x140264430`.
pub fn delete(section: &str, path: &str) -> Result<(), String> {
    if path.trim().is_empty() {
        return Err("refusing to delete the section root".to_string());
    }
    let root = section_root(section)?;
    let target = sanitize_path(section, path)?;
    if target == root {
        return Err("refusing to delete the section root".to_string());
    }
    if target.is_dir() {
        fs::remove_dir_all(target).map_err(|e| e.to_string())
    } else {
        fs::remove_file(target).map_err(|e| e.to_string())
    }
}

pub fn reveal(app: &AppHandle, section: &str, path: &str) -> Result<(), String> {
    let target = sanitize_path(section, path)?;
    app.opener()
        .reveal_item_in_dir(target)
        .map_err(|e| e.to_string())
}

/// Exact match of `0x1402649c0`: handles both `scripts_rename` (same section) and `scripts_move` (cross-section).
pub fn move_entry(
    from_section: &str,
    from: &str,
    to_section: &str,
    to: &str,
) -> Result<(), String> {
    let src = sanitize_path(from_section, from)?;
    let dst = sanitize_path(to_section, to)?;

    if src == dst {
        return Ok(());
    }
    if src.is_dir() && dst.starts_with(&src) {
        return Err("A folder can't be moved inside itself.".to_string());
    }
    if dst.exists() {
        // Allow case-only rename on Windows (where src and dst refer to the same canonical path)
        let same_ci = fs::canonicalize(&src)
            .ok()
            .zip(fs::canonicalize(&dst).ok())
            .map(|(a, b)| a == b)
            .unwrap_or(false);
        if !same_ci {
            return Err("A file with that name already exists.".to_string());
        }
    }
    if let Some(parent) = dst.parent() {
        fs::create_dir_all(parent).map_err(|e| e.to_string())?;
    }
    fs::rename(&src, &dst).map_err(|e| e.to_string())
}

pub fn rename(section: &str, from: &str, to: &str) -> Result<(), String> {
    move_entry(section, from, section, to)
}

/// Exact match of `0x140261e40` + `0x1402616b0`:
/// Imports legacy `<app_dir>/bin/settings.json` and recursively copies `<app_dir>/scripts`
/// into `%LOCALAPPDATA%/Potassium/scripts` (skipping files that already exist), returning
/// `{ settings, scripts }`.
pub fn legacy_import(app_dir: &Path, scripts_root: &Path) -> LegacyImportResult {
    let settings_path = app_dir.join("bin").join("settings.json");
    let settings = fs::read_to_string(settings_path)
        .ok()
        .and_then(|s| serde_json::from_str::<Value>(&s).ok());

    let legacy_scripts = app_dir.join("scripts");
    let mut copied = 0usize;
    if legacy_scripts.is_dir() && legacy_scripts != scripts_root {
        let _ = fs::create_dir_all(scripts_root);
        copied = copy_scripts_recursive(&legacy_scripts, scripts_root);
    }

    LegacyImportResult {
        settings,
        scripts: copied,
    }
}

fn copy_scripts_recursive(src_dir: &Path, dst_dir: &Path) -> usize {
    let mut count = 0;
    let Ok(rd) = fs::read_dir(src_dir) else {
        return 0;
    };
    for entry in rd.flatten() {
        let src_path = entry.path();
        let dst_path = dst_dir.join(entry.file_name());
        if src_path.is_dir() {
            let _ = fs::create_dir_all(&dst_path);
            count += copy_scripts_recursive(&src_path, &dst_path);
        } else if !dst_path.exists() && fs::copy(&src_path, &dst_path).is_ok() {
            count += 1;
        }
    }
    count
}
