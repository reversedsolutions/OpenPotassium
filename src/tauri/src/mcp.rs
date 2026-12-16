//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x14006a290..0x14006aee2, 0x1402edbb0..0x1402edd45, 0x1402ee250..0x1402ee973, 0x1402ef3e0..0x1402f099d, 0x1402f5c30..0x1402f6f9a, 0x140309700..0x14030d1ab
//! Original Path  : src-tauri/src/mcp.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\mcp.rs`):
//! - `auth_middleware`:    `0x14006a290..0x14006aee2` (line 481)
//! - `status`:             `0x1402edbb0..0x1402edd45` (line 373)
//! - `read_console`:       `0x1402ee250..0x1402ee973` (line 252)
//! - `tabs`:               `0x1402ef3e0..0x1402f099d` (lines 122..131, 307)
//! - `load_or_create_tok`: `0x1402f5c30..0x1402f6f9a`
//! - `server_router`:      `0x140309700..0x14030d1ab` (line 211)
//! - `serve_task`:         `0x1405dcb20..0x1405dd616` (lines 432, 460)
//! - `set_enabled`:        `0x14065eb90..0x140660de4` (lines 391..468)

use std::collections::HashMap;
use std::fs;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use axum::extract::{Request, State};
use axum::http::{header, StatusCode};
use axum::middleware::{self, Next};
use axum::response::{IntoResponse, Response};
use axum::Router;
use base64::engine::general_purpose::URL_SAFE_NO_PAD;
use base64::Engine;
use rand_chacha::rand_core::{RngCore, SeedableRng};
use rand_chacha::ChaCha20Rng;
use rmcp::handler::server::router::tool::ToolRouter;
use rmcp::handler::server::wrapper::{Json, Parameters};
use rmcp::{tool, tool_handler, tool_router, ServerHandler};
use schemars::JsonSchema;
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use tauri::{AppHandle, Emitter, Manager};
use tokio::net::TcpListener;
use tokio::sync::oneshot;
use tokio_util::sync::CancellationToken;

use crate::ws::{AppState, ClientInfo, ConsoleEntry};

const MCP_TOKEN_FILE: &str = "mcp-token";
const MCP_REQUEST_EVENT: &str = "mcp-request";
const DEFAULT_PORT: u16 = 8225;

#[derive(Debug, Clone, Serialize)]
pub struct McpStatus {
    pub enabled: bool,
    pub port: u16,
    pub url: String,
    pub token: String,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
pub struct TabInfo {
    pub id: String,
    pub title: String,
    pub kind: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
    pub dirty: bool,
    pub active: bool,
    pub pinned: bool,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
pub enum TabAction {
    List,
    Read,
    Open,
    Write,
    Activate,
    Close,
}

#[derive(Debug, Clone, Deserialize, JsonSchema)]
pub struct TabsInput {
    #[schemars(description = "list returns every open tab. read returns one tab's text. open creates a new script tab and switches to it. write replaces a tab's whole text. activate switches to a tab. close closes a tab, and refuses one with unsaved changes.")]
    pub action: TabAction,
    #[schemars(description = "The tab to act on, as returned by list or open. Required for read, write, activate and close.")]
    pub id: Option<String>,
    #[schemars(description = "open only: the new tab's name, for example esp.luau. Defaults to the next Untitled name.")]
    pub title: Option<String>,
    #[schemars(description = "open: the new tab's text, defaulting to the starter script. write: the tab's full replacement text.")]
    pub content: Option<String>,
}

#[derive(Debug, Clone, Serialize, Deserialize, JsonSchema)]
pub struct TabsOutput {
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tabs: Option<Vec<TabInfo>>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tab: Option<TabInfo>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub content: Option<String>,
    pub message: String,
}

#[derive(Debug, Clone, Serialize, JsonSchema)]
pub struct ListClientsOutput {
    pub clients: Vec<ClientInfo>,
    pub count: usize,
}

#[derive(Debug, Clone, Deserialize, JsonSchema)]
pub struct ExecuteScriptInput {
    #[schemars(description = "Luau source code to execute.")]
    pub source: String,
    #[schemars(description = "A connected PID, or `all`. Omit to execute on all connected clients.")]
    pub pid: Option<String>,
}

#[derive(Debug, Clone, Serialize, JsonSchema)]
pub struct ExecuteScriptOutput {
    pub targets: Vec<String>,
    pub console_cursor: u64,
    pub message: String,
}

#[derive(Debug, Clone, Deserialize, JsonSchema)]
pub struct ReadConsoleInput {
    #[schemars(description = "Return entries after this cursor. Use the cursor from `execute_script`\nto read only output produced after that dispatch.")]
    pub after_cursor: Option<u64>,
    #[schemars(description = "Optionally return output from only this client PID.")]
    pub pid: Option<String>,
    #[schemars(description = "Maximum entries to return (default 200, maximum 1000).")]
    pub limit: Option<usize>,
    #[schemars(description = "Wait up to this many milliseconds for new output (maximum 30000).")]
    pub wait_ms: Option<u64>,
}

#[derive(Debug, Clone, Serialize, JsonSchema)]
pub struct ReadConsoleOutput {
    pub entries: Vec<ConsoleEntry>,
    pub next_cursor: u64,
    pub latest_cursor: u64,
    pub truncated: bool,
}

#[derive(Debug, Clone, Serialize, JsonSchema)]
pub struct ClearConsoleOutput {
    pub console_cursor: u64,
    pub message: String,
}

type PendingMap = Arc<Mutex<HashMap<String, oneshot::Sender<Result<Value, String>>>>>;

struct RunningServer {
    port: u16,
    shutdown: CancellationToken,
}

pub struct McpManager {
    app: AppHandle,
    ws: Arc<AppState>,
    token: String,
    pending: PendingMap,
    running: Mutex<Option<RunningServer>>,
    lifecycle_lock: tokio::sync::Mutex<()>,
}

impl McpManager {
    pub fn new(app: AppHandle, ws: Arc<AppState>) -> Self {
        let token = load_or_create_token(&app);
        Self {
            app,
            ws,
            token,
            pending: Arc::new(Mutex::new(HashMap::new())),
            running: Mutex::new(None),
            lifecycle_lock: tokio::sync::Mutex::new(()),
        }
    }

    pub fn status(&self) -> McpStatus {
        let guard = self.running.lock().unwrap();
        let (enabled, port) = match guard.as_ref() {
            Some(r) => (true, r.port),
            None => (false, DEFAULT_PORT),
        };
        McpStatus {
            enabled,
            port,
            url: format!("http://127.0.0.1:{port}/mcp"),
            token: self.token.clone(),
        }
    }

    pub fn reply(&self, id: String, ok: bool, value: Option<Value>, error: Option<String>) {
        if let Some(tx) = self.pending.lock().unwrap().remove(&id) {
            let res = if ok {
                Ok(value.unwrap_or(Value::Null))
            } else {
                Err(error.unwrap_or_else(|| "Unknown error".to_string()))
            };
            let _ = tx.send(res);
        }
    }

    /// Exact match of `0x14065eb90` + `0x1405dcb20`:
    /// Validates `1024 <= port <= 65535`, stops any running server, and if `enabled == true`
    /// binds `127.0.0.1:<port>`, mounts the rmcp Streamable HTTP service at `/mcp` protected
    /// by `auth_middleware` (`Bearer <token>` + Host/Origin localhost DNS-rebinding checks).
    pub async fn set_enabled(&self, enabled: bool, port: u16) -> Result<McpStatus, String> {
        let _guard = self.lifecycle_lock.lock().await;
        if !(1024..=65535).contains(&port) {
            return Err("MCP port must be between 1024 and 65535.".to_string());
        }

        if let Some(prev) = self.running.lock().unwrap().take() {
            prev.shutdown.cancel();
        }

        if !enabled {
            return Ok(McpStatus {
                enabled: false,
                port,
                url: format!("http://127.0.0.1:{port}/mcp"),
                token: self.token.clone(),
            });
        }

        let listener = TcpListener::bind(("127.0.0.1", port))
            .await
            .map_err(|e| format!("Could not start MCP server on port {port}: {e}"))?;

        let shutdown = CancellationToken::new();
        let shutdown_task = shutdown.clone();
        let auth_state = Arc::new(AuthState {
            token: self.token.clone(),
            port,
        });

        let app_handle = self.app.clone();
        let ws_state = self.ws.clone();
        let pending = self.pending.clone();

        let mcp_service = rmcp::transport::streamable_http_server::StreamableHttpService::new(
            move || {
                Ok(PotassiumMcpServer::new(
                    app_handle.clone(),
                    ws_state.clone(),
                    pending.clone(),
                ))
            },
            Arc::new(rmcp::transport::streamable_http_server::session::local::LocalSessionManager::default()),
            Default::default(),
        );

        let router = Router::new()
            .nest_service("/mcp", mcp_service)
            .layer(middleware::from_fn_with_state(auth_state, auth_middleware));

        tokio::spawn(async move {
            let _ = axum::serve(listener, router)
                .with_graceful_shutdown(async move {
                    shutdown_task.cancelled().await;
                })
                .await;
        });

        *self.running.lock().unwrap() = Some(RunningServer { port, shutdown });
        Ok(self.status())
    }
}

/// Exact match of `0x1402f5c30`: reads `<app_data_dir>/mcp-token` (if >= 32 chars) or generates
/// 32 random bytes (`rand_chacha`) encoded as 43-char URL-safe base64 without padding.
fn load_or_create_token(app: &AppHandle) -> String {
    if let Ok(dir) = app.path().app_data_dir() {
        let _ = fs::create_dir_all(&dir);
        let path = dir.join(MCP_TOKEN_FILE);
        if let Ok(existing) = fs::read_to_string(&path) {
            let trimmed = existing.trim();
            if trimmed.len() >= 32 {
                return trimmed.to_string();
            }
        }
        let mut bytes = [0u8; 32];
        let mut rng = ChaCha20Rng::from_os_rng();
        rng.fill_bytes(&mut bytes);
        let tok = URL_SAFE_NO_PAD.encode(bytes);
        let _ = fs::write(&path, &tok);
        return tok;
    }
    let mut bytes = [0u8; 32];
    let mut rng = ChaCha20Rng::from_os_rng();
    rng.fill_bytes(&mut bytes);
    URL_SAFE_NO_PAD.encode(bytes)
}

struct AuthState {
    token: String,
    port: u16,
}

/// Exact match of `0x14006a290` (line 481) + localhost Host/Origin checks (`0x1405dcc80..0x1405dcf40`):
async fn auth_middleware(
    State(auth): State<Arc<AuthState>>,
    req: Request,
    next: Next,
) -> Response {
    // Reject non-localhost Host / Origin headers to prevent DNS rebinding
    if let Some(host) = req.headers().get(header::HOST).and_then(|v| v.to_str().ok()) {
        let ok = host == "localhost"
            || host == "127.0.0.1"
            || host == format!("localhost:{}", auth.port)
            || host == format!("127.0.0.1:{}", auth.port);
        if !ok {
            return (StatusCode::FORBIDDEN, "Forbidden host").into_response();
        }
    }
    if let Some(origin) = req
        .headers()
        .get(header::ORIGIN)
        .and_then(|v| v.to_str().ok())
    {
        if !origin.starts_with("http://localhost") && !origin.starts_with("http://127.0.0.1") {
            return (StatusCode::FORBIDDEN, "Forbidden origin").into_response();
        }
    }

    let provided = req
        .headers()
        .get(header::AUTHORIZATION)
        .and_then(|v| v.to_str().ok())
        .and_then(|h| h.strip_prefix("Bearer "));

    match provided {
        Some(tok) if constant_time_eq(tok.as_bytes(), auth.token.as_bytes()) => {
            next.run(req).await
        }
        _ => (
            StatusCode::UNAUTHORIZED,
            [(header::WWW_AUTHENTICATE, "Bearer")],
            "A valid Potassium MCP bearer token is required.",
        )
            .into_response(),
    }
}

fn constant_time_eq(a: &[u8], b: &[u8]) -> bool {
    if a.len() != b.len() {
        return false;
    }
    a.iter().zip(b.iter()).fold(0u8, |acc, (x, y)| acc | (x ^ y)) == 0
}

#[derive(Clone)]
struct PotassiumMcpServer {
    app: AppHandle,
    ws: Arc<AppState>,
    pending: PendingMap,
    #[allow(dead_code)]
    tool_router: ToolRouter<Self>,
}

#[tool_router]
impl PotassiumMcpServer {
    fn new(app: AppHandle, ws: Arc<AppState>, pending: PendingMap) -> Self {
        Self {
            app,
            ws,
            pending,
            tool_router: Self::tool_router(),
        }
    }

    #[tool(
        name = "list_clients",
        description = "List every currently connected and authenticated Potassium client. Call this before choosing a PID for execute_script."
    )]
    async fn list_clients(&self) -> Result<Json<ListClientsOutput>, String> {
        let clients = self.ws.list_client_infos();
        let count = clients.len();
        Ok(Json(ListClientsOutput { clients, count }))
    }

    #[tool(
        name = "execute_script",
        description = "Execute Luau source on one connected Potassium client or all clients. Returns a console cursor for a subsequent read_console call."
    )]
    async fn execute_script(
        &self,
        Parameters(input): Parameters<ExecuteScriptInput>,
    ) -> Result<Json<ExecuteScriptOutput>, String> {
        let (targets, console_cursor) = self
            .ws
            .execute_script(input.pid.as_deref(), &input.source)?;
        let who = if input.pid.as_deref().is_some_and(|p| p != "all") {
            "the selected client"
        } else {
            "all connected clients"
        };
        Ok(Json(ExecuteScriptOutput {
            targets,
            console_cursor,
            message: format!("Script dispatched to {who}."),
        }))
    }

    #[tool(
        name = "read_console",
        description = "Read captured console output. Pass after_cursor from execute_script and optionally wait_ms to wait briefly for asynchronous script output."
    )]
    async fn read_console(
        &self,
        Parameters(input): Parameters<ReadConsoleInput>,
    ) -> Result<Json<ReadConsoleOutput>, String> {
        let (entries, next_cursor, latest_cursor, truncated) = self
            .ws
            .read_console(
                input.after_cursor,
                input.pid.as_deref(),
                input.limit.unwrap_or(200),
                input.wait_ms.unwrap_or(0),
            )
            .await;
        Ok(Json(ReadConsoleOutput {
            entries,
            next_cursor,
            latest_cursor,
            truncated,
        }))
    }

    #[tool(
        name = "clear_console",
        description = "Clear Potassium's console: the history read_console returns and the console panel in the app. Cursors keep counting up, so a cursor taken earlier still works with read_console."
    )]
    async fn clear_console(&self) -> Result<Json<ClearConsoleOutput>, String> {
        let cursor = self.ws.clear_console();
        let _ = self.app.emit("console-clear", ());
        Ok(Json(ClearConsoleOutput {
            console_cursor: cursor,
            message: "Console cleared.".to_string(),
        }))
    }

    #[tool(
        name = "tabs",
        description = "Work with the editor tabs open in Potassium: list them, read or replace a tab's text, open a new script tab, switch to a tab, or close one."
    )]
    async fn tabs(&self, Parameters(input): Parameters<TabsInput>) -> Result<Json<TabsOutput>, String> {
        match input.action {
            TabAction::Read | TabAction::Write | TabAction::Activate | TabAction::Close => {
                if input.id.as_deref().map(str::trim).unwrap_or("").is_empty() {
                    return Err(
                        "This action needs the tab's id. Call tabs with action list to find it."
                            .to_string(),
                    );
                }
            }
            TabAction::List | TabAction::Open => {}
        }
        if matches!(input.action, TabAction::Write) && input.content.is_none() {
            return Err("write needs content, the tab's full new text.".to_string());
        }

        let req_id = uuid::Uuid::new_v4().to_string();
        let (tx, rx) = oneshot::channel();
        self.pending.lock().unwrap().insert(req_id.clone(), tx);

        let args = json!({
            "action": input.action,
            "id": input.id,
            "title": input.title,
            "content": input.content,
        });
        let _ = self.app.emit(
            MCP_REQUEST_EVENT,
            json!({ "id": req_id, "kind": "tabs", "args": args }),
        );

        let reply = match tokio::time::timeout(Duration::from_secs(5), rx).await {
            Ok(Ok(res)) => res?,
            _ => {
                self.pending.lock().unwrap().remove(&req_id);
                return Err(
                    "Potassium's window did not answer. Open the workspace and try again."
                        .to_string(),
                );
            }
        };

        let out: TabsOutput = serde_json::from_value(reply)
            .map_err(|e| format!("The window sent back something unexpected: {e}"))?;
        Ok(Json(out))
    }
}

#[tool_handler]
impl ServerHandler for PotassiumMcpServer {}
