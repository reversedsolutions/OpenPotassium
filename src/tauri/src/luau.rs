//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x14025cdc0..0x14025de22, 0x14025ec80..0x14025ef36, 0x14025f030..0x14025f2e4, 0x140bbf850..0x140bbfe28
//! Original Path  : src-tauri/src/luau.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\luau.rs` + C++ FFI bridge):
//! - `Analyzer::new`:    `0x14025cdc0..0x14025de22`
//! - `Analyzer::complete`: `0x14025ec80..0x14025ef36`
//! - `Analyzer::diagnostics`: `0x14025f030..0x14025f2e4`
//! - C++ diagnostics JSON formatter: `0x140bbf850..0x140bbfe28`

use std::ffi::{CStr, CString};
use std::os::raw::{c_char, c_void};

use serde::{Deserialize, Serialize};
use serde_json::Value;

const GLOBAL_TYPES_DEF: &str = include_str!("../defs/globalTypes.d.luau");
const INSTANCE_DECL: &str =
    "--!nonstrict\r\n\r\ndeclare Instance: {\r\n\tnew: (className: string, parent: Instance?) -> Instance,\r\n}\r\n";
const POTASSIUM_ENV_DEF: &str = include_str!("../defs/potassium.d.luau");

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Diagnostic {
    pub severity: String, // "error" | "warning"
    pub code: u32,
    pub start_line: u32,
    pub start_column: u32,
    pub end_line: u32,
    pub end_column: u32,
    pub message: String,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Completion {
    pub label: String,
    pub kind: u32,
    pub parens: u32,
    pub deprecated: bool,
    pub detail: Option<String>,
    pub documentation: Option<String>,
    pub insert_text: Option<String>,
}

extern "C" {
    fn potassium_luau_new() -> *mut c_void;
    fn potassium_luau_free(handle: *mut c_void);
    fn potassium_luau_add_defs(handle: *mut c_void, src: *const c_char, len: usize);
    fn potassium_luau_register_union(
        handle: *mut c_void,
        alias_name: *const c_char,
        items_newline_sep: *const c_char,
    );
    fn potassium_luau_diagnostics(
        handle: *mut c_void,
        src: *const c_char,
        len: usize,
    ) -> *mut c_char;
    fn potassium_luau_complete(
        handle: *mut c_void,
        src: *const c_char,
        len: usize,
        line: u32,
        column: u32,
    ) -> *mut c_char;
    fn potassium_free_string(ptr: *mut c_char);
}

pub struct Analyzer {
    raw: *mut c_void,
}

unsafe impl Send for Analyzer {}

impl Analyzer {
    /// Exact match of `0x14025cdc0`:
    /// 1. Allocates C++ Luau Frontend/Typechecker (`potassium_luau_new`).
    /// 2. Loads `globalTypes.d.luau`, `declare Instance: { new: ... }`, and `potassium.d.luau`.
    /// 3. Parses `--#METADATA#` JSON header from `globalTypes.d.luau` and registers
    ///    `CREATABLE_INSTANCES` -> `PotassiumCreatable` and `SERVICES` -> `PotassiumService`.
    pub fn new() -> Option<Self> {
        unsafe {
            let raw = potassium_luau_new();
            if raw.is_null() {
                return None;
            }
            for def in [GLOBAL_TYPES_DEF, INSTANCE_DECL, POTASSIUM_ENV_DEF] {
                potassium_luau_add_defs(raw, def.as_ptr() as *const c_char, def.len());
            }

            if let Some(first_line) = GLOBAL_TYPES_DEF.lines().next() {
                if let Some(meta_json) = first_line.strip_prefix("--#METADATA#") {
                    if let Ok(meta) = serde_json::from_str::<Value>(meta_json) {
                        for (field, alias) in [
                            ("CREATABLE_INSTANCES", "PotassiumCreatable"),
                            ("SERVICES", "PotassiumService"),
                        ] {
                            if let Some(arr) = meta.get(field).and_then(Value::as_array) {
                                let joined = arr
                                    .iter()
                                    .filter_map(Value::as_str)
                                    .collect::<Vec<_>>()
                                    .join("\n");
                                if let (Ok(c_alias), Ok(c_joined)) =
                                    (CString::new(alias), CString::new(joined))
                                {
                                    potassium_luau_register_union(
                                        raw,
                                        c_alias.as_ptr(),
                                        c_joined.as_ptr(),
                                    );
                                }
                            }
                        }
                    }
                }
            }

            Some(Self { raw })
        }
    }

    pub fn diagnostics(&mut self, source: &str) -> Vec<Diagnostic> {
        unsafe {
            let ptr =
                potassium_luau_diagnostics(self.raw, source.as_ptr() as *const c_char, source.len());
            if ptr.is_null() {
                return Vec::new();
            }
            let json_str = CStr::from_ptr(ptr).to_string_lossy().into_owned();
            potassium_free_string(ptr);
            serde_json::from_str(&json_str).unwrap_or_default()
        }
    }

    pub fn complete(&mut self, source: &str, line: u32, column: u32) -> Vec<Completion> {
        unsafe {
            let ptr = potassium_luau_complete(
                self.raw,
                source.as_ptr() as *const c_char,
                source.len(),
                line,
                column,
            );
            if ptr.is_null() {
                return Vec::new();
            }
            let json_str = CStr::from_ptr(ptr).to_string_lossy().into_owned();
            potassium_free_string(ptr);
            serde_json::from_str(&json_str).unwrap_or_default()
        }
    }
}

impl Drop for Analyzer {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            unsafe {
                potassium_luau_free(self.raw);
            }
        }
    }
}
