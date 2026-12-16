//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x140423810..0x140423d64, 0x1404241d0..0x140424875, 0x140424ef0..0x1404257c8, 0x140425bc0..0x140425db1, 0x140425df0..0x14042603d, 0x1404260f0..0x140426388
//! Original Path  : src-tauri/src/integrations.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\integrations.rs`):
//! - `find_claude_cli`:     `0x140423810..0x140423d64`
//! - `run_claude_cli`:      `0x1404241d0..0x140424875`
//! - `disconnect`:          `0x140424ef0..0x1404257c8` (line 400)
//! - `check_json`:          `0x140425bc0..0x140425db1`
//! - `check_toml`:          `0x140425df0..0x14042603d`
//! - `atomic_write`:        `0x1404260f0..0x140426388`
//! - `config_dir`:          `0x140426620..0x140426875`
//! - `config_path`:         `0x140426980..0x140426bf4`
//! - `backup_file`:         `0x140426d20..0x140426f57`
//! - `connect`:             `0x140427090..0x140428da1` (lines 192..388)
//! - `IntegrationInfo` Ser: `0x14043b660..0x14043bcd0`

use std::env;
use std::fs;
use std::os::windows::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::Command;

use serde::Serialize;
use serde_json::{json, Map, Value};
use toml_edit::{DocumentMut, Item, Table};

use crate::mcp::McpStatus;

const CREATE_NO_WINDOW: u32 = 0x0800_0000;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ClientId {
    ClaudeCode,
    Codex,
    Cursor,
    VsCode,
}

impl ClientId {
    pub fn from_str(id: &str) -> Result<Self, String> {
        match id {
            "claude-code" => Ok(Self::ClaudeCode),
            "codex" => Ok(Self::Codex),
            "cursor" => Ok(Self::Cursor),
            "vscode" => Ok(Self::VsCode),
            other => Err(format!("unknown integration: {other}")),
        }
    }

    pub fn id(self) -> &'static str {
        match self {
            Self::ClaudeCode => "claude-code",
            Self::Codex => "codex",
            Self::Cursor => "cursor",
            Self::VsCode => "vscode",
        }
    }

    pub fn label(self) -> &'static str {
        match self {
            Self::ClaudeCode => "Claude Code",
            Self::Codex => "Codex",
            Self::Cursor => "Cursor",
            Self::VsCode => "VS Code",
        }
    }

    pub fn all() -> [Self; 4] {
        [Self::ClaudeCode, Self::Codex, Self::Cursor, Self::VsCode]
    }
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub enum IntegrationState {
    Missing,
    NotConnected,
    Outdated,
    Connected,
    Unreadable,
}

#[derive(Debug, Clone, Serialize)]
pub struct IntegrationInfo {
    pub id: &'static str,
    pub label: &'static str,
    pub path: Option<String>,
    pub state: IntegrationState,
}

/// Exact match of `0x140426620`: resolves config directory per AI client.
fn config_dir(client: ClientId) -> Option<PathBuf> {
    match client {
        ClientId::ClaudeCode => env::var_os("CLAUDE_CONFIG_DIR")
            .filter(|v| !v.is_empty())
            .map(PathBuf::from)
            .or_else(|| env::var_os("USERPROFILE").map(PathBuf::from)),
        ClientId::Codex => env::var_os("USERPROFILE").map(|u| PathBuf::from(u).join(".codex")),
        ClientId::Cursor => env::var_os("USERPROFILE").map(|u| PathBuf::from(u).join(".cursor")),
        ClientId::VsCode => env::var_os("APPDATA").map(|a| PathBuf::from(a).join("Code").join("User")),
    }
}

/// Exact match of `0x140426980`: resolves full config file path per AI client.
fn config_path(client: ClientId) -> Option<PathBuf> {
    let dir = config_dir(client)?;
    Some(match client {
        ClientId::ClaudeCode => dir.join(".claude.json"),
        ClientId::Codex => dir.join("config.toml"),
        ClientId::Cursor | ClientId::VsCode => dir.join("mcp.json"),
    })
}

/// Exact match of `0x140423810`: locates `claude.exe` or `claude.cmd` in
/// `%USERPROFILE%\.local\bin\claude.exe`, `%APPDATA%\npm\claude.cmd`, or `%PATH%`.
fn find_claude_cli() -> Option<PathBuf> {
    if let Some(home) = env::var_os("USERPROFILE") {
        let p = PathBuf::from(home).join(".local").join("bin").join("claude.exe");
        if p.exists() {
            return Some(p);
        }
    }
    if let Some(appdata) = env::var_os("APPDATA") {
        let p = PathBuf::from(appdata).join("npm").join("claude.cmd");
        if p.exists() {
            return Some(p);
        }
    }
    if let Some(path_var) = env::var_os("PATH") {
        for dir in env::split_paths(&path_var) {
            for candidate in ["claude.exe", "claude.cmd"] {
                let p = dir.join(candidate);
                if p.exists() {
                    return Some(p);
                }
            }
        }
    }
    None
}

/// Exact match of `0x1404241d0`: runs Claude CLI directly if `.exe`, or via `cmd.exe /C` if `.cmd`.
fn run_claude_cli(args: &[&str]) -> Result<(), String> {
    let cli = find_claude_cli()
        .ok_or_else(|| "the Claude Code CLI isn't on this machine".to_string())?;
    let is_exe = cli
        .extension()
        .and_then(|e| e.to_str())
        .map(|e| e.eq_ignore_ascii_case("exe"))
        .unwrap_or(false);

    let mut cmd = if is_exe {
        Command::new(&cli)
    } else {
        let mut c = Command::new("cmd.exe");
        c.arg("/C").arg(&cli);
        c
    };
    cmd.args(args).creation_flags(CREATE_NO_WINDOW);

    let out = cmd
        .output()
        .map_err(|e| format!("could not run claude: {e}"))?;
    if !out.status.success() {
        let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
        let msg = if stderr.is_empty() {
            "claude exited with an error".to_string()
        } else {
            stderr
        };
        return Err(msg);
    }
    Ok(())
}

/// Exact match of `0x140426d20`: creates `<path>.potassium.bak` once if not already backed up.
fn backup_file(path: &Path) -> Result<(), String> {
    if !path.exists() {
        return Ok(());
    }
    let bak = PathBuf::from(format!("{}.potassium.bak", path.display()));
    if !bak.exists() {
        fs::copy(path, &bak).map_err(|e| format!("could not back up {}: {e}", path.display()))?;
    }
    Ok(())
}

/// Exact match of `0x1404260f0`: writes `<path>.potassium.tmp` then atomically renames over `<path>`.
fn atomic_write(path: &Path, content: &str) -> Result<(), String> {
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent).map_err(|e| e.to_string())?;
    }
    let tmp = path.with_extension("potassium.tmp");
    fs::write(&tmp, content).map_err(|e| e.to_string())?;
    fs::rename(&tmp, path).map_err(|e| e.to_string())
}

/// Exact match of `0x140425bc0`: inspects JSON (`servers` for VS Code, `mcpServers` for Claude/Cursor).
fn check_json_state(path: &Path, root_key: &str, mcp: &McpStatus) -> IntegrationState {
    let Ok(raw) = fs::read_to_string(path) else {
        return IntegrationState::NotConnected;
    };
    let Ok(val) = serde_json::from_str::<Value>(&raw) else {
        return IntegrationState::Unreadable;
    };
    let Some(entry) = val.get(root_key).and_then(|m| m.get("potassium")) else {
        return IntegrationState::NotConnected;
    };
    let url_ok = entry.get("url").and_then(Value::as_str) == Some(mcp.url.as_str());
    let expected_auth = format!("Bearer {}", mcp.token);
    let auth_ok = entry
        .get("headers")
        .and_then(|h| h.get("Authorization"))
        .and_then(Value::as_str)
        == Some(expected_auth.as_str());
    if url_ok && auth_ok {
        IntegrationState::Connected
    } else {
        IntegrationState::Outdated
    }
}

/// Exact match of `0x140425df0`: inspects Codex `config.toml` `[mcp_servers.potassium]`.
fn check_toml_state(path: &Path, mcp: &McpStatus) -> IntegrationState {
    let Ok(raw) = fs::read_to_string(path) else {
        return IntegrationState::NotConnected;
    };
    let Ok(doc) = raw.parse::<DocumentMut>() else {
        return IntegrationState::Unreadable;
    };
    let Some(entry) = doc
        .get("mcp_servers")
        .and_then(Item::as_table_like)
        .and_then(|t| t.get("potassium"))
        .and_then(Item::as_table_like)
    else {
        return IntegrationState::NotConnected;
    };
    let url_ok = entry.get("url").and_then(Item::as_str) == Some(mcp.url.as_str());
    let expected_auth = format!("Bearer {}", mcp.token);
    let auth_ok = entry
        .get("http_headers")
        .and_then(Item::as_table_like)
        .and_then(|h| h.get("Authorization"))
        .and_then(Item::as_str)
        == Some(expected_auth.as_str());
    if url_ok && auth_ok {
        IntegrationState::Connected
    } else {
        IntegrationState::Outdated
    }
}

pub fn status_all(mcp: &McpStatus) -> Vec<IntegrationInfo> {
    ClientId::all()
        .into_iter()
        .map(|client| {
            let path = config_path(client);
            let installed = match client {
                ClientId::ClaudeCode => find_claude_cli().is_some(),
                _ => config_dir(client).is_some_and(|d| d.exists()),
            };
            let state = if !installed {
                IntegrationState::Missing
            } else if let Some(ref p) = path {
                match client {
                    ClientId::Codex => check_toml_state(p, mcp),
                    ClientId::VsCode => check_json_state(p, "servers", mcp),
                    ClientId::ClaudeCode | ClientId::Cursor => {
                        check_json_state(p, "mcpServers", mcp)
                    }
                }
            } else {
                IntegrationState::Missing
            };
            IntegrationInfo {
                id: client.id(),
                label: client.label(),
                path: path.map(|p| p.to_string_lossy().into_owned()),
                state,
            }
        })
        .collect()
}

/// Exact match of `0x140427090`: registers Potassium MCP server in the chosen AI client.
pub fn connect(client_str: &str, mcp: &McpStatus) -> Result<(), String> {
    let client = ClientId::from_str(client_str)?;
    let auth_value = format!("Bearer {}", mcp.token);

    if client == ClientId::ClaudeCode {
        let _ = run_claude_cli(&["mcp", "remove", "-s", "user", "potassium"]);
        let header = format!("Authorization: {auth_value}");
        return run_claude_cli(&[
            "mcp", "add", "-s", "user", "-t", "http", "potassium", &mcp.url, "-H", &header,
        ]);
    }

    let path = config_path(client)
        .ok_or_else(|| "could not resolve the config path".to_string())?;
    backup_file(&path)?;

    if client == ClientId::Codex {
        let raw = fs::read_to_string(&path).unwrap_or_default();
        let mut doc = raw.parse::<DocumentMut>().map_err(|e| e.to_string())?;
        if !doc.contains_key("mcp_servers") {
            doc["mcp_servers"] = Item::Table(Table::new());
        }
        let servers = doc["mcp_servers"].as_table_mut().unwrap();
        let mut entry = Table::new();
        entry["url"] = toml_edit::value(mcp.url.clone());
        let mut headers = Table::new();
        headers["Authorization"] = toml_edit::value(auth_value);
        entry["http_headers"] = Item::Table(headers);
        entry["enabled"] = toml_edit::value(true);
        servers["potassium"] = Item::Table(entry);
        return atomic_write(&path, &doc.to_string());
    }

    let root_key = if client == ClientId::VsCode {
        "servers"
    } else {
        "mcpServers"
    };
    let mut doc: Value = if path.exists() {
        let raw = fs::read_to_string(&path).map_err(|e| e.to_string())?;
        serde_json::from_str(&raw).map_err(|e| e.to_string())?
    } else {
        json!({})
    };

    let obj = doc.as_object_mut().ok_or_else(|| "invalid config root".to_string())?;
    let servers = obj
        .entry(root_key)
        .or_insert_with(|| Value::Object(Map::new()))
        .as_object_mut()
        .ok_or_else(|| "invalid servers map".to_string())?;

    let entry = if client == ClientId::VsCode {
        json!({
            "type": "http",
            "url": mcp.url,
            "headers": {
                "Authorization": auth_value
            }
        })
    } else {
        json!({
            "url": mcp.url,
            "headers": {
                "Authorization": auth_value
            }
        })
    };
    servers.insert("potassium".to_string(), entry);
    let formatted = serde_json::to_string_pretty(&doc).map_err(|e| e.to_string())?;
    atomic_write(&path, &format!("{formatted}\n"))
}

/// Exact match of `0x140424ef0`: removes the `potassium` entry from the chosen AI client.
pub fn disconnect(client_str: &str) -> Result<(), String> {
    let client = ClientId::from_str(client_str)?;
    if client == ClientId::ClaudeCode {
        return run_claude_cli(&["mcp", "remove", "-s", "user", "potassium"]);
    }

    let path = config_path(client)
        .ok_or_else(|| "could not resolve the config path".to_string())?;
    if !path.exists() {
        return Ok(());
    }
    backup_file(&path)?;

    if client == ClientId::Codex {
        let raw = fs::read_to_string(&path).map_err(|e| e.to_string())?;
        let mut doc = raw.parse::<DocumentMut>().map_err(|e| e.to_string())?;
        if let Some(servers) = doc.get_mut("mcp_servers").and_then(Item::as_table_mut) {
            servers.remove("potassium");
        }
        return atomic_write(&path, &doc.to_string());
    }

    let root_key = if client == ClientId::VsCode {
        "servers"
    } else {
        "mcpServers"
    };
    let raw = fs::read_to_string(&path).map_err(|e| e.to_string())?;
    let mut doc: Value = serde_json::from_str(&raw).map_err(|e| e.to_string())?;
    if let Some(servers) = doc.get_mut(root_key).and_then(Value::as_object_mut) {
        servers.remove("potassium");
    }
    let formatted = serde_json::to_string_pretty(&doc).map_err(|e| e.to_string())?;
    atomic_write(&path, &format!("{formatted}\n"))
}
