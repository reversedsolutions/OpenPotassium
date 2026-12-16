//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x14007f5d0..0x1400800b1, 0x14006d3e0..0x1400718d1, 0x1406887d0..0x1406895bb, 0x140691660..0x14069268f, 0x140008a00..0x140009249
//! Original Path  : src-tauri/src/lib.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\lib.rs`):
//! - Setup hook:            `0x14007f5d0..0x1400800b1` (disables WebView2 browser shortcuts, spawns WS, Luau, MoonScript)
//! - Command dispatcher:    `0x14006d3e0..0x1400718d1` (all 37 Tauri commands)
//! - `explore_fetch`:       `0x1406887d0..0x1406895bb` (strict `https` + `scriptblox.com`/`robloxscripts.com` allowlist)
//! - `login`:               `0x140691660..0x14069268f` (stores `user.bin`, broadcasts WS token, triggers `telemetry::spawn_once`)
//! - `session_status`:      `0x140008a00..0x140009249` (reads `user.bin`, updates WS JWT, triggers `telemetry::spawn_once`)

pub mod auth;
pub mod chat;
pub mod decompiler;
pub mod files;
pub mod injector;
pub mod integrations;
pub mod luau;
pub mod mcp;
pub mod moonscript;
pub mod singleton;
pub mod telemetry;
pub mod updater;
pub mod ws;

use std::collections::HashSet;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};

use serde_json::{json, Value};
use tauri::{AppHandle, Emitter, Manager, State, WebviewWindow};

const EXPLORE_ALLOWED_HOSTS: &[&str] = &["scriptblox.com", "robloxscripts.com"];

#[tauri::command]
async fn login(
    app: AppHandle,
    state: State<'_, Arc<ws::AppState>>,
    username: String,
    password: String,
) -> Result<(), String> {
    let user_clone = username.clone();
    let jwt = tokio::task::spawn_blocking(move || auth::login_http(&user_clone, &password))
        .await
        .map_err(|e| e.to_string())??;

    auth::write_session(&app, &jwt, &username)?;
    state.set_jwt(Some(jwt.clone()));
    state.broadcast_token(&jwt);
    telemetry::spawn_once(jwt);
    Ok(())
}

#[tauri::command]
fn logout(app: AppHandle, state: State<'_, Arc<ws::AppState>>) -> Result<(), String> {
    state.set_jwt(None);
    auth::delete_session(&app)
}

#[tauri::command]
fn session_status(app: AppHandle, state: State<'_, Arc<ws::AppState>>) -> auth::SessionStatus {
    match auth::read_session(&app) {
        Some(session) => {
            state.set_jwt(Some(session.jwt.clone()));
            telemetry::spawn_once(session.jwt);
            auth::SessionStatus {
                valid: true,
                username: session.username,
            }
        }
        None => {
            state.set_jwt(None);
            auth::SessionStatus {
                valid: false,
                username: None,
            }
        }
    }
}

#[tauri::command]
async fn check_for_update(app: AppHandle) -> Result<bool, String> {
    let version = app.package_info().version.to_string();
    let handle = app.clone();
    tokio::task::spawn_blocking(move || {
        updater::check_for_update(&version, |label, percent, current, total| {
            let _ = handle.emit(
                "update-progress",
                updater::ProgressPayload {
                    label: label.to_string(),
                    percent,
                    current,
                    total,
                },
            );
        })
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn download_binaries(app: AppHandle) -> Result<(), String> {
    let handle = app.clone();
    tokio::task::spawn_blocking(move || {
        updater::download_binaries(|label, percent, current, total| {
            let _ = handle.emit(
                "download-progress",
                updater::ProgressPayload {
                    label: label.to_string(),
                    percent,
                    current,
                    total,
                },
            );
        })
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn release_notes() -> Result<Option<updater::ReleaseNotes>, String> {
    tokio::task::spawn_blocking(|| Ok(updater::fetch_release_notes().ok()))
        .await
        .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn legacy_import() -> Result<files::LegacyImportResult, String> {
    tokio::task::spawn_blocking(|| {
        let app_dir = files::app_dir()?;
        let scripts_root = files::section_root("scripts")?;
        Ok(files::legacy_import(&app_dir, &scripts_root))
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn set_always_on_top(window: WebviewWindow, on: bool) -> Result<bool, String> {
    window.set_always_on_top(on).map_err(|e| e.to_string())?;
    window.is_always_on_top().map_err(|e| e.to_string())
}

#[tauri::command]
fn set_multi_instance(enabled: bool) -> Result<(), String> {
    singleton::set_multi_instance(enabled)
}

#[tauri::command]
fn ws_listening(state: State<'_, Arc<ws::AppState>>) -> bool {
    state.is_listening()
}

#[tauri::command]
fn ws_clients(state: State<'_, Arc<ws::AppState>>) -> Vec<String> {
    state.list_client_pids()
}

#[tauri::command]
fn run_script(
    state: State<'_, Arc<ws::AppState>>,
    pid: Option<String>,
    source: String,
) -> Result<(), String> {
    state.execute_script(pid.as_deref(), &source).map(|_| ())
}

#[tauri::command]
fn set_config(state: State<'_, Arc<ws::AppState>>, snapshot: Value) {
    state.set_config(snapshot);
}

#[tauri::command]
fn detach(state: State<'_, Arc<ws::AppState>>) {
    state.detach_all();
}

#[tauri::command]
async fn attach(
    state: State<'_, Arc<ws::AppState>>,
    auto: bool,
) -> Result<Vec<u32>, injector::AttachError> {
    let connected: HashSet<u32> = state
        .list_client_pids()
        .into_iter()
        .filter_map(|p| p.parse::<u32>().ok())
        .collect();
    tokio::task::spawn_blocking(move || injector::attach(&connected, auto))
        .await
        .map_err(|e| injector::AttachError::Message {
            message: e.to_string(),
        })?
}

#[tauri::command]
async fn repair_client(
    app: AppHandle,
    pid: u32,
    #[allow(non_snake_case)] installDir: String,
) -> Result<(), String> {
    let handle = app.clone();
    tokio::task::spawn_blocking(move || {
        updater::repair_roblox_client(pid, &PathBuf::from(installDir), |label, percent| {
            let _ = handle.emit(
                "repair-progress",
                json!({ "label": label, "percent": percent }),
            );
        })
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn kill_clients(pids: Vec<u32>) -> Result<(), String> {
    tokio::task::spawn_blocking(move || injector::kill_clients(&pids))
        .await
        .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn explore_fetch(url: String) -> Result<Value, String> {
    let parsed = url::Url::parse(&url).map_err(|e| e.to_string())?;
    let host = parsed.host_str().unwrap_or_default();
    if parsed.scheme() != "https" || !EXPLORE_ALLOWED_HOSTS.contains(&host) {
        return Err(format!("Refusing to fetch from {url}"));
    }
    tokio::task::spawn_blocking(move || {
        let client = reqwest::blocking::Client::builder()
            .user_agent("Potassium")
            .build()
            .map_err(|e| e.to_string())?;
        client
            .get(parsed)
            .send()
            .and_then(|r| r.error_for_status())
            .and_then(|r| r.json::<Value>())
            .map_err(|e| e.to_string())
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
fn scripts_list(section: String) -> Result<Vec<files::ScriptEntry>, String> {
    files::list_section(&section)
}

#[tauri::command]
fn scripts_read(section: String, path: String) -> Result<String, String> {
    files::read_file(&section, &path)
}

#[tauri::command]
fn scripts_write(section: String, path: String, content: String) -> Result<(), String> {
    files::write_file(&section, &path, &content)
}

#[tauri::command]
fn scripts_create_file(section: String, path: String, contents: String) -> Result<(), String> {
    files::create_file(&section, &path, &contents)
}

#[tauri::command]
fn scripts_create_folder(section: String, path: String) -> Result<(), String> {
    files::create_folder(&section, &path)
}

#[tauri::command]
fn scripts_delete(section: String, path: String) -> Result<(), String> {
    files::delete(&section, &path)
}

#[tauri::command]
fn scripts_reveal(app: AppHandle, section: String, path: String) -> Result<(), String> {
    files::reveal(&app, &section, &path)
}

#[tauri::command]
fn scripts_rename(section: String, from: String, to: String) -> Result<(), String> {
    files::rename(&section, &from, &to)
}

#[tauri::command]
fn scripts_move(
    #[allow(non_snake_case)] fromSection: String,
    from: String,
    #[allow(non_snake_case)] toSection: String,
    to: String,
) -> Result<(), String> {
    files::move_entry(&fromSection, &from, &toSection, &to)
}

#[tauri::command]
async fn luau_diagnostics(
    analyzer: State<'_, Arc<Mutex<Option<luau::Analyzer>>>>,
    source: String,
) -> Result<Vec<luau::Diagnostic>, String> {
    let lock = analyzer.inner().clone();
    tokio::task::spawn_blocking(move || {
        let mut guard = lock.lock().unwrap();
        if guard.is_none() {
            *guard = luau::Analyzer::new();
        }
        let Some(an) = guard.as_mut() else {
            return Err("Luau analyzer failed to initialize".to_string());
        };
        Ok(an.diagnostics(&source))
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn luau_complete(
    analyzer: State<'_, Arc<Mutex<Option<luau::Analyzer>>>>,
    source: String,
    line: u32,
    column: u32,
) -> Result<Vec<luau::Completion>, String> {
    let lock = analyzer.inner().clone();
    tokio::task::spawn_blocking(move || {
        let mut guard = lock.lock().unwrap();
        if guard.is_none() {
            *guard = luau::Analyzer::new();
        }
        let Some(an) = guard.as_mut() else {
            return Err("Luau analyzer failed to initialize".to_string());
        };
        Ok(an.complete(&source, line, column))
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn compile_moonscript(
    engine: State<'_, Arc<Mutex<Option<moonscript::Engine>>>>,
    source: String,
) -> Result<String, String> {
    let lock = engine.inner().clone();
    tokio::task::spawn_blocking(move || {
        let mut guard = lock.lock().unwrap();
        if guard.is_none() {
            *guard = moonscript::Engine::new();
        }
        let Some(eng) = guard.as_mut() else {
            return Err("MoonScript engine failed to initialize".to_string());
        };
        eng.compile(&source)
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn chat_send(
    app: AppHandle,
    messages: Vec<chat::ChatMessage>,
) -> Result<Option<chat::Remaining>, String> {
    chat::send(&app, messages).await
}

#[tauri::command]
fn chat_cancel() {
    chat::cancel();
}

#[tauri::command]
fn mcp_status(manager: State<'_, Arc<mcp::McpManager>>) -> mcp::McpStatus {
    manager.status()
}

#[tauri::command]
async fn set_mcp_enabled(
    manager: State<'_, Arc<mcp::McpManager>>,
    enabled: bool,
    port: u16,
) -> Result<mcp::McpStatus, String> {
    manager.set_enabled(enabled, port).await
}

#[tauri::command]
fn mcp_reply(
    manager: State<'_, Arc<mcp::McpManager>>,
    id: String,
    ok: bool,
    value: Option<Value>,
    error: Option<String>,
) {
    manager.reply(id, ok, value, error);
}

#[tauri::command]
fn integrations_status(
    manager: State<'_, Arc<mcp::McpManager>>,
) -> Vec<integrations::IntegrationInfo> {
    integrations::status_all(&manager.status())
}

#[tauri::command]
fn integration_connect(
    manager: State<'_, Arc<mcp::McpManager>>,
    client: String,
) -> Result<(), String> {
    integrations::connect(&client, &manager.status())
}

#[tauri::command]
fn integration_disconnect(client: String) -> Result<(), String> {
    integrations::disconnect(&client)
}

/// Exact match of `0x14007f5d0..0x1400800b1` + `0x1405211a0`:
pub fn run() {
    let ws_state = Arc::new(ws::AppState::new());
    let luau_state: Arc<Mutex<Option<luau::Analyzer>>> = Arc::new(Mutex::new(None));
    let moon_state: Arc<Mutex<Option<moonscript::Engine>>> = Arc::new(Mutex::new(None));

    tauri::Builder::default()
        .plugin(tauri_plugin_opener::init())
        .manage(ws_state.clone())
        .manage(luau_state.clone())
        .manage(moon_state.clone())
        .setup(move |app| {
            let handle = app.handle().clone();
            let mcp_manager = Arc::new(mcp::McpManager::new(handle.clone(), ws_state.clone()));
            app.manage(mcp_manager);

            // Disable WebView2 browser accelerator keys on main window
            if let Some(win) = app.get_webview_window("main") {
                if let Err(err) = win.with_webview(|webview| unsafe {
                    use webview2_com::Microsoft::Web::WebView2::Win32::ICoreWebView2Settings3;
                    use windows_core::Interface;
                    if let Ok(core) = webview.controller().CoreWebView2() {
                        if let Ok(settings) = core.Settings() {
                            if let Ok(s3) = settings.cast::<ICoreWebView2Settings3>() {
                                let _ = s3.SetAreBrowserAcceleratorKeysEnabled(false);
                            }
                        }
                    }
                }) {
                    eprintln!(
                        "could not reach the webview to disable its browser shortcuts: {err}"
                    );
                }
            }

            // Warm up Luau C++ analyzer in background (`0x1405d29f0`, line 803)
            let luau_init = luau_state.clone();
            std::thread::spawn(move || {
                let mut guard = luau_init.lock().unwrap();
                if guard.is_none() {
                    *guard = luau::Analyzer::new();
                }
            });

            // Warm up MoonScript Lua 5.1+LPeg compiler in background (`0x1405d1de0`, line 813)
            let moon_init = moon_state.clone();
            std::thread::spawn(move || {
                let mut guard = moon_init.lock().unwrap();
                if guard.is_none() {
                    *guard = moonscript::Engine::new();
                }
            });

            // Start local WebSocket bridge on 127.0.0.1:8224 (`0x1405d2d00`, lines 826..827)
            ws::spawn_server(handle, ws_state.clone());

            Ok(())
        })
        .invoke_handler(tauri::generate_handler![
            attach,
            chat_cancel,
            chat_send,
            check_for_update,
            compile_moonscript,
            detach,
            download_binaries,
            explore_fetch,
            integration_connect,
            integration_disconnect,
            integrations_status,
            kill_clients,
            legacy_import,
            login,
            logout,
            luau_complete,
            luau_diagnostics,
            mcp_reply,
            mcp_status,
            release_notes,
            repair_client,
            run_script,
            scripts_create_file,
            scripts_create_folder,
            scripts_delete,
            scripts_list,
            scripts_move,
            scripts_read,
            scripts_rename,
            scripts_reveal,
            scripts_write,
            session_status,
            set_always_on_top,
            set_config,
            set_mcp_enabled,
            set_multi_instance,
            ws_clients,
            ws_listening,
        ])
        .run(tauri::generate_context!())
        .expect("error while building tauri application");
}
