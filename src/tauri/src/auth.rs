//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x140008a00..0x140009249, 0x1400780d0..0x14007881c, 0x140078b40..0x140079128, 0x140079560..0x14007984f, 0x140079b20..0x140079cda, 0x140079d60..0x14007a7ca
//! Original Path  : src-tauri/src/auth.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`auth` functions):
//! - `session_status`:     `0x140008a00..0x140009249`
//! - `read_session`:       `0x1400780d0..0x14007881c`
//! - `write_session`:      `0x140078b40..0x140079128`
//! - `user_bin_path`:      `0x140079560..0x14007984f`
//! - `decode_jwt_payload`: `0x140079b20..0x140079cda`
//! - `login_http`:         `0x140079d60..0x14007a7ca`

use std::fs;
use std::path::PathBuf;
use std::time::{SystemTime, UNIX_EPOCH};

use base64::engine::general_purpose::URL_SAFE_NO_PAD;
use base64::Engine;
use serde::Serialize;
use serde_json::{json, Value};
use tauri::{AppHandle, Manager};

const LOGIN_URL: &str = "https://api.potassium.pro/login";
const USER_BIN_FILE: &str = "user.bin";
const JWT_USERNAME_CLAIMS: &[&str] = &["username", "preferred_username", "name", "sub"];

#[derive(Debug, Clone)]
pub struct StoredSession {
    pub jwt: String,
    pub username: Option<String>,
}

#[derive(Debug, Clone, Serialize)]
pub struct SessionStatus {
    pub valid: bool,
    pub username: Option<String>,
}

/// Exact match of `0x140079560`: resolves `<app_data_dir>/user.bin` and creates the parent dir.
pub fn user_bin_path(app: &AppHandle) -> Result<PathBuf, String> {
    let dir = app.path().app_data_dir().map_err(|e| e.to_string())?;
    fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
    Ok(dir.join(USER_BIN_FILE))
}

/// Exact match of `0x140079b20`: splits JWT by `.`, trims `=` padding on part[1],
/// Base64URL-decodes without padding, and parses JSON payload.
pub fn decode_jwt_payload(jwt: &str) -> Option<Value> {
    let parts: Vec<&str> = jwt.split('.').collect();
    if parts.len() != 3 {
        return None;
    }
    let payload_b64 = parts[1].trim_end_matches('=');
    let decoded = URL_SAFE_NO_PAD.decode(payload_b64).ok()?;
    serde_json::from_slice(&decoded).ok()
}

/// Exact match of `0x1400780d0`:
/// Reads `user.bin` (supports both JSON `{"jwt":"...","username":"..."}` and legacy raw JWT text),
/// decodes the JWT payload, checks `exp > now_unix_secs`, and extracts username from `user.bin`
/// or falls back to JWT claims `["username", "preferred_username", "name", "sub"]`.
pub fn read_session(app: &AppHandle) -> Option<StoredSession> {
    let path = user_bin_path(app).ok()?;
    let raw = fs::read_to_string(path).ok()?;
    let trimmed = raw.trim();

    let (jwt, mut username) = match serde_json::from_str::<Value>(trimmed) {
        Ok(Value::Object(map)) => {
            let jwt = map
                .get("jwt")
                .and_then(Value::as_str)
                .unwrap_or_default()
                .to_string();
            let user = map
                .get("username")
                .and_then(Value::as_str)
                .filter(|s| !s.is_empty())
                .map(ToString::to_string);
            (jwt, user)
        }
        _ => (trimmed.to_string(), None),
    };

    if jwt.is_empty() {
        return None;
    }

    let claims = decode_jwt_payload(&jwt)?;
    let exp = claims.get("exp").and_then(Value::as_i64)?;
    let now = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0);
    if exp <= now {
        return None;
    }

    if username.is_none() {
        for key in JWT_USERNAME_CLAIMS {
            if let Some(val) = claims.get(*key).and_then(Value::as_str) {
                if !val.is_empty() {
                    username = Some(val.to_string());
                    break;
                }
            }
        }
    }

    Some(StoredSession { jwt, username })
}

/// Exact match of `0x140078b40`: writes `{"jwt": jwt, "username": username}` JSON to `user.bin`.
pub fn write_session(app: &AppHandle, jwt: &str, username: &str) -> Result<(), String> {
    let path = user_bin_path(app)?;
    let body = json!({
        "jwt": jwt,
        "username": username,
    });
    let serialized = serde_json::to_string(&body).map_err(|e| e.to_string())?;
    fs::write(path, serialized).map_err(|e| e.to_string())
}

/// Exact match of `0x140079d60`:
/// POSTs `{"username": username, "password": password}` to `https://api.potassium.pro/login`.
/// - Non-2xx status -> `"Incorrect username or password."`
/// - Parses all `Set-Cookie` headers looking for `jwt=<token>;...`
/// - Missing cookie -> `"Login succeeded but no session token was returned."`
pub fn login_http(username: &str, password: &str) -> Result<String, String> {
    let client = reqwest::blocking::Client::new();
    let resp = client
        .post(LOGIN_URL)
        .json(&json!({
            "username": username,
            "password": password,
        }))
        .send()
        .map_err(|e| e.to_string())?;

    if !resp.status().is_success() {
        return Err("Incorrect username or password.".to_string());
    }

    for header_val in resp.headers().get_all(reqwest::header::SET_COOKIE) {
        if let Ok(raw_cookie) = header_val.to_str() {
            if let Some(rest) = raw_cookie.strip_prefix("jwt=") {
                let token = rest.split(';').next().unwrap_or_default();
                if !token.is_empty() {
                    return Ok(token.to_string());
                }
            }
        }
    }

    Err("Login succeeded but no session token was returned.".to_string())
}

pub fn delete_session(app: &AppHandle) -> Result<(), String> {
    let path = user_bin_path(app)?;
    if path.exists() {
        fs::remove_file(path).map_err(|e| e.to_string())?;
    }
    Ok(())
}
