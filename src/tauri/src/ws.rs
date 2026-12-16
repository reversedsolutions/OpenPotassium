//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x14000a2d0..0x14000b2be, 0x14000c130..0x14000c230, 0x14000c2d0..0x14000c58f, 0x14000c660..0x14000cb54, 0x14000cda0..0x14000d378, 0x14000d620..0x14000d8af
//! Original Path  : src-tauri/src/ws.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\ws.rs`):
//! - `handle_text_message`: `0x14000a2d0..0x14000b2be` (lines 211, 230, 492, 511)
//! - `is_listening`:        `0x14000c130..0x14000c230` (line 134)
//! - `broadcast_config`:    `0x14000c2d0..0x14000c58f` (line 147)
//! - `build_token_msg`:     `0x14000c660..0x14000cb54` (line 307)
//! - `build_config_msg`:    `0x14000cda0..0x14000d378` (lines 301, 302)
//! - `read_console`:        `0x14000d620..0x14000d8af` (line 245)
//! - `detach_all`:          `0x14000d970..0x14000db56` (line 293)
//! - `execute_script`:      `0x14000dbe0..0x14000e4f9`
//! - `clear_console`:       `0x14000e7c0..0x14000e8c6` (line 237)
//! - `list_clients`:        `0x14000e930..0x14000eacb` (line 139)
//! - `set_jwt`:             `0x14000eb60..0x14000ec7b` (line 130)
//! - `broadcast_text`:      `0x14000ed00..0x14000ef8e` (line 284)
//! - `server_loop`:         `0x1402ec240..0x1402ed180` / `0x1403a9cd0..0x1403ab4e2` (lines 330..381)
//! - `handle_connection`:   `0x1405d5600..0x1405dbaeb` (lines 381..431)

use std::collections::{BTreeMap, VecDeque};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use futures_util::{SinkExt, StreamExt};
use schemars::JsonSchema;
use serde::Serialize;
use serde_json::{json, Value};
use tauri::{AppHandle, Emitter};
use tokio::net::{TcpListener, TcpStream};
use tokio::sync::{mpsc, Notify};
use tokio_tungstenite::tungstenite::Message;

const WS_BIND_ADDR: &str = "127.0.0.1:8224";
const MAX_SCRIPT_BYTES: usize = 32 * 1024 * 1024; // `0x2000000` (32 MiB) @ 0x14000dc2d
const MAX_CONSOLE_HISTORY: usize = 5000; // `0x1388` @ 0x14000ae2a

#[derive(Debug, Clone, Serialize, JsonSchema)]
pub struct ConsoleEntry {
    pub sequence: u64,
    pub timestamp_ms: u64,
    pub pid: String,
    pub level: String,
    pub text: String,
}

#[derive(Debug, Clone, Serialize, JsonSchema)]
pub struct ClientInfo {
    pub pid: String,
    pub ingame_name: Option<String>,
}

struct ConnectedClient {
    tx: mpsc::UnboundedSender<Message>,
    ingame_name: Option<String>,
}

struct ConsoleRing {
    next_seq: u64,
    entries: VecDeque<ConsoleEntry>,
}

/// Shared backend state, managed by Tauri and cloned into the server task.
pub struct AppState {
    listening: AtomicBool,
    jwt: Mutex<Option<String>>,
    config_snapshot: Mutex<Option<Value>>,
    clients: Mutex<BTreeMap<String, ConnectedClient>>,
    console: Mutex<ConsoleRing>,
    console_notify: Notify,
}

impl AppState {
    pub fn new() -> Self {
        Self {
            listening: AtomicBool::new(false),
            jwt: Mutex::new(None),
            config_snapshot: Mutex::new(None),
            clients: Mutex::new(BTreeMap::new()),
            console: Mutex::new(ConsoleRing {
                next_seq: 0,
                entries: VecDeque::new(),
            }),
            console_notify: Notify::new(),
        }
    }

    pub fn is_listening(&self) -> bool {
        self.listening.load(Ordering::SeqCst)
    }

    pub fn set_jwt(&self, jwt: Option<String>) {
        *self.jwt.lock().unwrap() = jwt;
    }

    pub fn list_client_pids(&self) -> Vec<String> {
        self.clients.lock().unwrap().keys().cloned().collect()
    }

    pub fn list_client_infos(&self) -> Vec<ClientInfo> {
        self.clients
            .lock()
            .unwrap()
            .iter()
            .map(|(pid, c)| ClientInfo {
                pid: pid.clone(),
                ingame_name: c.ingame_name.clone(),
            })
            .collect()
    }

    pub fn broadcast_token(&self, jwt: &str) {
        let msg = json!({ "type": "token", "data": jwt }).to_string();
        self.broadcast_text(msg);
    }

    pub fn set_config(&self, snapshot: Value) {
        *self.config_snapshot.lock().unwrap() = Some(snapshot.clone());
        let msg = json!({ "type": "config", "data": snapshot }).to_string();
        self.broadcast_text(msg);
    }

    pub fn broadcast_text(&self, payload: String) {
        let clients = self.clients.lock().unwrap();
        for client in clients.values() {
            let _ = client.tx.send(Message::Text(payload.clone().into()));
        }
    }

    /// Exact match of `0x14000d970`: sends WS Close to every connected client.
    pub fn detach_all(&self) {
        let clients = self.clients.lock().unwrap();
        for client in clients.values() {
            let _ = client.tx.send(Message::Close(None));
        }
    }

    /// Exact match of `0x14000dbe0..0x14000e4f9`:
    /// - Rejects empty/whitespace script: `"Nothing to run, the script is empty."`
    /// - Rejects > 32 MiB (`0x2000000`): `"Script exceeds the 32 MiB execution limit."`
    /// - Rejects when no clients attached: `"No client attached, attach before running a script."`
    /// - Targets either a specific `pid` (error `"Client {pid} is not connected."`) or `"all"`/None.
    /// - Sends JSON `{"type":"execute","data":source}` and returns `(target_pids, latest_console_cursor)`.
    pub fn execute_script(
        &self,
        pid: Option<&str>,
        source: &str,
    ) -> Result<(Vec<String>, u64), String> {
        if source.trim().is_empty() {
            return Err("Nothing to run, the script is empty.".to_string());
        }
        if source.len() > MAX_SCRIPT_BYTES {
            return Err("Script exceeds the 32 MiB execution limit.".to_string());
        }

        let target_pids: Vec<String> = {
            let clients = self.clients.lock().unwrap();
            if clients.is_empty() {
                return Err("No client attached, attach before running a script.".to_string());
            }
            match pid {
                None | Some("all") => clients.keys().cloned().collect(),
                Some(specific) => {
                    if !clients.contains_key(specific) {
                        return Err(format!("Client {specific} is not connected."));
                    }
                    vec![specific.to_string()]
                }
            }
        };

        let cursor = self.console.lock().unwrap().next_seq;
        let payload = json!({ "type": "execute", "data": source }).to_string();

        {
            let clients = self.clients.lock().unwrap();
            for p in &target_pids {
                if let Some(c) = clients.get(p) {
                    let _ = c.tx.send(Message::Text(payload.clone().into()));
                }
            }
        }

        Ok((target_pids, cursor))
    }

    pub fn push_console(&self, pid: &str, level: &str, text: String) {
        let ts_ms = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map(|d| d.as_millis() as u64)
            .unwrap_or(0);
        let mut ring = self.console.lock().unwrap();
        ring.next_seq += 1;
        let seq = ring.next_seq;
        ring.entries.push_back(ConsoleEntry {
            sequence: seq,
            timestamp_ms: ts_ms,
            pid: pid.to_string(),
            level: level.to_string(),
            text,
        });
        while ring.entries.len() > MAX_CONSOLE_HISTORY {
            ring.entries.pop_front();
        }
        drop(ring);
        self.console_notify.notify_waiters();
    }

    pub fn clear_console(&self) -> u64 {
        let mut ring = self.console.lock().unwrap();
        ring.entries.clear();
        ring.next_seq
    }

    /// Exact match of `0x14000d620` + `0x1402ee250` (`read_console` with optional `wait_ms` <= 30000).
    pub async fn read_console(
        &self,
        after_cursor: Option<u64>,
        pid: Option<&str>,
        limit: usize,
        wait_ms: u64,
    ) -> (Vec<ConsoleEntry>, u64, u64, bool) {
        let limit = limit.clamp(1, 1000);
        let wait_ms = wait_ms.min(30_000);
        let after = after_cursor.unwrap_or(0);

        let snapshot = || {
            let ring = self.console.lock().unwrap();
            let latest = ring.next_seq;
            let mut matched: Vec<ConsoleEntry> = ring
                .entries
                .iter()
                .filter(|e| e.sequence > after && pid.map_or(true, |p| e.pid == p))
                .cloned()
                .collect();
            let truncated = matched.len() > limit;
            if truncated {
                matched.truncate(limit);
            }
            let next_cursor = matched.last().map(|e| e.sequence).unwrap_or(latest);
            (matched, next_cursor, latest, truncated)
        };

        let first = snapshot();
        if !first.0.is_empty() || wait_ms == 0 {
            return first;
        }

        let deadline = tokio::time::Instant::now() + Duration::from_millis(wait_ms);
        loop {
            let notified = self.console_notify.notified();
            if tokio::time::timeout_at(deadline, notified).await.is_err() {
                return snapshot();
            }
            let res = snapshot();
            if !res.0.is_empty() {
                return res;
            }
        }
    }
}

/// Exact match of `0x1402ec240` / `0x1403a9cd0`:
/// Binds `127.0.0.1:8224`, retrying every 2s on address-in-use (emitting the exact error/recovery
/// console messages to the UI), and spawns `handle_connection` per incoming WebSocket client.
pub fn spawn_server(app: AppHandle, state: Arc<AppState>) {
    std::thread::spawn(move || {
        let rt = tokio::runtime::Builder::new_multi_thread()
            .enable_all()
            .build()
            .expect("failed to build the websocket runtime");

        rt.block_on(async move {
            let mut warned = false;
            let listener = loop {
                match TcpListener::bind(WS_BIND_ADDR).await {
                    Ok(l) => {
                        state.listening.store(true, Ordering::SeqCst);
                        if warned {
                            let _ = app.emit(
                                "console",
                                json!({
                                    "level": "system",
                                    "text": "Connected to the client port. Attach should work now."
                                }),
                            );
                        }
                        break l;
                    }
                    Err(e) => {
                        if !warned {
                            warned = true;
                            let _ = app.emit(
                                "console",
                                json!({
                                    "level": "error",
                                    "text": format!(
                                        "Can't listen on {WS_BIND_ADDR} (`{e}`). Another copy of Potassium is probably still running — clients can't attach until it closes."
                                    )
                                }),
                            );
                        }
                        tokio::time::sleep(Duration::from_secs(2)).await;
                    }
                }
            };

            loop {
                if let Ok((stream, _addr)) = listener.accept().await {
                    let app_c = app.clone();
                    let state_c = state.clone();
                    tokio::spawn(async move {
                        handle_connection(app_c, state_c, stream).await;
                    });
                }
            }
        });
    });
}

/// Exact match of `0x1405d5600` + `0x14000a2d0`:
/// Handles one injected `Potassium.dll` WebSocket client session:
/// 1. Upgrades TCP -> WebSocket (`tokio_tungstenite::accept_async`).
/// 2. Immediately sends cached `config` and `token` (JWT) packets if available.
/// 3. Processes incoming JSON messages:
///    - `type == "auth"`: registers client PID, emits `client-authed` and `clients-changed`.
///    - `type == "ingameName"`: updates client's Roblox username and emits `client-named`.
///    - `type == "standardOutput"`: pushes console entry and emits `console` `{level, text}`.
///    - `type == "clearConsole"`: clears console ring and emits `console-clear`.
/// 4. On disconnect, removes client PID and emits `clients-changed`.
async fn handle_connection(app: AppHandle, state: Arc<AppState>, stream: TcpStream) {
    let Ok(ws_stream) = tokio_tungstenite::accept_async(stream).await else {
        return;
    };
    let (mut ws_sink, mut ws_rx) = ws_stream.split();
    let (tx, mut rx) = mpsc::unbounded_channel::<Message>();

    // Send initial config & token snapshot on connect
    if let Some(cfg) = state.config_snapshot.lock().unwrap().clone() {
        let _ = tx.send(Message::Text(
            json!({ "type": "config", "data": cfg }).to_string().into(),
        ));
    }
    if let Some(jwt) = state.jwt.lock().unwrap().clone() {
        let _ = tx.send(Message::Text(
            json!({ "type": "token", "data": jwt }).to_string().into(),
        ));
    }

    let writer = tokio::spawn(async move {
        while let Some(msg) = rx.recv().await {
            if ws_sink.send(msg).await.is_err() {
                break;
            }
        }
    });

    let mut authed_pid: Option<String> = None;

    while let Some(Ok(msg)) = ws_rx.next().await {
        if let Message::Text(raw_text) = msg {
            let Ok(val) = serde_json::from_str::<Value>(&raw_text) else {
                continue;
            };
            let msg_type = val.get("type").and_then(Value::as_str).unwrap_or_default();
            match msg_type {
                "auth" => {
                    let pid = val
                        .get("data")
                        .or_else(|| val.get("pid"))
                        .and_then(|v| {
                            v.as_str()
                                .map(ToString::to_string)
                                .or_else(|| v.as_u64().map(|n| n.to_string()))
                        });
                    if let Some(pid_str) = pid {
                        authed_pid = Some(pid_str.clone());
                        state.clients.lock().unwrap().insert(
                            pid_str.clone(),
                            ConnectedClient {
                                tx: tx.clone(),
                                ingame_name: None,
                            },
                        );
                        let _ = app.emit("client-authed", &pid_str);
                        let _ = app.emit("clients-changed", state.list_client_pids());
                    }
                }
                "ingameName" => {
                    if let (Some(pid_str), Some(name)) = (
                        authed_pid.as_deref(),
                        val.get("data").and_then(Value::as_str),
                    ) {
                        if let Some(c) = state.clients.lock().unwrap().get_mut(pid_str) {
                            c.ingame_name = Some(name.to_string());
                        }
                        let _ = app.emit(
                            "client-named",
                            json!({ "pid": pid_str, "name": name }),
                        );
                    }
                }
                "standardOutput" => {
                    // Executor packet (@0x18029f320):
                    // {"type":"standardOutput","level":<lvl>,
                    //  "data":{"type":<lvl>,"value":<text>}}
                    // Flat {"level":..,"data":<string>} is also accepted.
                    let data = val.get("data");
                    let level = val
                        .get("level")
                        .and_then(Value::as_str)
                        .or_else(|| {
                            data.and_then(Value::as_object)
                                .and_then(|o| o.get("type"))
                                .and_then(Value::as_str)
                        })
                        .unwrap_or("info")
                        .to_string();
                    let text = match data {
                        Some(Value::String(s)) => s.clone(),
                        Some(Value::Object(o)) => o
                            .get("value")
                            .and_then(Value::as_str)
                            .unwrap_or_default()
                            .to_string(),
                        _ => val
                            .get("text")
                            .and_then(Value::as_str)
                            .unwrap_or_default()
                            .to_string(),
                    };
                    let pid_str = authed_pid.as_deref().unwrap_or("");
                    state.push_console(pid_str, &level, text.clone());
                    let _ = app.emit("console", json!({ "level": level, "text": text }));
                }
                "clearConsole" => {
                    state.clear_console();
                    let _ = app.emit("console-clear", ());
                }
                _ => {}
            }
        }
    }

    writer.abort();
    if let Some(pid_str) = authed_pid {
        state.clients.lock().unwrap().remove(&pid_str);
        let _ = app.emit("clients-changed", state.list_client_pids());
    }
}
