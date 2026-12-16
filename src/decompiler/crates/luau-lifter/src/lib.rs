//! [OpenPotassium] Reconstructed from B2 Stage-2 (`stage2_Decompiler.exe`)
//! Source SHA-256 : eb9cdc2394b3a807de2edb19d7dc1b8115227e4bc5686a93cd9f712de5b4952f
//! Upstream Base  : scfmod/medal @ 51f217b (2026-02-18), `luau-lifter/src/lib.rs`
//! Literal Path   : `luau-lifter\src\lib.rs` (@0x1401f7935 in .rdata)
//! Compiler       : rustc nightly-x86_64-pc-windows-msvc (`e370b60cf2b0d3e4b55923ec1558c5b5f8970cfb`)
//! Origin VAs     :
//!   - `init_mimalloc_options`   @0x140009700 (original: sub_140009700)
//!   - `decompile_luau_bytecode` @0x140008b30 (original: sub_140008b30)
//!   - `free_decompiled_string`  @0x1400095d0 (original: sub_1400095d0)
//!   - `decompile_pool_init`     @0x140002ff0 (LazyLock initializer for `DECOMPILE_POOL`)
//!   - `decompile_worker_job`    @0x14001f0b0 (Rayon `install` closure writing `Arc<Mutex<Option<Result<String, String>>>>`)
//!   - `decompile_bytecode`      @0x140003d50 (top-level Luau deserializer + lifter + upvalue linker + formatter)
//!   - `decompile_function`      @0x140005fc0 (per-function SSA + restructure + inline_locals + LocalDeclarer)
//!   - `link_upvalues`           @0x140003280 (recursively binds child closure upvalues)

mod deserializer;
mod instruction;
mod lifter;
mod op_code;

use std::ffi::CString;
use std::os::raw::c_char;
use std::panic::{self, AssertUnwindSafe};
use std::slice;
use std::sync::LazyLock;

use ast::{
    formatter::{IndentationMode, FORMATTER_INDENTATION_MODE, FORMATTER_NAMED_FUNCTIONS_LINE_INFO},
    inline_locals::{inline_locals, simplify_redundant_or_and, simplify_short_circuit_assigns},
    local_declarations::LocalDeclarer,
    name_locals::name_locals,
    replace_locals::replace_locals,
    Traverse,
};
use by_address::ByAddress;
use cfg::{
    function::Function,
    ssa::{
        self,
        structuring::{structure_conditionals, structure_jumps, structure_or_chains},
    },
};
use indexmap::IndexMap;
use lifter::Lifter;
use parking_lot::Mutex;
use petgraph::algo::dominators::simple_fast;
use rayon_core::{ThreadPool, ThreadPoolBuilder};
use rustc_hash::{FxHashMap, FxHashSet};
use triomphe::Arc;

use deserializer::bytecode::Bytecode;

// ---------------------------------------------------------------------------
// Global Rayon thread pool & mimalloc FFI runtime init
// ---------------------------------------------------------------------------

/// @0x14027e000 (Once state) + @0x14028d000 (Arc<ThreadPool>) + @0x140002ff0 (initializer;
/// panic anchor `luau-lifter\src\lib.rs:379:22`):
/// Lazily constructs a Rayon `ThreadPool` sized to the host's logical CPU count
/// (`GetSystemInfo` -> `dwNumberOfProcessors` @0x14001c390).
static DECOMPILE_POOL: LazyLock<ThreadPool> = LazyLock::new(|| {
    let threads = std::thread::available_parallelism()
        .map(|n| n.get())
        .unwrap_or(1);
    ThreadPoolBuilder::new()
        .num_threads(threads)
        .build()
        .unwrap()
});

extern "C" {
    /// Statically linked mimalloc (`mi_option_set` @0x1401e0090).
    /// Option `15` (`0x0f`) is set to `0` before the HTTP server binds.
    /// UNCERTAIN: exact `mi_option_t` enum variant name for value 15 (depends on mimalloc revision).
    fn mi_option_set(option: i32, value: i32);
}

/// @0x140009700..0x14000970c (original: `sub_140009700`):
/// `mov ecx, 0xf; xor edx, edx; jmp 0x1401e0090` (`mi_option_set(15, 0)`).
#[no_mangle]
pub extern "C" fn init_mimalloc_options() {
    unsafe { mi_option_set(15, 0) };
}

// ---------------------------------------------------------------------------
// C-ABI entrypoints called by `cpp/main.cpp` (`POST /decompile` @0x1401bc160)
// ---------------------------------------------------------------------------

/// @0x140008b30..0x140009226 (original: `sub_140008b30`):
/// C-ABI entrypoint invoked by `handle_decompile_post` (`0x1401bc160`) with
/// `encode_key = 0xCB` (203).
///
/// Confirmed behaviour from disassembly (`0x140008b30..0x140009226`) and worker
/// closure (`0x14001f0b0`):
/// 1. Ensures `DECOMPILE_POOL` is initialized (`0x14027e000` / `0x14028d000`, line 374/382).
/// 2. Null-checks `bytecode_ptr` -> returns `"Null pointer"` (fallback `"Error"`, line 392).
/// 3. Copies `[bytecode_ptr .. +bytecode_len]` into an owned `Vec<u8>`.
/// 4. Allocates `Arc<Mutex<Option<Result<String, String>>>>` (`triomphe::Arc` +
///    `parking_lot::Mutex`, `0x30` bytes) and executes `decompile_worker_job`
///    (`0x14001f0b0`) synchronously on `DECOMPILE_POOL` via `pool.install(...)`
///    (`0x1400ed340` / `0x1401e4780` / `0x1401e4890`).
/// 5. Locks the slot (`0x1401e5640` / `0x1401e5360`), takes the result (line 423),
///    and unwraps `Ok(code)` or returns `Err(msg)` as a `CString`.
/// 6. Scans for interior NUL bytes (`0x00`); if present, escapes each NUL byte to the
///    two-byte sequence `"\0"` (`0x305c` @0x140008f0d) before `CString::new` (line 452).
#[no_mangle]
pub unsafe extern "C" fn decompile_luau_bytecode(
    bytecode_ptr: *const u8,
    bytecode_len: usize,
    encode_key: u8,
) -> *mut c_char {
    // @0x140008b55..0x140008b70 (panic anchors lib.rs:374:14, 382:39): force pool init.
    let pool = &*DECOMPILE_POOL;

    // @0x140008b71..0x140008bd4 (panic anchor lib.rs:392:55)
    if bytecode_ptr.is_null() {
        return CString::new("Null pointer")
            .unwrap_or_else(|_| CString::new("Error").unwrap())
            .into_raw();
    }

    // @0x140008bf9..0x140008c5b: copy caller buffer into owned Vec<u8>.
    let bytes: Vec<u8> = if bytecode_len == 0 {
        Vec::new()
    } else {
        unsafe { slice::from_raw_parts(bytecode_ptr, bytecode_len) }.to_vec()
    };

    // @0x140008c5b..0x140008cf0 + worker @0x14001f0b0:
    // Allocates `Arc<Mutex<Option<Result<String, String>>>>` and runs `decompile_bytecode`
    // synchronously inside `DECOMPILE_POOL.install(...)`.
    let result_slot: Arc<Mutex<Option<Result<String, String>>>> = Arc::new(Mutex::new(None));
    let worker_slot = Arc::clone(&result_slot);
    pool.install(|| {
        // @0x14001f0b0 (`decompile_worker_job`): calls `decompile_bytecode` (@0x140003d50)
        // and stores `Ok(output)` under the parking_lot mutex (`0x1401e5640`/`0x1401e5360`).
        let output = decompile_bytecode(&bytes, encode_key);
        *worker_slot.lock() = Some(Ok(output));
    });

    // @0x140008cf0..0x140008d72 (panic anchor lib.rs:423:22)
    let output = match result_slot.lock().take().unwrap() {
        Ok(code) => code,
        Err(err) => {
            return CString::new(err)
                .unwrap_or_else(|_| CString::new("Error").unwrap())
                .into_raw();
        }
    };

    // @0x140008d7f..0x140008f8c: escape embedded NUL bytes (`0x00` -> `\0`, 0x305c @0x140008f0d).
    let sanitized = if output.as_bytes().contains(&0) {
        let mut escaped = Vec::with_capacity(output.len() + 8);
        for &byte in output.as_bytes() {
            if byte == 0 {
                escaped.push(b'\\');
                escaped.push(b'0');
            } else {
                escaped.push(byte);
            }
        }
        escaped
    } else {
        output.into_bytes()
    };

    // @0x140008f8c..0x14000908e (panic anchor lib.rs:452:45)
    CString::new(sanitized).unwrap().into_raw()
}

/// @0x1400095d0..0x140009603 (original: `sub_1400095d0`):
/// Reclaims a heap `char*` returned by `decompile_luau_bytecode`.
#[no_mangle]
pub unsafe extern "C" fn free_decompiled_string(cstr_ptr: *mut c_char) {
    if !cstr_ptr.is_null() {
        drop(unsafe { CString::from_raw(cstr_ptr) });
    }
}

// ---------------------------------------------------------------------------
// Core Medal/Potassium Luau decompilation pipeline
// ---------------------------------------------------------------------------

pub fn decompile_bytecode_with_opts(
    bytecode: &[u8],
    encode_key: u8,
    write_function_line_info: bool,
    indentation_mode: IndentationMode,
) -> String {
    FORMATTER_NAMED_FUNCTIONS_LINE_INFO.with(|v| v.set(write_function_line_info));
    FORMATTER_INDENTATION_MODE.with(|v| v.set(indentation_mode));

    decompile_bytecode(bytecode, encode_key)
}

/// @0x140003d50..0x140004f8f (4,671 bytes; panic anchors `luau-lifter\src\lib.rs:76,140`):
/// Deserializes Luau bytecode, lifts all protos, decompiles them with a silent panic hook
/// installed, links upvalues (`0x140003280`), names locals (`0x140081520`), formats to Luau
/// source (`0x140083470`), and falls back to the empty-script banner if the formatted output
/// is empty or whitespace-only.
pub fn decompile_bytecode(bytecode: &[u8], encode_key: u8) -> String {
    // @0x140003d83: deserialize; format `"-- Deserialization failed: {err}"` (@0x1401f7a8f) on Err.
    let chunk = match deserializer::deserialize(bytecode, encode_key) {
        Ok(chunk) => chunk,
        Err(err) => return format!("-- Deserialization failed: {err}"),
    };

    // @0x140003e42: Bytecode::Error -> `"-- Error: {msg}"` (@0x1401f7a10).
    let chunk = match chunk {
        Bytecode::Error(msg) => return format!("-- Error: {msg}"),
        Bytecode::Chunk(chunk) => chunk,
    };

    // @0x140003ede..0x140003f09: suppress default panic hook stderr output during decompilation
    // (`panic::take_hook` @0x14005a000 / `panic::set_hook` @0x140059e60).
    let prev_hook = panic::take_hook();
    panic::set_hook(Box::new(|_| {}));

    let decompile_result = panic::catch_unwind(AssertUnwindSafe(|| {
        let mut lifted = Vec::new();
        let mut stack = vec![(Arc::<Mutex<ast::Function>>::default(), chunk.main)];
        while let Some((ast_func, func_id)) = stack.pop() {
            // @0x140072e00 (`Lifter::lift`)
            let (function, upvalues, child_functions) =
                Lifter::lift(&chunk.functions, &chunk.string_table, func_id);
            lifted.push((ast_func, function, upvalues));
            stack.extend(child_functions.into_iter().map(|(a, f)| (a.0, f)));
        }

        // Panic anchor: luau-lifter\src\lib.rs:76:45
        let (main, ..) = lifted.first().unwrap().clone();

        // @0x14007b570 -> @0x140005fc0 (`decompile_function`)
        let mut upvalues = lifted
            .into_iter()
            .map(|(ast_function, function, upvalues_in)| {
                let mut args = AssertUnwindSafe(Some((
                    ast_function.clone(),
                    function,
                    upvalues_in,
                )));

                let result = panic::catch_unwind(move || {
                    let (ast_function, function, upvalues_in) = args.take().unwrap();
                    decompile_function(ast_function, function, upvalues_in)
                });

                match result {
                    Ok(res) => res,
                    Err(_) => {
                        ast_function
                            .lock()
                            .body
                            .push(ast::Comment::new("failed to decompile".to_string()).into());
                        (ByAddress(ast_function), Vec::new())
                    }
                }
            })
            .collect::<FxHashMap<_, _>>();

        let main = ByAddress(main);
        upvalues.remove(&main);
        // Panic anchor: luau-lifter\src\lib.rs:140:52
        let mut body = Arc::try_unwrap(main.0).unwrap().into_inner().body;
        link_upvalues(&mut body, &mut upvalues); // @0x140003280
        name_locals(&mut body, true); // @0x140081520
        body.to_string() // @0x140083470
    }));

    // @0x140004d80: restore previous panic hook.
    panic::set_hook(prev_hook);

    // @0x140004d86..0x140004f66: convert caught panic payload or empty output to Lua comment.
    let output = match decompile_result {
        Ok(source) => source,
        Err(payload) => {
            let msg = if let Some(s) = payload.downcast_ref::<&str>() {
                *s
            } else if let Some(s) = payload.downcast_ref::<String>() {
                s.as_str()
            } else {
                // @0x1401f7980
                "unknown panic"
            };
            // @0x1401f798d
            format!("-- Decompilation failed: {msg}")
        }
    };

    // @0x140004ed3 (`str::trim`): empty script fallback (@0x1401f7a50, 0x3f bytes).
    if output.trim().is_empty() {
        "-- (empty script; the compiled main function has no statements)".to_string()
    } else {
        output
    }
}

/// @0x140005fc0..0x14000753a (5,498 bytes):
/// Per-function decompilation pipeline:
/// 1. SSA construction + iterative CFG structuring (`structure_jumps`, `ssa::inline`,
///    `structure_conditionals`, `structure_or_chains`, `remove_unnecessary_params`).
/// 2. SSA destruction (`ssa::Destructor::destruct` @0x1400b4920).
/// 3. CFG restructuring + fork post-passes (`restructure::lift` @0x1400c2bb0).
/// 4. Fork AST simplification & inlining (`simplify_short_circuit_assigns` @0x1400de790,
///    `simplify_redundant_or_and` @0x1400df380, `inline_locals` @0x1400dd0c0).
/// 5. Local declaration placement (`LocalDeclarer::declare_locals` @0x1400e45d0).
fn decompile_function(
    ast_function: Arc<Mutex<ast::Function>>,
    mut function: Function,
    upvalues_in: Vec<ast::RcLocal>,
) -> (ByAddress<Arc<Mutex<ast::Function>>>, Vec<ast::RcLocal>) {
    let (local_count, local_groups, upvalue_in_groups, upvalue_passed_groups) =
        cfg::ssa::construct(&mut function, &upvalues_in);

    let upvalue_in_locals: FxHashSet<ast::RcLocal> = upvalue_in_groups
        .iter()
        .flat_map(|(_, g)| g.iter().cloned())
        .collect();

    let upvalue_to_group = upvalue_in_groups
        .into_iter()
        .chain(
            upvalue_passed_groups
                .into_iter()
                .map(|m| (ast::RcLocal::default(), m)),
        )
        .flat_map(|(i, g)| g.into_iter().map(move |u| (u, i.clone())))
        .collect::<IndexMap<_, _>>();

    let local_to_group = local_groups
        .into_iter()
        .enumerate()
        .flat_map(|(i, g)| g.into_iter().map(move |l| (l, i)))
        .collect::<FxHashMap<_, _>>();

    let mut changed = true;
    let mut iteration = 0;
    let mut dominators = simple_fast(function.graph(), function.entry().unwrap());
    let mut dominators_valid = true;

    while changed {
        iteration += 1;
        if iteration > 20 {
            break;
        }
        changed = false;

        if !dominators_valid {
            dominators = simple_fast(function.graph(), function.entry().unwrap());
            dominators_valid = true;
        }

        if structure_jumps(&mut function, &dominators) {
            changed = true;
            dominators_valid = false;
        }

        ssa::inline::inline(&mut function, &local_to_group, &upvalue_to_group);

        if structure_conditionals(&mut function) {
            changed = true;
            dominators_valid = false;
        }

        if structure_or_chains(&mut function) {
            changed = true;
            dominators_valid = false;
        }

        let mut local_map = FxHashMap::default();
        if ssa::construct::remove_unnecessary_params(&mut function, &mut local_map) {
            changed = true;
        }
        ssa::construct::apply_local_map(&mut function, local_map);
    }

    let mut locals_to_ignore: FxHashSet<ast::RcLocal> = upvalues_in.iter().cloned().collect();
    locals_to_ignore.extend(function.parameters.iter().cloned());

    for (ssa_version, _) in &upvalue_to_group {
        if upvalue_in_locals.contains(ssa_version) {
            locals_to_ignore.insert(ssa_version.clone());
        }
    }

    for (ssa_version, _) in &local_to_group {
        for param in &function.parameters {
            if ssa_version == param {
                continue;
            }
            if let (Some(&version_group), Some(&param_group)) =
                (local_to_group.get(ssa_version), local_to_group.get(param))
            {
                if version_group == param_group {
                    locals_to_ignore.insert(ssa_version.clone());
                }
            }
        }
    }

    // @0x1400b45c0 + @0x1400b4920
    ssa::Destructor::new(
        &mut function,
        upvalue_to_group,
        upvalues_in.iter().cloned().collect(),
        local_count,
    )
    .destruct();

    let params = std::mem::take(&mut function.parameters);
    let is_variadic = function.is_variadic;

    // @0x1400c2bb0: CFG structuring + fork prepass/loop_recovery/goto_lowering/post_pass
    let mut block = restructure::lift(function);

    // Fork AST passes executed inside `decompile_function` (@0x140005fc0 lines 1553..1561):
    let protected_locals: FxHashSet<ast::RcLocal> = upvalues_in.iter().cloned().collect();
    simplify_short_circuit_assigns(&mut block); // @0x1400de790
    simplify_redundant_or_and(&mut block); // @0x1400df380
    inline_locals(&mut block, &protected_locals); // @0x1400dd0c0

    // @0x1400e45d0: insert `local` declarations at common dominators
    let shared_block: Arc<Mutex<ast::Block>> = Arc::new(block.into());
    LocalDeclarer::default().declare_locals(Arc::clone(&shared_block), &locals_to_ignore);

    {
        let mut ast_function = ast_function.lock();
        ast_function.body = Arc::try_unwrap(shared_block).unwrap().into_inner();
        ast_function.parameters = params;
        ast_function.is_variadic = is_variadic;
    }
    (ByAddress(ast_function), upvalues_in)
}

/// @0x140003280..0x14000392f (1,711 bytes):
/// Recursively binds upvalue locals of nested closures to the enclosing function's locals.
fn link_upvalues(
    body: &mut ast::Block,
    upvalues: &mut FxHashMap<ByAddress<Arc<Mutex<ast::Function>>>, Vec<ast::RcLocal>>,
) {
    for stat in &mut body.0 {
        stat.traverse_rvalues(&mut |rvalue| {
            if let ast::RValue::Closure(closure) = rvalue {
                let old_upvalues = &upvalues[&closure.function];
                let mut function = closure.function.lock();
                let mut local_map =
                    FxHashMap::with_capacity_and_hasher(old_upvalues.len(), Default::default());
                for (old, new) in
                    old_upvalues
                        .iter()
                        .zip(closure.upvalues.iter().map(|u| match u {
                            ast::Upvalue::Copy(l) | ast::Upvalue::Ref(l) => l,
                        }))
                {
                    if let Some(name) = old.name() {
                        new.set_name_if_unnamed(Some(name));
                    }
                    local_map.insert(old.clone(), new.clone());
                }
                link_upvalues(&mut function.body, upvalues);
                replace_locals(&mut function.body, &local_map);
            }
        });
        match stat {
            ast::Statement::If(r#if) => {
                link_upvalues(&mut r#if.then_block.lock(), upvalues);
                link_upvalues(&mut r#if.else_block.lock(), upvalues);
            }
            ast::Statement::While(r#while) => {
                link_upvalues(&mut r#while.block.lock(), upvalues);
            }
            ast::Statement::Repeat(repeat) => {
                link_upvalues(&mut repeat.block.lock(), upvalues);
            }
            ast::Statement::NumericFor(numeric_for) => {
                link_upvalues(&mut numeric_for.block.lock(), upvalues);
            }
            ast::Statement::GenericFor(generic_for) => {
                link_upvalues(&mut generic_for.block.lock(), upvalues);
            }
            _ => {}
        }
    }
}
