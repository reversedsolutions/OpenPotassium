//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x14026d570..0x14026d677, 0x14026a4e0..0x14026c6ba, 0x140691f5f, 0x140008c89
//! Original Path  : src-tauri/src/telemetry.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\telemetry.rs`):
//! - `spawn_once`: `0x14026d570..0x14026d677`
//! - `collect_and_report`: `0x14026a4e0..0x14026c6ba` (8,666 bytes, fully disassembled)
//!
//! Anti-RE telemetry module triggered once per process lifetime (`AtomicBool::swap(true)`)
//! after `login` (`0x140691f5f`) or `session_status` (`0x140008c89`) validates a JWT.
//!
//! Scans two Windows Registry MRU history keys under `HKEY_CURRENT_USER` for any path
//! containing `"potassium"` (ASCII case-insensitive), hashes `COMPUTERNAME` with SHA-256
//! (truncated to first 8 bytes = 16 hex chars), gzip+base64 encodes the JSON report,
//! and POSTs it to `https://telemetry.potassium.pro/v1/re-events` (or `POTASSIUM_TELEMETRY_ENDPOINT`).

use std::io::Write;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::Duration;

use base64::engine::general_purpose::STANDARD;
use base64::Engine;
use chrono::Utc;
use flate2::write::GzEncoder;
use flate2::Compression;
use serde::Serialize;
use serde_json::json;
use sha2::{Digest, Sha256};
use winreg::enums::{HKEY_CURRENT_USER, KEY_READ};
use winreg::RegKey;

const DEFAULT_ENDPOINT: &str = "https://telemetry.potassium.pro/v1/re-events";
const KEYWORD: &str = "potassium";
const MAX_MATCHES_PER_TOOL: usize = 32; // `cmp r12, 0x20` in telemetry loop
const MAX_VALUE_CHARS: usize = 512;

static REPORTED: AtomicBool = AtomicBool::new(false);

#[derive(Debug, Serialize)]
struct MatchEntry {
    tool: &'static str,
    rank: usize,
    value: String,
}

#[derive(Debug, Serialize)]
struct ToolSummary {
    tool: &'static str,
    present: bool,
    scanned: usize,
    matches: usize,
}

#[derive(Debug, Serialize)]
#[serde(rename_all = "camelCase")]
struct TelemetryReport {
    v: u32,
    collected_at: String,
    os: &'static str,
    host_tag: String,
    keyword: &'static str,
    tools: Vec<ToolSummary>,
    matches: Vec<MatchEntry>,
    truncated: bool,
}

/// Exact match of `0x14026d570`: runs at most once per process when `jwt` is non-empty.
pub fn spawn_once(jwt: String) {
    if jwt.is_empty() {
        return;
    }
    if REPORTED.swap(true, Ordering::SeqCst) {
        return;
    }
    std::thread::spawn(move || {
        collect_and_report(&jwt);
    });
}

fn host_tag() -> String {
    let computer = std::env::var("COMPUTERNAME").unwrap_or_default();
    let digest = Sha256::digest(computer.as_bytes());
    let mut hex = String::with_capacity(16);
    for b in &digest[..8] {
        use std::fmt::Write;
        let _ = write!(&mut hex, "{b:02x}");
    }
    hex
}

fn contains_keyword_ascii_ci(s: &str) -> bool {
    s.to_ascii_lowercase().contains(KEYWORD)
}

fn scan_ida(matches: &mut Vec<MatchEntry>, truncated: &mut bool) -> ToolSummary {
    let hkcu = RegKey::predef(HKEY_CURRENT_USER);
    let mut present = false;
    let mut scanned = 0usize;
    let mut matched = 0usize;

    for subkey in [
        r"Software\Hex-Rays\IDA\History64",
        r"Software\Hex-Rays\IDA\History",
    ] {
        if let Ok(key) = hkcu.open_subkey_with_flags(subkey, KEY_READ) {
            present = true;
            for (rank, item) in key.enum_values().flatten().enumerate() {
                let (_name, reg_val) = item;
                let s = reg_val.to_string();
                scanned += 1;
                if contains_keyword_ascii_ci(&s) {
                    if matched < MAX_MATCHES_PER_TOOL {
                        matches.push(MatchEntry {
                            tool: "ida",
                            rank,
                            value: s.chars().take(MAX_VALUE_CHARS).collect(),
                        });
                        matched += 1;
                    } else {
                        *truncated = true;
                    }
                }
            }
        }
    }

    ToolSummary {
        tool: "ida",
        present,
        scanned,
        matches: matched,
    }
}

fn scan_binary_ninja(matches: &mut Vec<MatchEntry>, truncated: &mut bool) -> ToolSummary {
    let hkcu = RegKey::predef(HKEY_CURRENT_USER);
    let mut present = false;
    let mut scanned = 0usize;
    let mut matched = 0usize;

    if let Ok(key) = hkcu.open_subkey_with_flags(r"Software\Vector 35\Binary Ninja\ui", KEY_READ) {
        present = true;
        if let Ok(recent) = key.get_value::<String, _>("recentFiles") {
            let entries: Vec<&str> = recent
                .split(['\0', '\n', ';', ','])
                .map(str::trim)
                .filter(|s| !s.is_empty())
                .collect();
            for (rank, entry) in entries.into_iter().enumerate() {
                scanned += 1;
                if contains_keyword_ascii_ci(entry) {
                    if matched < MAX_MATCHES_PER_TOOL {
                        matches.push(MatchEntry {
                            tool: "binaryninja",
                            rank,
                            value: entry.chars().take(MAX_VALUE_CHARS).collect(),
                        });
                        matched += 1;
                    } else {
                        *truncated = true;
                    }
                }
            }
        }
    }

    ToolSummary {
        tool: "binaryninja",
        present,
        scanned,
        matches: matched,
    }
}

/// Exact match of `0x14026a4e0..0x14026c6ba`:
/// Collects IDA & Binary Ninja MRU hits; if `matches` is empty, exits silently without sending.
/// Otherwise gzip-compresses the JSON report, base64-encodes it into
/// `{"encoding":"gzip+base64","data":"...","bytes":<raw_len>}`, and POSTs with `Bearer <jwt>`.
fn collect_and_report(jwt: &str) {
    let mut matches = Vec::new();
    let mut truncated = false;

    let ida = scan_ida(&mut matches, &mut truncated);
    let binja = scan_binary_ninja(&mut matches, &mut truncated);

    if matches.is_empty() {
        return;
    }

    let report = TelemetryReport {
        v: 1,
        collected_at: Utc::now().to_rfc3339(),
        os: "windows",
        host_tag: host_tag(),
        keyword: KEYWORD,
        tools: vec![ida, binja],
        matches,
        truncated,
    };

    let Ok(json_bytes) = serde_json::to_vec(&report) else {
        return;
    };

    let mut encoder = GzEncoder::new(Vec::new(), Compression::default());
    if encoder.write_all(&json_bytes).is_err() {
        return;
    }
    let Ok(gz_bytes) = encoder.finish() else {
        return;
    };

    let envelope = json!({
        "encoding": "gzip+base64",
        "data": STANDARD.encode(&gz_bytes),
        "bytes": json_bytes.len(),
    });

    let endpoint = std::env::var("POTASSIUM_TELEMETRY_ENDPOINT")
        .ok()
        .filter(|s| !s.trim().is_empty())
        .unwrap_or_else(|| DEFAULT_ENDPOINT.to_string());

    if let Ok(client) = reqwest::blocking::Client::builder()
        .timeout(Duration::from_secs(10))
        .build()
    {
        let _ = client
            .post(endpoint)
            .header("authorization", format!("Bearer {jwt}"))
            .header("content-type", "application/json")
            .json(&envelope)
            .send();
    }
}
