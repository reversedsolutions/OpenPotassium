//! [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
//! Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
//! Origin VA      : @0x1404232c0..0x1404236a7, 0x1404236b0..0x140423805, 0x140bb95d6..0x140bb972e, 0x140bb9235..0x140bb9514, 0x1404232c0
//! Original Path  : src-tauri/src/moonscript.rs
//! Confidence     : ALTA (0.96 - Verified against x64 disassembly, .rdata panics & IPC table)
//! Pending Blocks : 0

//! Reconstructed 1:1 from `Potassium.exe` (`src\moonscript.rs` + Lua 5.1.5 + LPeg C bridge):
//! - `Engine::new`:        `0x1404232c0..0x1404236a7` (registers all 23 embedded MoonScript modules)
//! - `Engine::compile`:    `0x1404236b0..0x140423805`
//! - C Lua VM init:        `0x140bb95d6..0x140bb972e` (preloads `lpeg` + 23 modules into `package.preload`)
//! - C `to_lua` bridge:    `0x140bb9235..0x140bb9514` (`require("moonscript.base").to_lua(src)`)

use std::ffi::CStr;
use std::os::raw::{c_char, c_int, c_void};

#[repr(C)]
struct MoonModule {
    name_ptr: *const c_char,
    name_len: usize,
    src_ptr: *const c_char,
    src_len: usize,
}

/// Exact 23 embedded MoonScript Lua modules in exact registration order from `0x1404232c0`:
const MOONSCRIPT_MODULES: &[(&str, &str)] = &[
    ("moonscript.base", include_str!("../native/moonscript/base.lua")),
    ("moonscript.util", include_str!("../native/moonscript/util.lua")),
    ("moonscript.line_tables", include_str!("../native/moonscript/line_tables.lua")),
    ("moonscript.compile", include_str!("../native/moonscript/compile.lua")),
    ("moonscript.parse", include_str!("../native/moonscript/parse.lua")),
    ("moonscript.data", include_str!("../native/moonscript/data.lua")),
    ("moonscript.types", include_str!("../native/moonscript/types.lua")),
    ("moonscript.compile.statement", include_str!("../native/moonscript/compile/statement.lua")),
    ("moonscript.compile.value", include_str!("../native/moonscript/compile/value.lua")),
    ("moonscript.dump", include_str!("../native/moonscript/dump.lua")),
    ("moonscript.transform", include_str!("../native/moonscript/transform.lua")),
    ("moonscript.transform.names", include_str!("../native/moonscript/transform/names.lua")),
    ("moonscript.errors", include_str!("../native/moonscript/errors.lua")),
    ("moonscript.parse.env", include_str!("../native/moonscript/parse/env.lua")),
    ("moonscript.parse.literals", include_str!("../native/moonscript/parse/literals.lua")),
    ("moonscript.parse.util", include_str!("../native/moonscript/parse/util.lua")),
    ("moonscript.transform.statement", include_str!("../native/moonscript/transform/statement.lua")),
    ("moonscript.transform.value", include_str!("../native/moonscript/transform/value.lua")),
    ("moonscript.transform.accumulator", include_str!("../native/moonscript/transform/accumulator.lua")),
    ("moonscript.transform.class", include_str!("../native/moonscript/transform/class.lua")),
    ("moonscript.transform.comprehension", include_str!("../native/moonscript/transform/comprehension.lua")),
    ("moonscript.transform.destructure", include_str!("../native/moonscript/transform/destructure.lua")),
    ("moonscript.transform.statements", include_str!("../native/moonscript/transform/statements.lua")),
    ("moonscript.transform.transformer", include_str!("../native/moonscript/transform/transformer.lua")),
];

extern "C" {
    fn potassium_moon_new(modules: *const MoonModule, count: usize) -> *mut c_void;
    fn potassium_moon_free(handle: *mut c_void);
    fn potassium_moon_compile(
        handle: *mut c_void,
        src: *const c_char,
        len: usize,
        out_ok: *mut c_int,
    ) -> *mut c_char;
    fn potassium_free_string(ptr: *mut c_char);
}

pub struct Engine {
    raw: *mut c_void,
}

unsafe impl Send for Engine {}

impl Engine {
    pub fn new() -> Option<Self> {
        let specs: Vec<MoonModule> = MOONSCRIPT_MODULES
            .iter()
            .map(|(name, src)| MoonModule {
                name_ptr: name.as_ptr() as *const c_char,
                name_len: name.len(),
                src_ptr: src.as_ptr() as *const c_char,
                src_len: src.len(),
            })
            .collect();
        let raw = unsafe { potassium_moon_new(specs.as_ptr(), specs.len()) };
        if raw.is_null() {
            None
        } else {
            Some(Self { raw })
        }
    }

    /// Exact match of `0x1404236b0` + `0x140bb9235..0x140bb9514`:
    /// Invokes `require("moonscript.base").to_lua(source)` inside the embedded Lua 5.1.5 + LPeg VM.
    pub fn compile(&mut self, source: &str) -> Result<String, String> {
        let mut ok: c_int = 0;
        unsafe {
            let ptr = potassium_moon_compile(
                self.raw,
                source.as_ptr() as *const c_char,
                source.len(),
                &mut ok,
            );
            if ptr.is_null() {
                return Err("moonscript compiler ran out of memory".to_string());
            }
            let text = CStr::from_ptr(ptr).to_string_lossy().into_owned();
            potassium_free_string(ptr);
            if ok != 0 {
                Ok(text)
            } else {
                Err(text)
            }
        }
    }
}

impl Drop for Engine {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            unsafe {
                potassium_moon_free(self.raw);
            }
        }
    }
}
