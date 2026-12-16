//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x140351150..0x140351d45, 0x140352250..0x140352334, 0x140352340..0x140352540, 0x140352610..0x140352b2d, 0x140352c80..0x140352f23, 0x140353010..0x14035315b
//! Original Path  : src-tauri/src/injector.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\injector.rs`):
//! - `attach`:               `0x140351150..0x140351d45` (line 323)
//! - `is_roblox_running`:    `0x140352250..0x140352334`
//! - `process_image_path`:   `0x140352340..0x140352540` (line 189)
//! - `list_pids_by_name`:    `0x140352610..0x140352b2d`
//! - `AttachError` Serde:    `0x140352c80..0x140352f23`
//! - `kill_pid`:             `0x140353010..0x14035315b`
//! - `is_process_old_enough`:`0x1403549d0..0x140354ba8`

use std::collections::HashSet;
use std::os::windows::process::CommandExt;
use std::path::PathBuf;
use std::process::Command;
use std::sync::Mutex;
use std::time::{SystemTime, UNIX_EPOCH};

use serde::Serialize;
use windows::core::PWSTR;
use windows::Win32::Foundation::{CloseHandle, FILETIME, INVALID_HANDLE_VALUE};
use windows::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, Process32FirstW, Process32NextW, PROCESSENTRY32W, TH32CS_SNAPPROCESS,
};
use windows::Win32::System::Threading::{
    GetProcessTimes, OpenProcess, QueryFullProcessImageNameW, TerminateProcess,
    PROCESS_NAME_WIN32, PROCESS_QUERY_LIMITED_INFORMATION, PROCESS_TERMINATE,
};

const ROBLOX_PROCESS: &str = "RobloxPlayerBeta.exe";
const INJECTOR_EXE: &str = "Potassium.exe"; // inside `bin/Potassium.exe`
const CREATE_NO_WINDOW: u32 = 0x0800_0000;
const AUTO_ATTACH_MIN_AGE_SECS: u64 = 5; // `0x9502f9` << 9 = 5,000,000,000 ns (5.0s) @ 0x140354b9c
const WINDOWS_EPOCH_DIFF_100NS: u64 = 116_444_736_000_000_000; // 0x019db1ded53e8000

static ATTEMPTED_PIDS: Mutex<Option<HashSet<u32>>> = Mutex::new(None);

/// Exact serialization layout recovered from `0x140352c80`:
/// `#[serde(tag = "kind", rename_all = "camelCase")]`
#[derive(Debug, Clone, Serialize)]
#[serde(tag = "kind", rename_all = "camelCase")]
pub enum AttachError {
    #[serde(rename_all = "camelCase")]
    ChannelMismatch {
        pid: u32,
        install_dir: Option<String>,
    },
    Message {
        message: String,
    },
}

impl From<String> for AttachError {
    fn from(message: String) -> Self {
        AttachError::Message { message }
    }
}

/// Exact match of `0x140352610`: enumerates all PIDs whose exe filename matches `target`
/// (case-insensitive ASCII comparison).
pub fn list_pids_by_name(target: &str) -> Vec<u32> {
    let mut pids = Vec::new();
    unsafe {
        let Ok(snap) = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0) else {
            return pids;
        };
        if snap == INVALID_HANDLE_VALUE {
            return pids;
        }
        let mut entry = PROCESSENTRY32W {
            dwSize: std::mem::size_of::<PROCESSENTRY32W>() as u32,
            ..Default::default()
        };
        if Process32FirstW(snap, &mut entry).is_ok() {
            loop {
                let len = entry
                    .szExeFile
                    .iter()
                    .position(|&c| c == 0)
                    .unwrap_or(entry.szExeFile.len());
                let name = String::from_utf16_lossy(&entry.szExeFile[..len]);
                if name.eq_ignore_ascii_case(target) {
                    pids.push(entry.th32ProcessID);
                }
                if Process32NextW(snap, &mut entry).is_err() {
                    break;
                }
            }
        }
        let _ = CloseHandle(snap);
    }
    pids
}

/// Exact match of `0x140352250`.
pub fn is_roblox_pid(pid: u32) -> bool {
    list_pids_by_name(ROBLOX_PROCESS).contains(&pid)
}

/// Exact match of `0x140352340` (line 189): queries full Win32 image path with a 32768-wchar buffer (`0x8000`).
pub fn process_image_path(pid: u32) -> Option<PathBuf> {
    unsafe {
        let handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid).ok()?;
        let mut buf = vec![0u16; 0x8000];
        let mut len = buf.len() as u32;
        let res = QueryFullProcessImageNameW(
            handle,
            PROCESS_NAME_WIN32,
            PWSTR(buf.as_mut_ptr()),
            &mut len,
        );
        let _ = CloseHandle(handle);
        res.ok()?;
        let s = String::from_utf16_lossy(&buf[..len as usize]);
        Some(PathBuf::from(s))
    }
}

/// Exact match of `0x1403549d0`: when `auto == true`, skips Roblox processes younger than 5.0 seconds.
fn is_ready_for_attach(pid: u32, auto: bool) -> bool {
    if !auto {
        return true;
    }
    unsafe {
        let Ok(handle) = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid) else {
            return false;
        };
        let (mut creation, mut exit, mut kernel, mut user) = (
            FILETIME::default(),
            FILETIME::default(),
            FILETIME::default(),
            FILETIME::default(),
        );
        let res = GetProcessTimes(handle, &mut creation, &mut exit, &mut kernel, &mut user);
        let _ = CloseHandle(handle);
        if res.is_err() {
            return false;
        }
        let Ok(now) = SystemTime::now().duration_since(UNIX_EPOCH) else {
            return false;
        };
        let now_100ns = (now.as_nanos() / 100) as u64 + WINDOWS_EPOCH_DIFF_100NS;
        let created_100ns =
            ((creation.dwHighDateTime as u64) << 32) | (creation.dwLowDateTime as u64);
        let elapsed_ns = now_100ns.saturating_sub(created_100ns).saturating_mul(100);
        elapsed_ns >= AUTO_ATTACH_MIN_AGE_SECS * 1_000_000_000
    }
}

/// Exact match of `0x140353010`: terminates a single PID (`OpenProcess(PROCESS_TERMINATE)` + `TerminateProcess`).
pub fn kill_pid(pid: u32) -> Result<(), String> {
    unsafe {
        let Ok(handle) = OpenProcess(PROCESS_TERMINATE, false, pid) else {
            return Ok(());
        };
        let res = TerminateProcess(handle, 1);
        let _ = CloseHandle(handle);
        res.map_err(|e| format!("could not close the Roblox client: {e}"))
    }
}

pub fn kill_clients(pids: &[u32]) -> Result<(), String> {
    for &pid in pids {
        kill_pid(pid)?;
    }
    Ok(())
}

/// Exact match of `0x140351150` (line 323):
/// 1. Lists all running `RobloxPlayerBeta.exe` PIDs; returns `"No Roblox client found. Start the game, then attach."` if empty.
/// 2. Prunes dead PIDs from `ATTEMPTED_PIDS` and skips already-connected or too-new (`auto` < 5s) PIDs.
/// 3. For each candidate PID, executes `<app_dir>/bin/Potassium.exe <pid>` with `CREATE_NO_WINDOW`.
///    - Exit code `0`: records PID as attempted and appends to injected list.
///    - Exit code `5`: returns `AttachError::ChannelMismatch { pid, install_dir }` (parent of `process_image_path(pid)`).
///    - Any other non-zero exit code: returns `AttachError::Message { message: "Injection failed (exit code <code>)." }`.
///    - Missing binary: returns `"Injector not found. Turn off your antivirus and restart Potassium."`.
pub fn attach(connected_pids: &HashSet<u32>, auto: bool) -> Result<Vec<u32>, AttachError> {
    let all_pids = list_pids_by_name(ROBLOX_PROCESS);
    if all_pids.is_empty() {
        return Err(AttachError::Message {
            message: "No Roblox client found. Start the game, then attach.".to_string(),
        });
    }

    let mut attempted_guard = ATTEMPTED_PIDS.lock().unwrap();
    let attempted = attempted_guard.get_or_insert_with(HashSet::new);
    attempted.retain(|pid| all_pids.contains(pid));

    let candidates: Vec<u32> = all_pids
        .iter()
        .copied()
        .filter(|pid| {
            !connected_pids.contains(pid)
                && (!auto || !attempted.contains(pid))
                && is_ready_for_attach(*pid, auto)
        })
        .collect();

    let mut injected = Vec::new();
    for pid in candidates {
        let app_dir = crate::files::app_dir().map_err(AttachError::from)?;
        let injector_path = app_dir.join("bin").join(INJECTOR_EXE);
        if !injector_path.exists() {
            return Err(AttachError::Message {
                message: "Injector not found. Turn off your antivirus and restart Potassium."
                    .to_string(),
            });
        }

        let status = Command::new(&injector_path)
            .arg(pid.to_string())
            .current_dir(&app_dir)
            .creation_flags(CREATE_NO_WINDOW)
            .status()
            .map_err(|e| AttachError::Message {
                message: e.to_string(),
            })?;

        match status.code().unwrap_or(-1) {
            0 => {
                attempted.insert(pid);
                injected.push(pid);
            }
            5 => {
                let install_dir = process_image_path(pid)
                    .and_then(|p| p.parent().map(|d| d.to_string_lossy().into_owned()));
                return Err(AttachError::ChannelMismatch { pid, install_dir });
            }
            code => {
                return Err(AttachError::Message {
                    message: format!("Injection failed (exit code {code})."),
                });
            }
        }
    }

    Ok(injected)
}
