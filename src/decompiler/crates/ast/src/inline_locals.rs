//! [OpenPotassium] Reconstructed from B2 Stage-2 (`stage2_Decompiler.exe`)
//! Source SHA-256 : eb9cdc2394b3a807de2edb19d7dc1b8115227e4bc5686a93cd9f712de5b4952f
//! Literal Path   : `ast\src\inline_locals.rs` (replaces upstream `ast/src/inline_temporaries.rs`)
//! Compiler       : rustc nightly-x86_64-pc-windows-msvc (`e370b60cf2b0d3e4b55923ec1558c5b5f8970cfb`)
//! Panic Anchors  : lines 76, 77, 78 (`0x1400de790`), 211, 215, 218, 288, 312 (`0x1400dac80`),
//!                  795:42 (18 visitor monomorphisations including `0x1400ee400`, `0x140102de0`)

use rustc_hash::{FxHashMap, FxHashSet};

use crate::{
    Binary, BinaryOperation, Block, LValue, Literal, LocalRw, RValue, RcLocal, Select, Statement,
    Traverse, Unary, UnaryOperation,
};

/// @0x1400dd0c0 (1,020 bytes): Fixpoint local-inlining driver.
///
/// Called from `decompile_function` (`0x140005fc0` @ `0x140006c58`) after
/// `simplify_short_circuit_assigns` (`0x1400de790`) and `simplify_redundant_or_and`
/// (`0x1400df380`), with `protected_locals` holding the function's incoming upvalues.
pub fn inline_locals(block: &mut Block, protected_locals: &FxHashSet<RcLocal>) {
    loop {
        let context = collect_local_counts(block, protected_locals); // @0x1400df8e0
        if !inline_block_once(block, &context) {
            break;
        }
    }
}

/// @0x1400de790 (2,084 bytes; panic anchors `ast/src/inline_locals.rs:76,77,78`):
/// Collapses adjacent assignment + single-statement `if` short-circuit patterns into
/// `and` / `or` binary expressions:
///
/// ```lua
/// v = expr1
/// if v then v = expr2 end       -->  v = expr1 and expr2
/// if not v then v = expr2 end   -->  v = expr1 or expr2
/// ```
///
/// Only collapses when `expr2` does not read `v` and the `if` has an empty `else` block.
pub fn simplify_short_circuit_assigns(block: &mut Block) {
    for statement in block.iter_mut() {
        match statement {
            Statement::If(if_stat) => {
                simplify_short_circuit_assigns(&mut if_stat.then_block.lock());
                simplify_short_circuit_assigns(&mut if_stat.else_block.lock());
            }
            Statement::While(while_stat) => {
                simplify_short_circuit_assigns(&mut while_stat.block.lock());
            }
            Statement::Repeat(repeat_stat) => {
                simplify_short_circuit_assigns(&mut repeat_stat.block.lock());
            }
            Statement::NumericFor(for_stat) => {
                simplify_short_circuit_assigns(&mut for_stat.block.lock());
            }
            Statement::GenericFor(for_stat) => {
                simplify_short_circuit_assigns(&mut for_stat.block.lock());
            }
            _ => {}
        }
    }

    let mut index = 0;
    while index + 1 < block.len() {
        let matched = (|| -> Option<RValue> {
            let Statement::Assign(assign) = &block[index] else {
                return None;
            };
            if assign.left.len() != 1 || assign.right.len() != 1 {
                return None;
            }
            let LValue::Local(target_local) = &assign.left[0] else {
                return None;
            };

            let Statement::If(if_stat) = &block[index + 1] else {
                return None;
            };
            if !if_stat.else_block.lock().is_empty() {
                return None;
            }

            let op = match &if_stat.condition {
                RValue::Local(cond_local) if cond_local == target_local => BinaryOperation::And,
                RValue::Unary(Unary {
                    operation: UnaryOperation::Not,
                    value,
                }) if matches!(value.as_ref(), RValue::Local(cond_local) if cond_local == target_local) =>
                {
                    BinaryOperation::Or
                }
                _ => return None,
            };

            let then_guard = if_stat.then_block.lock();
            if then_guard.len() != 1 {
                return None;
            }
            let Statement::Assign(inner_assign) = &then_guard[0] else {
                return None;
            };
            if inner_assign.left.len() != 1 || inner_assign.right.len() != 1 {
                return None;
            }
            let LValue::Local(inner_local) = &inner_assign.left[0] else {
                return None;
            };
            if inner_local != target_local {
                return None;
            }

            let rhs1 = assign.right[0].clone();
            let rhs2 = inner_assign.right[0].clone();
            if rhs2.values_read().iter().any(|read| *read == target_local) {
                return None;
            }

            Some(RValue::Binary(Binary::new(rhs1, rhs2, op)))
        })();

        if let Some(combined) = matched {
            if let Statement::Assign(assign) = &mut block[index] {
                assign.right[0] = combined;
            }
            block.remove(index + 1);
        } else {
            index += 1;
        }
    }
}

/// @0x1400df380 (disassembled): Simplifies redundant `(a and truthy) or a` binary
/// expressions into `a` across all nested blocks and statement `RValue` trees.
///
/// Checked truthy tags on the right operand of `and` (`0x14002d7c6..0x14002d847`):
/// `Table` (5), `Closure` (10), `Literal::Number` / `Literal::String` / `Literal::Vector`,
/// or `Literal::Boolean(true)`.
pub fn simplify_redundant_or_and(block: &mut Block) {
    for statement in block.iter_mut() {
        match statement {
            Statement::If(if_stat) => {
                simplify_redundant_or_and(&mut if_stat.then_block.lock());
                simplify_redundant_or_and(&mut if_stat.else_block.lock());
            }
            Statement::While(while_stat) => {
                simplify_redundant_or_and(&mut while_stat.block.lock());
            }
            Statement::Repeat(repeat_stat) => {
                simplify_redundant_or_and(&mut repeat_stat.block.lock());
            }
            Statement::NumericFor(for_stat) => {
                simplify_redundant_or_and(&mut for_stat.block.lock());
            }
            Statement::GenericFor(for_stat) => {
                simplify_redundant_or_and(&mut for_stat.block.lock());
            }
            _ => {}
        }

        statement.post_traverse_rvalues::<_, ()>(&mut |rvalue| {
            let simplified = match rvalue {
                RValue::Binary(Binary {
                    left,
                    right,
                    operation: BinaryOperation::Or,
                }) => match left.as_ref() {
                    RValue::Binary(Binary {
                        left: inner_left,
                        right: inner_right,
                        operation: BinaryOperation::And,
                    }) if inner_left == right && is_guaranteed_truthy(inner_right) => {
                        Some(left.as_ref().clone())
                    }
                    _ => None,
                },
                _ => None,
            };
            if let Some(replacement) = simplified {
                *rvalue = replacement;
            }
            None
        });
    }
}

fn is_guaranteed_truthy(value: &RValue) -> bool {
    matches!(
        value,
        RValue::Table(_)
            | RValue::Closure(_)
            | RValue::Literal(
                Literal::Number(_)
                    | Literal::String(_)
                    | Literal::Vector(..)
                    | Literal::Boolean(true)
            )
    )
}

/// Per-iteration context built by `collect_local_counts` (@0x1400df8e0).
/// Layout in binary: `reads` at `+0x00`, `writes` at `+0x20`; `protected_locals`
/// is passed alongside as `param_3` of `0x1400dac80`.
struct InlineContext<'a> {
    reads: FxHashMap<RcLocal, usize>,
    writes: FxHashMap<RcLocal, usize>,
    protected_locals: &'a FxHashSet<RcLocal>,
}

/// @0x1400df8e0 (1,838 bytes): Count reads and writes of every `RcLocal` across `block`
/// and all nested control-flow blocks using upstream `ast::LocalRw`.
fn collect_local_counts<'a>(
    block: &Block,
    protected_locals: &'a FxHashSet<RcLocal>,
) -> InlineContext<'a> {
    let mut reads = FxHashMap::default();
    let mut writes = FxHashMap::default();
    count_block_locals(block, &mut reads, &mut writes);
    InlineContext {
        reads,
        writes,
        protected_locals,
    }
}

fn count_block_locals(
    block: &Block,
    reads: &mut FxHashMap<RcLocal, usize>,
    writes: &mut FxHashMap<RcLocal, usize>,
) {
    for statement in block.iter() {
        // @0x1400e0670 (Statement::values_read)
        for local in statement.values_read() {
            *reads.entry(local.clone()).or_default() += 1;
        }
        // @0x1400e0a40 (Statement::values_written)
        for local in statement.values_written() {
            *writes.entry(local.clone()).or_default() += 1;
        }

        match statement {
            Statement::If(if_stat) => {
                count_block_locals(&if_stat.then_block.lock(), reads, writes);
                count_block_locals(&if_stat.else_block.lock(), reads, writes);
            }
            Statement::While(while_stat) => {
                count_block_locals(&while_stat.block.lock(), reads, writes);
            }
            Statement::Repeat(repeat_stat) => {
                count_block_locals(&repeat_stat.block.lock(), reads, writes);
            }
            Statement::NumericFor(for_stat) => {
                count_block_locals(&for_stat.block.lock(), reads, writes);
            }
            Statement::GenericFor(for_stat) => {
                count_block_locals(&for_stat.block.lock(), reads, writes);
            }
            _ => {}
        }
    }
}

/// @0x1400dac80 (6,160 bytes; panic anchors `ast/src/inline_locals.rs:211,215,218,288,312`):
/// Single pass of recursive local inlining.
///
/// 1. Recurses into the five nested-block kinds (`If`, `While`, `Repeat`, `NumericFor`, `GenericFor`).
/// 2. Scans statements in order, attempting:
///    - Phase A (iterator-header merge into `GenericFor`);
///    - Phase B (single-use temporary inlining, deferred for pure expressions and immediate
///      for call-like expressions).
fn inline_block_once(block: &mut Block, context: &InlineContext<'_>) -> bool {
    let mut changed = false;

    for statement in block.iter_mut() {
        match statement {
            Statement::If(if_stat) => {
                changed |= inline_block_once(&mut if_stat.then_block.lock(), context);
                changed |= inline_block_once(&mut if_stat.else_block.lock(), context);
            }
            Statement::While(while_stat) => {
                changed |= inline_block_once(&mut while_stat.block.lock(), context);
            }
            Statement::Repeat(repeat_stat) => {
                changed |= inline_block_once(&mut repeat_stat.block.lock(), context);
            }
            Statement::NumericFor(for_stat) => {
                changed |= inline_block_once(&mut for_stat.block.lock(), context);
            }
            Statement::GenericFor(for_stat) => {
                changed |= inline_block_once(&mut for_stat.block.lock(), context);
            }
            _ => {}
        }
    }

    let mut index = 0;
    while index < block.len() {
        // Phase A: multi-target call assignment merged into a subsequent `GenericFor` header.
        if let Some(target_index) = find_iterator_merge_target(block, index, context) {
            merge_iterator_into_generic_for(block, index, target_index);
            changed = true;
            // Call assignment removed; next statement shifts into `index`.
            continue;
        }

        // Phase B: single-use temporary assignment (`left.len == 1 && right.len == 1`).
        if let Some((local, value, pure)) = extract_single_use_candidate(&block[index], context) {
            let replaced = if pure {
                inline_deferred_value(block, index, &local, &value)
            } else {
                inline_immediate_value(block, index, &local, &value)
            };
            if replaced {
                block.remove(index); // @0x1400f4080 + @0x1400d91a0
                changed = true;
                continue;
            }
        }

        index += 1;
    }

    changed
}

// ---------------------------------------------------------------------------
// Phase A: Iterator-header merge into `GenericFor` (@0x1400dac80)
// ---------------------------------------------------------------------------

/// Scans forward from a multi-target call assignment (`local a, b, ... = call()`) for a
/// matching `GenericFor` header separated only by literal-only single-write `Assign`s.
fn find_iterator_merge_target(
    block: &Block,
    call_index: usize,
    context: &InlineContext<'_>,
) -> Option<usize> {
    let Statement::Assign(assign) = &block[call_index] else {
        return None;
    };
    if assign.left.len() < 2 || assign.right.len() != 1 {
        return None;
    }
    if !matches!(
        assign.right[0],
        RValue::Call(_) | RValue::MethodCall(_) | RValue::Select(_)
    ) {
        return None;
    }

    // @0x140037050: collect LHS locals; abort if any LHS is not `LValue::Local`.
    let locals: Vec<&RcLocal> = assign
        .left
        .iter()
        .map(LValue::as_local)
        .collect::<Option<Vec<_>>>()?;

    if locals
        .iter()
        .any(|local| context.protected_locals.contains(*local))
    {
        return None;
    }

    // @0x1400e0d20 (RValue::values_read)
    let call_reads = assign.right[0].values_read();

    for target_index in (call_index + 1)..block.len() {
        match &block[target_index] {
            Statement::Assign(intervening) => {
                if !intervening.right.iter().all(is_literal_only) {
                    return None;
                }
                for lvalue in &intervening.left {
                    let local = lvalue.as_local()?;
                    if context.protected_locals.contains(local) {
                        return None;
                    }
                    if call_reads.iter().any(|read| *read == local) {
                        return None;
                    }
                    if context.writes.get(local) != Some(&1) {
                        return None;
                    }
                }
            }
            Statement::GenericFor(generic_for) => {
                if generic_for.right.len() != 3 || locals.len() > 3 {
                    return None;
                }
                let leading = 3 - locals.len();
                for (value, local) in generic_for.right[leading..].iter().zip(&locals) {
                    match value {
                        RValue::Local(header_local) if header_local == *local => {}
                        _ => return None,
                    }
                }
                for value in &generic_for.right[..leading] {
                    match value {
                        RValue::Literal(_) => {}
                        RValue::Local(local) if !context.protected_locals.contains(local) => {}
                        _ => return None,
                    }
                }
                return Some(target_index);
            }
            _ => return None,
        }
    }

    None
}

/// @0x1400daa00 (160 bytes): Recursive literal-only expression predicate.
/// Accepts `Literal` and `Table` whose entries each have key `None` or literal-only and
/// value literal-only.
fn is_literal_only(value: &RValue) -> bool {
    match value {
        RValue::Literal(_) => true,
        RValue::Table(table) => table.0.iter().all(|(key, val)| {
            key.as_ref().map_or(true, is_literal_only) && is_literal_only(val)
        }),
        _ => false,
    }
}

/// Proven merge tail of Phase A (@0x1400dac80): unwraps `Select::Call`/`Select::MethodCall`
/// into plain `Call`/`MethodCall`, truncates the `GenericFor`'s `right` vector to `3 - left.len()`,
/// pushes the call value, and removes the assignment statement.
fn merge_iterator_into_generic_for(block: &mut Block, call_index: usize, target_index: usize) {
    let Statement::Assign(call_assign) = &mut block[call_index] else {
        unreachable!("caller verified Assign at call_index");
    };
    let leading = 3 - call_assign.left.len();
    let popped = call_assign
        .right
        .pop()
        .expect("caller verified right.len() == 1");

    let value = match popped {
        RValue::Select(Select::Call(call)) => RValue::Call(call),
        RValue::Select(Select::MethodCall(method_call)) => RValue::MethodCall(method_call),
        other => other,
    };

    let Statement::GenericFor(generic_for) = &mut block[target_index] else {
        unreachable!("caller verified GenericFor at target_index");
    };
    if generic_for.right.len() >= leading {
        generic_for.right.truncate(leading); // @0x1400da800
    }
    generic_for.right.push(value); // @0x1400daaa0

    block.remove(call_index); // @0x1400f4080 + @0x1400d91a0
}

// ---------------------------------------------------------------------------
// Phase B: Single-use temporary inliner (@0x1400dac80)
// ---------------------------------------------------------------------------

/// Candidate predicate for Phase B (@0x1400dac80):
/// `Assign` with 1 local LHS, 1 RHS that is either pure (`is_side_effect_free` @0x1400de190)
/// or call-like (`Call`/`MethodCall`/`Select`), not in `protected_locals`, and
/// `reads == 1 && writes == 1`.
fn extract_single_use_candidate(
    statement: &Statement,
    context: &InlineContext<'_>,
) -> Option<(RcLocal, RValue, bool)> {
    let Statement::Assign(assign) = statement else {
        return None;
    };
    if assign.left.len() != 1 || assign.right.len() != 1 {
        return None;
    }
    let LValue::Local(local) = &assign.left[0] else {
        return None;
    };
    if context.protected_locals.contains(local) {
        return None;
    }

    let value = &assign.right[0];
    let pure = is_side_effect_free(value); // @0x1400de190
    if !pure
        && !matches!(
            value,
            RValue::Call(_) | RValue::MethodCall(_) | RValue::Select(_)
        )
    {
        return None;
    }

    if context.reads.get(local) != Some(&1) || context.writes.get(local) != Some(&1) {
        return None;
    }

    Some((local.clone(), value.clone(), pure)) // @0x1400e13c0
}

/// Deferred path for side-effect-free single-use values (@0x1400dac80).
fn inline_deferred_value(
    block: &mut Block,
    definition_index: usize,
    local: &RcLocal,
    value: &RValue,
) -> bool {
    let reads = value.values_read();
    let globals = collect_global_names(value); // @0x1400de3d0
    let has_index = contains_index(value); // @0x1400dcef0
    let reject_calls = !globals.is_empty() || has_index;

    for target_index in (definition_index + 1)..block.len() {
        if block[target_index]
            .values_read()
            .iter()
            .any(|read| *read == local)
        {
            return substitute_local(
                &mut block[target_index],
                local,
                value.clone(),
                false,
                reject_calls,
            );
        }

        if deferred_inline_conflicts(&block[target_index], &reads, &globals, has_index) {
            return false;
        }
    }

    false
}

/// Immediate path for call-like single-use values (@0x1400dac80).
fn inline_immediate_value(
    block: &mut Block,
    definition_index: usize,
    local: &RcLocal,
    value: &RValue,
) -> bool {
    let next_index = definition_index + 1;
    if next_index >= block.len() {
        return false;
    }
    if !block[next_index]
        .values_read()
        .iter()
        .any(|read| *read == local)
    {
        return false;
    }
    if !statement_values_contain_local(&block[next_index], local) {
        return false;
    }

    substitute_local(&mut block[next_index], local, value.clone(), true, true)
}

/// @0x1400dd600: Deferred-inline conflict checker for an intervening statement.
fn deferred_inline_conflicts(
    statement: &Statement,
    reads: &[&RcLocal],
    globals: &[Vec<u8>],
    has_index: bool,
) -> bool {
    if statement
        .values_written()
        .iter()
        .any(|written| reads.iter().any(|read| *read == *written))
    {
        return true;
    }

    if !globals.is_empty() || has_index {
        if matches!(statement, Statement::Call(_) | Statement::MethodCall(_)) {
            return true;
        }
        if statement_direct_rvalues(statement)
            .into_iter()
            .any(contains_call)
        {
            return true;
        }

        if let Statement::Assign(assign) = statement {
            for lvalue in &assign.left {
                if let LValue::Global(global) = lvalue {
                    if globals.iter().any(|name| name == &global.0) {
                        return true;
                    }
                }
            }
        }

        if has_index {
            match statement {
                Statement::SetList(_) => return true,
                Statement::Assign(assign)
                    if assign
                        .left
                        .iter()
                        .any(|lvalue| matches!(lvalue, LValue::Index(_))) =>
                {
                    return true;
                }
                _ => {}
            }
        }
    }

    match statement {
        Statement::If(if_stat) => {
            block_deferred_conflicts(&if_stat.then_block.lock(), reads, globals, has_index)
                || block_deferred_conflicts(&if_stat.else_block.lock(), reads, globals, has_index)
        }
        Statement::While(while_stat) => {
            block_deferred_conflicts(&while_stat.block.lock(), reads, globals, has_index)
        }
        Statement::Repeat(repeat_stat) => {
            block_deferred_conflicts(&repeat_stat.block.lock(), reads, globals, has_index)
        }
        Statement::NumericFor(for_stat) => {
            block_deferred_conflicts(&for_stat.block.lock(), reads, globals, has_index)
        }
        Statement::GenericFor(for_stat) => {
            block_deferred_conflicts(&for_stat.block.lock(), reads, globals, has_index)
        }
        _ => false,
    }
}

fn block_deferred_conflicts(
    block: &Block,
    reads: &[&RcLocal],
    globals: &[Vec<u8>],
    has_index: bool,
) -> bool {
    block
        .iter()
        .any(|stmt| deferred_inline_conflicts(stmt, reads, globals, has_index))
}

fn lvalue_rvalues(lvalue: &LValue) -> Vec<&RValue> {
    match lvalue {
        LValue::Local(_) | LValue::Global(_) => Vec::new(),
        LValue::Index(index) => vec![&index.left, &index.right],
    }
}

/// Direct `RValue` slots of a statement (excluding nested blocks), matching jump table `0x140209da0`.
fn statement_direct_rvalues(statement: &Statement) -> Vec<&RValue> {
    match statement {
        Statement::Assign(assign) => assign
            .left
            .iter()
            .flat_map(lvalue_rvalues)
            .chain(assign.right.iter())
            .collect(),
        Statement::Call(call) => std::iter::once(call.value.as_ref())
            .chain(call.arguments.iter())
            .collect(),
        Statement::MethodCall(method_call) => std::iter::once(method_call.value.as_ref())
            .chain(method_call.arguments.iter())
            .collect(),
        Statement::If(if_stat) => vec![&if_stat.condition],
        Statement::While(while_stat) => vec![&while_stat.condition],
        Statement::Repeat(repeat_stat) => vec![&repeat_stat.condition],
        Statement::NumForInit(init) => lvalue_rvalues(&init.counter.0)
            .into_iter()
            .chain(lvalue_rvalues(&init.limit.0))
            .chain(lvalue_rvalues(&init.step.0))
            .chain(std::iter::once(&init.counter.1))
            .chain(std::iter::once(&init.limit.1))
            .chain(std::iter::once(&init.step.1))
            .collect(),
        Statement::NumForNext(next) => lvalue_rvalues(&next.counter.0)
            .into_iter()
            .chain(std::iter::once(&next.counter.1))
            .chain(std::iter::once(&next.step))
            .chain(std::iter::once(&next.limit))
            .collect(),
        Statement::NumericFor(for_stat) => {
            vec![&for_stat.initial, &for_stat.limit, &for_stat.step]
        }
        Statement::GenericForInit(init) => init
            .0
            .left
            .iter()
            .flat_map(lvalue_rvalues)
            .chain(init.0.right.iter())
            .collect(),
        Statement::GenericForNext(next) => next
            .res_locals
            .iter()
            .flat_map(lvalue_rvalues)
            .chain(std::iter::once(&next.generator))
            .chain(std::iter::once(&next.state))
            .collect(),
        Statement::GenericFor(for_stat) => for_stat.right.iter().collect(),
        Statement::Return(ret) => ret.values.iter().collect(),
        Statement::SetList(set_list) => set_list
            .tail
            .iter()
            .chain(set_list.values.iter())
            .collect(),
        _ => Vec::new(),
    }
}

/// @0x1400de3d0 (321 bytes): Collect cloned global names referenced within `value`.
fn collect_global_names(value: &RValue) -> Vec<Vec<u8>> {
    let mut names = Vec::new();
    collect_global_names_into(value, &mut names);
    names
}

fn collect_global_names_into(value: &RValue, names: &mut Vec<Vec<u8>>) {
    if let RValue::Global(global) = value {
        names.push(global.0.clone());
    }
    for child in child_rvalues(value) {
        collect_global_names_into(child, names);
    }
}

/// @0x1400dcef0: Returns `true` if `value` is `RValue::Index` or contains one.
fn contains_index(value: &RValue) -> bool {
    if matches!(value, RValue::Index(_)) {
        return true;
    }
    child_rvalues(value).into_iter().any(contains_index)
}

/// @0x1400de190 (92 bytes): Fork's side-effect-free predicate for Phase B inlining.
/// Note: treats `RValue::Global` as pure; global write ordering is enforced separately
/// via `collect_global_names` + `deferred_inline_conflicts`.
fn is_side_effect_free(value: &RValue) -> bool {
    match value {
        RValue::Local(_) | RValue::Global(_) | RValue::Literal(_) => true,
        RValue::Index(index) => is_side_effect_free(&index.left) && is_side_effect_free(&index.right),
        RValue::Unary(unary) => is_side_effect_free(&unary.value),
        RValue::Binary(binary) => {
            is_side_effect_free(&binary.left) && is_side_effect_free(&binary.right)
        }
        _ => false,
    }
}

/// @0x1400dcfd0 (165 bytes): Returns `true` if `value` is or contains a `Call`, `MethodCall`,
/// or `Select`.
fn contains_call(value: &RValue) -> bool {
    if matches!(
        value,
        RValue::Call(_) | RValue::MethodCall(_) | RValue::Select(_)
    ) {
        return true;
    }
    child_rvalues(value).into_iter().any(contains_call)
}

/// @0x1400e1200 (412 bytes; 12-entry table @0x14020a04c): Direct `RValue` children in
/// exact evaluation order.
fn child_rvalues(value: &RValue) -> Vec<&RValue> {
    match value {
        RValue::Local(_)
        | RValue::Global(_)
        | RValue::VarArg(_)
        | RValue::Literal(_)
        | RValue::Closure(_) => Vec::new(),
        RValue::Call(call) => std::iter::once(call.value.as_ref())
            .chain(call.arguments.iter())
            .collect(),
        RValue::MethodCall(method_call) => std::iter::once(method_call.value.as_ref())
            .chain(method_call.arguments.iter())
            .collect(),
        RValue::Table(table) => table
            .0
            .iter()
            .flat_map(|(key, val)| key.iter().chain(std::iter::once(val)))
            .collect(),
        RValue::Index(index) => vec![&index.left, &index.right],
        RValue::Unary(unary) => vec![&unary.value],
        RValue::Binary(binary) => vec![&binary.left, &binary.right],
        RValue::Select(select) => match select {
            Select::VarArg(_) => Vec::new(),
            Select::Call(call) => std::iter::once(call.value.as_ref())
                .chain(call.arguments.iter())
                .collect(),
            Select::MethodCall(method_call) => std::iter::once(method_call.value.as_ref())
                .chain(method_call.arguments.iter())
                .collect(),
        },
    }
}

/// Mutable twin of `child_rvalues` (@0x1400e1200).
fn child_rvalues_mut(value: &mut RValue) -> Vec<&mut RValue> {
    match value {
        RValue::Local(_)
        | RValue::Global(_)
        | RValue::VarArg(_)
        | RValue::Literal(_)
        | RValue::Closure(_) => Vec::new(),
        RValue::Call(call) => std::iter::once(call.value.as_mut())
            .chain(call.arguments.iter_mut())
            .collect(),
        RValue::MethodCall(method_call) => std::iter::once(method_call.value.as_mut())
            .chain(method_call.arguments.iter_mut())
            .collect(),
        RValue::Table(table) => table
            .0
            .iter_mut()
            .flat_map(|(key, val)| key.iter_mut().chain(std::iter::once(val)))
            .collect(),
        RValue::Index(index) => vec![&mut index.left, &mut index.right],
        RValue::Unary(unary) => vec![&mut unary.value],
        RValue::Binary(binary) => vec![&mut binary.left, &mut binary.right],
        RValue::Select(select) => match select {
            Select::VarArg(_) => Vec::new(),
            Select::Call(call) => std::iter::once(call.value.as_mut())
                .chain(call.arguments.iter_mut())
                .collect(),
            Select::MethodCall(method_call) => std::iter::once(method_call.value.as_mut())
                .chain(method_call.arguments.iter_mut())
                .collect(),
        },
    }
}

/// Phase-B immediate-path precheck (jump table `0x140209d4c` inside `0x1400dac80`,
/// variant checkers `0x14002c6e0`, `0x14002be40`, `0x1400ee9f0`, `0x1400147a0`,
/// `0x14002d680`, `0x140037f30`, `0x140042d30`, `0x140043850`, `0x1400441b0`,
/// `0x140044c60`, `0x140046090`, `0x1400421c0`, `0x1400155f0`, `0x140016110`):
/// confirms `local` appears in the statement's direct `RValue` slots (not only inside a nested block).
fn statement_values_contain_local(statement: &Statement, local: &RcLocal) -> bool {
    statement_direct_rvalues(statement)
        .into_iter()
        .any(|value| rvalue_contains_local(value, local))
}

fn rvalue_contains_local(value: &RValue, local: &RcLocal) -> bool {
    match value {
        RValue::Local(candidate) => candidate == local,
        _ => child_rvalues(value)
            .into_iter()
            .any(|child| rvalue_contains_local(child, local)),
    }
}

// ---------------------------------------------------------------------------
// Guarded substitution visitors (@0x1400de5b0 + 14 variant visitors)
// ---------------------------------------------------------------------------

#[derive(Clone, Copy, PartialEq, Eq)]
enum VisitResult {
    /// 0: stop the substitution pass without replacing.
    Abort,
    /// 1: the scratch value was moved into the target `RValue::Local` slot.
    Replaced,
    /// 2: continue walking siblings.
    Continue,
}

struct ReplaceContext<'a> {
    target: &'a RcLocal,
    require_first: bool,
    saw_other: bool,
    scratch: Option<RValue>,
    reject_calls: bool,
}

/// @0x1400de5b0 (427 bytes; dispatch table `0x140209e48`, wrappers `0x1400de649..0x1400de748`):
/// Attempts to substitute `value` for the target `local` in `statement`'s direct expression slots.
fn substitute_local(
    statement: &mut Statement,
    local: &RcLocal,
    value: RValue,
    require_first: bool,
    reject_calls: bool,
) -> bool {
    let mut context = ReplaceContext {
        target: local,
        require_first,
        saw_other: false,
        scratch: Some(value),
        reject_calls,
    };
    matches!(
        visit_statement_for_replace(statement, &mut context),
        VisitResult::Replaced
    )
}

/// Per-statement visitor dispatch (@0x1400de5b0 -> 14 recursive visitors, all carrying
/// panic anchor `ast/src/inline_locals.rs:795:42` on `scratch.take().expect(...)`).
fn visit_statement_for_replace(
    statement: &mut Statement,
    context: &mut ReplaceContext<'_>,
) -> VisitResult {
    match statement {
        // @0x14002c4a0 (Call): value, then arguments
        Statement::Call(call) => {
            let res = visit_rvalue_slot(&mut call.value, context);
            if res != VisitResult::Continue {
                return res;
            }
            visit_rvalue_slice(&mut call.arguments, context)
        }
        // @0x14002bc00 (MethodCall): value, then arguments
        Statement::MethodCall(method_call) => {
            let res = visit_rvalue_slot(&mut method_call.value, context);
            if res != VisitResult::Continue {
                return res;
            }
            visit_rvalue_slice(&mut method_call.arguments, context)
        }
        // @0x1400ee400 (Assign): left LValues, then right RValues
        Statement::Assign(assign) => {
            let res = visit_lvalue_slice(&mut assign.left, context);
            if res != VisitResult::Continue {
                return res;
            }
            visit_rvalue_slice(&mut assign.right, context)
        }
        // @0x140014570 (If): condition
        Statement::If(if_stat) => visit_rvalue_slot(&mut if_stat.condition, context),
        // @0x14002d450 (While): condition
        Statement::While(while_stat) => visit_rvalue_slot(&mut while_stat.condition, context),
        // @0x140037d00 (Repeat): condition
        Statement::Repeat(repeat_stat) => visit_rvalue_slot(&mut repeat_stat.condition, context),
        // @0x140042a90 (NumForInit): counter.0, limit.0, step.0, counter.1, limit.1, step.1
        Statement::NumForInit(init) => {
            for lvalue in [&mut init.counter.0, &mut init.limit.0, &mut init.step.0] {
                let res = visit_lvalue_slot(lvalue, context);
                if res != VisitResult::Continue {
                    return res;
                }
            }
            for rvalue in [&mut init.counter.1, &mut init.limit.1, &mut init.step.1] {
                let res = visit_rvalue_slot(rvalue, context);
                if res != VisitResult::Continue {
                    return res;
                }
            }
            VisitResult::Continue
        }
        // @0x1400435e0 (NumForNext): counter.0, counter.1, step, limit
        Statement::NumForNext(next) => {
            let res = visit_lvalue_slot(&mut next.counter.0, context);
            if res != VisitResult::Continue {
                return res;
            }
            for rvalue in [&mut next.counter.1, &mut next.step, &mut next.limit] {
                let res = visit_rvalue_slot(rvalue, context);
                if res != VisitResult::Continue {
                    return res;
                }
            }
            VisitResult::Continue
        }
        // @0x140043f70 (NumericFor): initial, limit, step
        Statement::NumericFor(for_stat) => {
            for rvalue in [&mut for_stat.initial, &mut for_stat.limit, &mut for_stat.step] {
                let res = visit_rvalue_slot(rvalue, context);
                if res != VisitResult::Continue {
                    return res;
                }
            }
            VisitResult::Continue
        }
        // @0x140044750 (GenericForInit): left LValues, then right RValues
        Statement::GenericForInit(init) => {
            let res = visit_lvalue_slice(&mut init.0.left, context);
            if res != VisitResult::Continue {
                return res;
            }
            visit_rvalue_slice(&mut init.0.right, context)
        }
        // @0x140045c70 (GenericForNext): res_locals, generator, state
        Statement::GenericForNext(next) => {
            let res = visit_lvalue_slice(&mut next.res_locals, context);
            if res != VisitResult::Continue {
                return res;
            }
            let res = visit_rvalue_slot(&mut next.generator, context);
            if res != VisitResult::Continue {
                return res;
            }
            visit_rvalue_slot(&mut next.state, context)
        }
        // @0x140041e70 (GenericFor): right RValues
        Statement::GenericFor(for_stat) => visit_rvalue_slice(&mut for_stat.right, context),
        // @0x1400152a0 (Return): values
        Statement::Return(ret) => visit_rvalue_slice(&mut ret.values, context),
        // @0x140015ec0 (SetList): tail (Option<RValue> @ payload +0x00), then values
        Statement::SetList(set_list) => {
            if let Some(tail) = &mut set_list.tail {
                let res = visit_rvalue_slot(tail, context);
                if res != VisitResult::Continue {
                    return res;
                }
            }
            visit_rvalue_slice(&mut set_list.values, context)
        }
        _ => VisitResult::Continue,
    }
}

/// Common child-visit sequence inlined at every site across the 14 visitors
/// (`@0x14002b9d0` / `@0x1400140b0` / `@0x1400373c0` / `@0x140041c40`).
fn visit_rvalue_slot(slot: &mut RValue, context: &mut ReplaceContext<'_>) -> VisitResult {
    for child in child_rvalues_mut(slot) {
        let res = visit_rvalue_slot(child, context);
        if res != VisitResult::Continue {
            return res;
        }
    }

    if matches!(slot, RValue::Local(local) if local == context.target) {
        if !context.require_first || !context.saw_other {
            // Panic anchor: ast/src/inline_locals.rs:795:42
            let replacement = context
                .scratch
                .take()
                .expect("replacement RValue must be present on first match");
            *slot = replacement;
            return VisitResult::Replaced;
        }
        return VisitResult::Continue;
    }

    context.saw_other = true;
    if context.reject_calls && contains_call(slot) {
        return VisitResult::Abort;
    }
    VisitResult::Continue
}

/// @0x14002cd40: Visits `LValue::Index` children (`left`, then `right`).
fn visit_lvalue_slot(lvalue: &mut LValue, context: &mut ReplaceContext<'_>) -> VisitResult {
    match lvalue {
        LValue::Local(_) | LValue::Global(_) => VisitResult::Continue,
        LValue::Index(index) => {
            let res = visit_rvalue_slot(&mut index.left, context);
            if res != VisitResult::Continue {
                return res;
            }
            visit_rvalue_slot(&mut index.right, context)
        }
    }
}

fn visit_rvalue_slice(values: &mut [RValue], context: &mut ReplaceContext<'_>) -> VisitResult {
    for value in values {
        let res = visit_rvalue_slot(value, context);
        if res != VisitResult::Continue {
            return res;
        }
    }
    VisitResult::Continue
}

fn visit_lvalue_slice(values: &mut [LValue], context: &mut ReplaceContext<'_>) -> VisitResult {
    for value in values {
        let res = visit_lvalue_slot(value, context);
        if res != VisitResult::Continue {
            return res;
        }
    }
    VisitResult::Continue
}
