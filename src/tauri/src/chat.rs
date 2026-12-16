//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x14025bd20..0x14025be64, 0x14025bf10..0x14025c135, 0x14025c550..0x14025c9f6, 0x14069e0c0..0x1406a10b7
//! Original Path  : src-tauri/src/chat.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\chat.rs`):
//! - `cancel`:         `0x14025bd20..0x14025be64` (line 226)
//! - `drain_sse`:      `0x14025bf10..0x14025c135` (line 123)
//! - `map_http_error`: `0x14025c550..0x14025c9f6` (jump table 400..429, 502, 504)
//! - `send`:           `0x14069e0c0..0x1406a10b7` (lines 140, 149, 152, 171, 209, 213, 219)

use std::sync::Mutex;

use futures_util::StreamExt;
use serde::{Deserialize, Serialize};
use serde_json::json;
use tauri::{AppHandle, Emitter};
use tokio_util::sync::CancellationToken;

const CHAT_ENDPOINT: &str = "https://chat.potassium.pro/chat";
const CHAT_DELTA_EVENT: &str = "chat-delta";

static ACTIVE_CANCEL: Mutex<Option<CancellationToken>> = Mutex::new(None);

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ChatMessage {
    pub role: String,
    pub content: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct Remaining {
    pub messages: Option<u64>,
    pub tokens: Option<u64>,
    pub percent: Option<f64>,
}

#[derive(Debug, Clone, Deserialize)]
struct ErrorBody {
    error: Option<String>,
    remaining: Option<Remaining>,
}

#[derive(Debug, Clone, Deserialize)]
struct SseEvent {
    delta: Option<String>,
    error: Option<String>,
    done: Option<bool>,
    remaining: Option<Remaining>,
}

/// Exact match of `0x14025bd20` (line 226): cancels any in-flight chat stream.
pub fn cancel() {
    let mut guard = ACTIVE_CANCEL.lock().unwrap();
    if let Some(tok) = guard.take() {
        tok.cancel();
    }
}

/// Exact match of `0x14025bf10` (line 123): scans `buf` for `\n\n` (`0x0a0a`), drains each
/// complete SSE frame, validates UTF-8, trims whitespace, and returns the frames.
fn drain_sse_frames(buf: &mut Vec<u8>) -> Vec<String> {
    let mut frames = Vec::new();
    loop {
        let Some(pos) = buf.windows(2).position(|w| w == b"\n\n") else {
            break;
        };
        let frame: Vec<u8> = buf.drain(..pos + 2).collect();
        if let Ok(s) = std::str::from_utf8(&frame[..pos]) {
            frames.push(s.trim().to_string());
        }
    }
    frames
}

/// Exact match of `0x14025c550` + jump table at `0x141573a3c` (HTTP 400..429, 502, 504):
fn map_http_error(status: u16, body: &ErrorBody) -> String {
    let err_str = body.error.as_deref().unwrap_or("");
    match status {
        401 | 403 => "Your session has expired. Sign out and back in.".to_string(),
        413 => "This conversation is too long to send. Clear it and start again.".to_string(),
        400 => {
            if err_str.contains("Too many messages") {
                "Too much of the conversation was sent at once. Clear it and ask again.".to_string()
            } else {
                "The assistant rejected that message.".to_string()
            }
        }
        415 => "The assistant rejected that message.".to_string(),
        429 => {
            if err_str.contains("in progress") {
                "Still answering the last message.".to_string()
            } else if body
                .remaining
                .as_ref()
                .and_then(|r| r.messages)
                .map(|m| m == 0)
                .unwrap_or(false)
            {
                "That's today's messages used up. The allowance resets at midnight UTC.".to_string()
            } else {
                "That's today's allowance used up. It resets at midnight UTC.".to_string()
            }
        }
        502 => "The model didn't answer.".to_string(),
        504 => "The model took too long to answer.".to_string(),
        _ => {
            if !err_str.is_empty() {
                format!("{err_str} ({status}).")
            } else {
                format!("The assistant failed ({status}).")
            }
        }
    }
}

/// Exact match of `0x14069e0c0` (lines 140..219):
/// 1. Reads active JWT via `auth::read_session`; returns `"Sign in to use the assistant."` if missing.
/// 2. Installs a fresh `CancellationToken` in `ACTIVE_CANCEL` (cancelling any previous token).
/// 3. POSTs `{"messages": messages}` to `https://chat.potassium.pro/chat` with `User-Agent: Potassium`
///    and `Authorization: Bearer <jwt>`.
/// 4. Streams SSE `data: <json>` frames, emitting each `delta` via `chat-delta`, returning `Remaining`
///    on completion, or mapping HTTP/stream errors verbatim.
pub async fn send(app: &AppHandle, messages: Vec<ChatMessage>) -> Result<Option<Remaining>, String> {
    let session =
        crate::auth::read_session(app).ok_or_else(|| "Sign in to use the assistant.".to_string())?;

    let token = CancellationToken::new();
    {
        let mut guard = ACTIVE_CANCEL.lock().unwrap();
        if let Some(prev) = guard.replace(token.clone()) {
            prev.cancel();
        }
    }

    let result = send_inner(app, &session.jwt, messages, token.clone()).await;

    {
        let mut guard = ACTIVE_CANCEL.lock().unwrap();
        if guard.as_ref().is_some_and(|t| t.is_cancelled() == token.is_cancelled()) {
            *guard = None;
        }
    }

    result
}

async fn send_inner(
    app: &AppHandle,
    jwt: &str,
    messages: Vec<ChatMessage>,
    cancel: CancellationToken,
) -> Result<Option<Remaining>, String> {
    let client = reqwest::Client::builder()
        .user_agent("Potassium")
        .build()
        .map_err(|e| e.to_string())?;

    let req = client
        .post(CHAT_ENDPOINT)
        .bearer_auth(jwt)
        .json(&json!({ "messages": messages }))
        .send();

    let resp = tokio::select! {
        _ = cancel.cancelled() => return Ok(None),
        res = req => match res {
            Ok(r) => r,
            Err(_) => return Err("Couldn't reach the assistant.".to_string()),
        },
    };

    let status = resp.status().as_u16();
    if status != 200 {
        let text = resp.text().await.unwrap_or_default();
        let parsed = serde_json::from_str::<ErrorBody>(&text).unwrap_or(ErrorBody {
            error: None,
            remaining: None,
        });
        return Err(map_http_error(status, &parsed));
    }

    let mut stream = resp.bytes_stream();
    let mut buf: Vec<u8> = Vec::new();
    let mut last_remaining: Option<Remaining> = None;

    loop {
        let next_chunk = tokio::select! {
            _ = cancel.cancelled() => return Ok(last_remaining),
            chunk = stream.next() => chunk,
        };

        let Some(chunk_res) = next_chunk else {
            break;
        };
        let bytes = chunk_res.map_err(|_| "The reply was cut off.".to_string())?;
        buf.extend_from_slice(&bytes);

        for frame in drain_sse_frames(&mut buf) {
            let Some(raw_json) = frame.strip_prefix("data:") else {
                continue;
            };
            let trimmed = raw_json.trim();
            if trimmed.is_empty() {
                continue;
            }
            let Ok(ev) = serde_json::from_str::<SseEvent>(trimmed) else {
                continue;
            };
            if let Some(delta) = ev.delta {
                let _ = app.emit(CHAT_DELTA_EVENT, delta);
            }
            if let Some(err) = ev.error {
                return Err(err);
            }
            if ev.done == Some(true) {
                if let Some(rem) = ev.remaining {
                    last_remaining = Some(rem);
                }
            }
        }
    }

    Ok(last_remaining)
}
