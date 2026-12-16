//! [OpenPotassium] Reconstructed from B2 Stage-2 (`stage2_Decompiler.exe`)
//! Source SHA-256 : eb9cdc2394b3a807de2edb19d7dc1b8115227e4bc5686a93cd9f712de5b4952f
//! Literal Path   : `restructure\src\loop_recovery.rs` (fork-only module)
//! Compiler       : rustc nightly-x86_64-pc-windows-msvc (`e370b60cf2b0d3e4b55923ec1558c5b5f8970cfb`)
//! Panic Anchors  : lines 75:53, 83:50, 84:9, 93:13 (`0x140172b80`), 130:52 (`0x140171810`),
//!                  208:21, 340:37 (`0x14016ee30`), 400:51 (`0x14016c550`)
//!
//! Pipeline calls in `GraphStructurer::structure` (`0x1400c2bb0` @ `0x1400c42ff..0x1400c4336`):
//!   1. `simplify_gotos` (`0x1401686d0`, pre-pass — source module inferred as `loop_recovery.rs`)
//!   2. `recover` (`0x140173540`)
//!   3. `goto_lowering::lower` (`0x140177740`)
//!   4. `post_pass(&mut block, false)` (`0x140172030`)

use ast::{
    Assign, Binary, BinaryOperation, Block, Break, Call, Continue, GenericForNext, If, LValue,
    Label, Literal, NumForNext, RValue, Statement, Unary, UnaryOperation, While,
};
use parking_lot::Mutex;
use rustc_hash::{FxHashMap, FxHashSet};
use triomphe::Arc;

// ---------------------------------------------------------------------------
// Pre-pass: AST goto simplification (`0x1401686d0`, file attribution inferred)
// ---------------------------------------------------------------------------

/// @0x1401686d0 (2,706 bytes): Fixpoint AST goto simplifier run immediately before
/// `loop_recovery::recover` (`0x1400c42ff`).
///
/// UNCERTAIN: `0x1401686d0` and its helpers carry no `core::panic::Location` records,
/// so placement in `loop_recovery.rs` is inferred from pipeline adjacency and code layout.
pub fn simplify_gotos(mut block: Block) -> Block {
    loop {
        // 1. Build forwarding map from consecutive `Label` runs followed by a `Goto` (@0x140167800).
        let mut forward: FxHashMap<Label, Label> = FxHashMap::default();
        collect_label_forwarding(&block, &mut forward);

        // 2. Transitive closure of `forward` (inlined in @0x1401686d0; insert @0x140194700).
        let mut closure: FxHashMap<Label, Label> = FxHashMap::default();
        for (label, target) in &forward {
            let mut final_target = target;
            let mut visited = FxHashSet::default();
            visited.insert(label);
            while let Some(next) = forward.get(final_target) {
                if !visited.insert(final_target) {
                    break;
                }
                final_target = next;
            }
            closure.insert(label.clone(), final_target.clone());
        }

        // 3. Rewrite every `Goto` through the closure (@0x140166410).
        let goto_changed = rewrite_gotos_through_map(&mut block, &closure);

        // 4. Drop unreachable statements after terminators until the next `Label` (@0x140166c30).
        let dead_changed = remove_unreachable_statements(&mut block);

        // 5. Collect labels referenced by remaining `Goto`s (@0x140168250).
        let mut used_labels: FxHashSet<Label> = FxHashSet::default();
        collect_goto_targets(&block, &mut used_labels);

        // 6. Remove unreferenced `Label` statements (@0x140167d80 -> @0x140155120).
        let labels_changed = remove_unused_labels_tracked(&mut block, &used_labels);

        if !goto_changed && !dead_changed && !labels_changed {
            return block;
        }
    }
}

/// @0x140167800 (845 bytes): For every run `::L1:: ::L2:: ... goto M`, maps each `Li -> M`.
fn collect_label_forwarding(block: &Block, forward: &mut FxHashMap<Label, Label>) {
    for (index, statement) in block.iter().enumerate() {
        if let Statement::Label(label) = statement {
            let mut last = index;
            while last + 1 < block.len() && matches!(block[last + 1], Statement::Label(_)) {
                last += 1;
            }
            if let Some(Statement::Goto(goto)) = block.get(last + 1) {
                forward.insert(label.clone(), goto.0.clone());
            }
        }
        for_each_nested_block(statement, &mut |child| {
            collect_label_forwarding(child, forward);
        });
    }
}

/// @0x140166410 (1,405 bytes): Rewrites every `Goto` whose target is in `closure`.
fn rewrite_gotos_through_map(block: &mut Block, closure: &FxHashMap<Label, Label>) -> bool {
    let mut changed = false;
    for statement in block.iter_mut() {
        if let Statement::Goto(goto) = statement {
            if let Some(target) = closure.get(&goto.0) {
                if goto.0 != *target {
                    goto.0 = target.clone();
                    changed = true;
                }
            }
        }
        for_each_nested_block_mut(statement, &mut |child| {
            changed |= rewrite_gotos_through_map(child, closure);
        });
    }
    changed
}

/// @0x140166c30 (1,779 bytes): Removes dead statements following a terminator
/// (`Goto`, `Return`, `Continue`, `Break`) up to the next `Label`.
fn remove_unreachable_statements(block: &mut Block) -> bool {
    let mut changed = false;
    for statement in block.iter_mut() {
        for_each_nested_block_mut(statement, &mut |child| {
            changed |= remove_unreachable_statements(child);
        });
    }

    let old = std::mem::take(&mut block.0);
    let mut kept = Vec::with_capacity(old.len());
    let mut dropping = false;

    for statement in old {
        if !dropping {
            let terminates = is_terminator(&statement);
            kept.push(statement);
            dropping = terminates;
        } else if matches!(statement, Statement::Label(_)) {
            kept.push(statement);
            dropping = false;
        } else {
            changed = true;
        }
    }

    block.0 = kept;
    changed
}

/// @0x140168250 (668 bytes) / @0x1401724b0: Collects all `Goto` target labels recursively.
fn collect_goto_targets(block: &Block, used: &mut FxHashSet<Label>) {
    for statement in block.iter() {
        if let Statement::Goto(goto) = statement {
            used.insert(goto.0.clone());
        }
        for_each_nested_block(statement, &mut |child| {
            collect_goto_targets(child, used);
        });
    }
}

/// @0x140167d80 (739 bytes) -> @0x140155120: Recursively deletes unreferenced `Label`
/// statements and reports whether any label was removed.
fn remove_unused_labels_tracked(block: &mut Block, used: &FxHashSet<Label>) -> bool {
    let mut changed = false;
    for statement in block.iter_mut() {
        for_each_nested_block_mut(statement, &mut |child| {
            changed |= remove_unused_labels_tracked(child, used);
        });
    }
    let old_len = block.len();
    retain_referenced_labels(block, used);
    changed || block.len() != old_len
}

/// @0x140155120: Flat `Vec::retain` removing `Label` statements absent from `used`.
pub(crate) fn retain_referenced_labels(block: &mut Block, used: &FxHashSet<Label>) {
    block.retain(|statement| match statement {
        Statement::Label(label) => used.contains(label),
        _ => true,
    });
}

// ---------------------------------------------------------------------------
// Core loop recovery (`0x140173540`)
// ---------------------------------------------------------------------------

/// @0x140173540 (411 bytes): Entry point for AST-level goto loop recovery.
///
/// 1. Converts safe `Label ... Goto(label)` regions into `while true` loops (`0x14016ee30`).
/// 2. Rewrites `Goto(exit_label)` inside loops followed by `::exit_label::` to `break` (`0x140171810`).
/// 3. Collects surviving `Goto` labels (`0x1401724b0`) and prunes unused `Label`s (`0x140170c10`).
pub fn recover(block: Block) -> Block {
    let mut block = recover_goto_loops(block); // @0x14016ee30

    rewrite_loop_exits_to_break(&block); // @0x140171810

    let mut used_labels = FxHashSet::default();
    collect_goto_targets(&block, &mut used_labels); // @0x1401724b0

    remove_unused_labels(&mut block, &used_labels); // @0x140170c10 + @0x140155120

    block
}

/// @0x14016ee30 (4,453 bytes; panic anchors `loop_recovery.rs:208:21, 340:37`):
/// Bottom-up recovery of backward-jumping `Label`/`Goto` regions into `While` loops.
fn recover_goto_loops(mut block: Block) -> Block {
    // Pass 1: recover nested blocks first.
    for statement in block.iter_mut() {
        match statement {
            Statement::If(if_stat) => {
                recover_shared_block(&if_stat.then_block);
                recover_shared_block(&if_stat.else_block);
            }
            Statement::While(while_stat) => recover_shared_block(&while_stat.block),
            Statement::Repeat(repeat_stat) => recover_shared_block(&repeat_stat.block),
            Statement::NumericFor(for_stat) => recover_shared_block(&for_stat.block),
            Statement::GenericFor(for_stat) => recover_shared_block(&for_stat.block),
            _ => {}
        }
    }

    // Pass 2: find the first top-level `Label` that has a backward-reaching `Goto`.
    for label_index in 0..block.len() {
        let Statement::Label(label) = &block[label_index] else {
            continue;
        };
        let label = label.clone();

        // Scan backwards for the last statement containing `Goto(label)` (@0x1401712d0).
        let Some(end_index) = (label_index + 1..block.len())
            .rev()
            .find(|&idx| statement_contains_goto_to(&block[idx], &label))
        else {
            continue;
        };

        // Partition into `prefix | label | body | suffix` (panic anchors 208:21 / 340:37).
        let body: Block = block[label_index + 1..=end_index].to_vec().into();
        let suffix: Block = block[end_index + 1..].to_vec().into();
        let body = recover_goto_loops(body);

        let mut prefix = block;
        prefix.truncate(label_index);

        if can_structure_as_loop(&prefix, &body, &suffix, &label) {
            prefix.push(Statement::While(finish_recovered_loop(label, body)));
        } else {
            prefix.push(Statement::Label(label));
            prefix.extend(body.0);
        }

        prefix.extend(recover_goto_loops(suffix).0);
        return prefix;
    }

    block
}

fn recover_shared_block(block: &Arc<Mutex<Block>>) {
    let mut guard = block.lock();
    let recovered = recover_goto_loops(std::mem::take(&mut *guard));
    *guard = recovered;
}

// ---------------------------------------------------------------------------
// Four safety predicates (`0x1401712d0`, `0x14016c010`, `0x140173760`,
// `0x14016b240`, `0x14016b820`)
// ---------------------------------------------------------------------------

/// @0x1401712d0: Returns `true` if `statement` or any nested block contains `Goto(label)`.
fn statement_contains_goto_to(statement: &Statement, label: &Label) -> bool {
    match statement {
        Statement::Goto(goto) => goto.0 == *label,
        Statement::If(if_stat) => {
            shared_block_contains_goto_to(&if_stat.then_block, label)
                || shared_block_contains_goto_to(&if_stat.else_block, label)
        }
        Statement::While(while_stat) => shared_block_contains_goto_to(&while_stat.block, label),
        Statement::Repeat(repeat_stat) => shared_block_contains_goto_to(&repeat_stat.block, label),
        Statement::NumericFor(for_stat) => shared_block_contains_goto_to(&for_stat.block, label),
        Statement::GenericFor(for_stat) => shared_block_contains_goto_to(&for_stat.block, label),
        _ => false,
    }
}

fn shared_block_contains_goto_to(block: &Arc<Mutex<Block>>, label: &Label) -> bool {
    block
        .lock()
        .iter()
        .any(|stmt| statement_contains_goto_to(stmt, label))
}

/// @0x14016c010: Returns `true` if `statement` contains `Goto(label)` inside a nested loop
/// (which would escape that inner loop if rewritten to `continue`).
fn contains_goto_from_nested_loop(statement: &Statement, label: &Label) -> bool {
    match statement {
        Statement::If(if_stat) => {
            if_stat
                .then_block
                .lock()
                .iter()
                .any(|child| contains_goto_from_nested_loop(child, label))
                || if_stat
                    .else_block
                    .lock()
                    .iter()
                    .any(|child| contains_goto_from_nested_loop(child, label))
        }
        Statement::While(while_stat) => shared_block_contains_goto_to(&while_stat.block, label),
        Statement::Repeat(repeat_stat) => shared_block_contains_goto_to(&repeat_stat.block, label),
        Statement::NumericFor(for_stat) => shared_block_contains_goto_to(&for_stat.block, label),
        Statement::GenericFor(for_stat) => shared_block_contains_goto_to(&for_stat.block, label),
        _ => false,
    }
}

/// @0x140173760: Collects all `Label`s defined anywhere in `block`.
fn collect_defined_labels(block: &Block) -> FxHashSet<Label> {
    let mut labels = FxHashSet::default();
    collect_defined_labels_into(block, &mut labels);
    labels
}

fn collect_defined_labels_into(block: &Block, labels: &mut FxHashSet<Label>) {
    for statement in block.iter() {
        if let Statement::Label(label) = statement {
            labels.insert(label.clone());
        }
        for_each_nested_block(statement, &mut |child| {
            collect_defined_labels_into(child, labels);
        });
    }
}

/// @0x14016b240: Returns `true` iff every `Goto` inside `statement` targets a label in `labels`.
fn all_gotos_stay_in(statement: &Statement, labels: &FxHashSet<Label>) -> bool {
    match statement {
        Statement::Goto(goto) => labels.contains(&goto.0),
        Statement::If(if_stat) => {
            shared_block_all_gotos_stay_in(&if_stat.then_block, labels)
                && shared_block_all_gotos_stay_in(&if_stat.else_block, labels)
        }
        Statement::While(while_stat) => shared_block_all_gotos_stay_in(&while_stat.block, labels),
        Statement::Repeat(repeat_stat) => {
            shared_block_all_gotos_stay_in(&repeat_stat.block, labels)
        }
        Statement::NumericFor(for_stat) => shared_block_all_gotos_stay_in(&for_stat.block, labels),
        Statement::GenericFor(for_stat) => shared_block_all_gotos_stay_in(&for_stat.block, labels),
        _ => true,
    }
}

fn shared_block_all_gotos_stay_in(block: &Arc<Mutex<Block>>, labels: &FxHashSet<Label>) -> bool {
    block
        .lock()
        .iter()
        .all(|stmt| all_gotos_stay_in(stmt, labels))
}

/// @0x14016b820: Returns `true` if any `Goto` inside `statement` targets a label in `labels`.
fn any_goto_enters(statement: &Statement, labels: &FxHashSet<Label>) -> bool {
    match statement {
        Statement::Goto(goto) => labels.contains(&goto.0),
        Statement::If(if_stat) => {
            shared_block_any_goto_enters(&if_stat.then_block, labels)
                || shared_block_any_goto_enters(&if_stat.else_block, labels)
        }
        Statement::While(while_stat) => shared_block_any_goto_enters(&while_stat.block, labels),
        Statement::Repeat(repeat_stat) => shared_block_any_goto_enters(&repeat_stat.block, labels),
        Statement::NumericFor(for_stat) => shared_block_any_goto_enters(&for_stat.block, labels),
        Statement::GenericFor(for_stat) => shared_block_any_goto_enters(&for_stat.block, labels),
        _ => false,
    }
}

fn shared_block_any_goto_enters(block: &Arc<Mutex<Block>>, labels: &FxHashSet<Label>) -> bool {
    block
        .lock()
        .iter()
        .any(|stmt| any_goto_enters(stmt, labels))
}

/// Combined four-predicate check proven from `0x14016ee30`:
/// 1. No nested loop in `body` jumps to `label`;
/// 2. Every `Goto` in `body` targets either `label` or a label defined inside `body`;
/// 3. No `Goto` in `prefix` jumps into `body` (or `label`);
/// 4. No `Goto` in `suffix` jumps into `body` (or `label`).
fn can_structure_as_loop(prefix: &Block, body: &Block, suffix: &Block, label: &Label) -> bool {
    if body
        .iter()
        .any(|stmt| contains_goto_from_nested_loop(stmt, label))
    {
        return false;
    }

    let mut inner_labels = collect_defined_labels(body);
    inner_labels.insert(label.clone());

    if !body.iter().all(|stmt| all_gotos_stay_in(stmt, &inner_labels)) {
        return false;
    }
    if prefix.iter().any(|stmt| any_goto_enters(stmt, &inner_labels)) {
        return false;
    }
    if suffix.iter().any(|stmt| any_goto_enters(stmt, &inner_labels)) {
        return false;
    }

    true
}

// ---------------------------------------------------------------------------
// Loop body finishing & `*ForNext` expansion (`0x14016c550`)
// ---------------------------------------------------------------------------

/// @0x14016c550 (6,171 bytes; panic anchor `loop_recovery.rs:400:51` on `res_locals[0]`):
/// Turns a recovered body into `while true do ... end`:
///
/// 1. Pops a trailing `Goto(label)` (implicit back-edge).
/// 2. Rewrites remaining `Goto(label)` in `If` branches to `Continue` (`0x140171080`).
/// 3. If no trailing `Goto(label)` was popped and the body does not end with a terminator
///    (`Goto`/`Return`/`Continue`/`Break`), appends `Break`.
/// 4. If `body[0]` is `GenericForNext` or `NumForNext`, removes `body[0]` and splices its
///    expanded header statements at index 0:
///    - `GenericForNext` (3 statements):
///      `res_locals = generator(state, internal_control)`
///      `if res_locals[0] == nil then break end`
///      `internal_control = res_locals[0]`
///    - `NumForNext` (2 statements):
///      `counter.0 = counter.1 + step`
///      `if <exit condition> then break end`
/// 5. Wraps the body in `While { condition: Literal::Boolean(true), block: body }`.
fn finish_recovered_loop(label: Label, mut body: Block) -> While {
    // 1. Pop implicit closing back-edge `Goto(label)`.
    let popped_backedge = if matches!(body.last(), Some(Statement::Goto(goto)) if goto.0 == label) {
        body.pop();
        true
    } else {
        false
    };

    // 2. Rewrite remaining direct / `If`-nested `Goto(label)` to `Continue` (@0x140171080).
    rewrite_gotos_to_continue(&mut body, &label);

    // 3. Append `Break` if execution could otherwise fall through to the loop header.
    if !popped_backedge && !body.last().is_some_and(is_terminator) {
        body.push(Statement::Break(Break {}));
    }

    // 4. Expand leading `GenericForNext` (tag 0x19) or `NumForNext` (tag 0x16).
    match body.first() {
        Some(Statement::GenericForNext(_)) => {
            let Statement::GenericForNext(next) = body.remove(0) else {
                unreachable!()
            };
            let expanded = expand_generic_for_next_header(next);
            body.splice(0..0, expanded);
        }
        Some(Statement::NumForNext(_)) => {
            let Statement::NumForNext(next) = body.remove(0) else {
                unreachable!()
            };
            let expanded = expand_num_for_next_header(next);
            body.splice(0..0, expanded);
        }
        _ => {}
    }

    // 5. Build canonical `while true do <body> end` (@0x14002e3e0).
    While::new(RValue::Literal(Literal::Boolean(true)), body)
}

/// Verified from `0x14016c550` lines 302..614 (`_fork_anchors/by_va/14016c550.c`):
/// Expands a leading `GenericForNext` into 3 statements:
/// 1. `res_locals = generator(state, internal_control)`
/// 2. `if res_locals[0] == nil then break end`
/// 3. `internal_control = res_locals[0]`
fn expand_generic_for_next_header(next: GenericForNext) -> [Statement; 3] {
    // Panic anchor: loop_recovery.rs:400:51 (`res_locals[0]` bounds check @0x14016c800)
    let first_res_rvalue = next.res_locals[0].clone().into_rvalue();

    let iter_call = Statement::Assign(Assign::new(
        next.res_locals,
        vec![RValue::Call(Call::new(
            next.generator,
            vec![next.state, RValue::Local(next.internal_control.clone())],
        ))],
    ));

    let exit_if = Statement::If(If::new(
        RValue::Binary(Binary::new(
            first_res_rvalue.clone(),
            RValue::Literal(Literal::Nil),
            BinaryOperation::Equal,
        )),
        vec![Statement::Break(Break {})].into(),
        Block::default(),
    ));

    let update_control = Statement::Assign(Assign::new(
        vec![LValue::Local(next.internal_control)],
        vec![first_res_rvalue],
    ));

    [iter_call, exit_if, update_control]
}

/// Verified from `0x14016c550` lines 635..1051 (`_fork_anchors/by_va/14016c550.c`):
/// Expands a leading `NumForNext` into 2 statements:
/// 1. `counter.0 = counter.1 + step`
/// 2. `if <exit condition> then break end`
///    - Literal step: `counter.1 > limit` (if `step >= 0.0`) or `counter.1 < limit` (if `step < 0.0`)
///    - Non-literal step: `not ((step > 0 and counter.1 <= limit) or (step <= 0 and counter.1 >= limit))`
fn expand_num_for_next_header(next: NumForNext) -> [Statement; 2] {
    let increment = Statement::Assign(Assign::new(
        vec![next.counter.0],
        vec![RValue::Binary(Binary::new(
            next.counter.1.clone(),
            next.step.clone(),
            BinaryOperation::Add,
        ))],
    ));

    let exit_condition = if let RValue::Literal(Literal::Number(step_val)) = &next.step {
        // Binary encodes op as `12 - (step < 0.0)`: GreaterThan (12) vs LessThan (11).
        let op = if *step_val < 0.0 {
            BinaryOperation::LessThan
        } else {
            BinaryOperation::GreaterThan
        };
        RValue::Binary(Binary::new(next.counter.1, next.limit, op))
    } else {
        // `not ((step > 0 and counter.1 <= limit) or (step <= 0 and counter.1 >= limit))`
        let step_pos = RValue::Binary(Binary::new(
            next.step.clone(),
            RValue::Literal(Literal::Number(0.0)),
            BinaryOperation::GreaterThan,
        ));
        let asc_bound = RValue::Binary(Binary::new(
            next.counter.1.clone(),
            next.limit.clone(),
            BinaryOperation::LessThanOrEqual,
        ));
        let ascending = RValue::Binary(Binary::new(step_pos, asc_bound, BinaryOperation::And));

        let step_non_pos = RValue::Binary(Binary::new(
            next.step,
            RValue::Literal(Literal::Number(0.0)),
            BinaryOperation::LessThanOrEqual,
        ));
        let desc_bound = RValue::Binary(Binary::new(
            next.counter.1,
            next.limit,
            BinaryOperation::GreaterThanOrEqual,
        ));
        let descending = RValue::Binary(Binary::new(step_non_pos, desc_bound, BinaryOperation::And));

        let in_bounds = RValue::Binary(Binary::new(ascending, descending, BinaryOperation::Or));
        RValue::Unary(Unary::new(in_bounds, UnaryOperation::Not))
    };

    let exit_if = Statement::If(If::new(
        exit_condition,
        vec![Statement::Break(Break {})].into(),
        Block::default(),
    ));

    [increment, exit_if]
}

fn is_terminator(statement: &Statement) -> bool {
    matches!(
        statement,
        Statement::Goto(_) | Statement::Return(_) | Statement::Continue(_) | Statement::Break(_)
    )
}

// ---------------------------------------------------------------------------
// Goto -> Continue / Break rewrites (`0x140171080`, `0x140172930`, `0x140171810`)
// ---------------------------------------------------------------------------

/// @0x140171080: Rewrites every `Goto(label)` at top level or inside `If` branches to `Continue`.
fn rewrite_gotos_to_continue(block: &mut Block, label: &Label) {
    rewrite_matching_gotos(block, label, &Statement::Continue(Continue {}));
}

/// @0x140172930: Rewrites every `Goto(label)` at top level or inside `If` branches to `Break`.
fn rewrite_gotos_to_break(block: &mut Block, label: &Label) {
    rewrite_matching_gotos(block, label, &Statement::Break(Break {}));
}

fn rewrite_matching_gotos(block: &mut Block, label: &Label, replacement: &Statement) {
    for statement in block.iter_mut() {
        match statement {
            Statement::If(if_stat) => {
                rewrite_matching_gotos(&mut if_stat.then_block.lock(), label, replacement);
                rewrite_matching_gotos(&mut if_stat.else_block.lock(), label, replacement);
            }
            Statement::Goto(goto) if goto.0 == *label => {
                *statement = replacement.clone();
            }
            _ => {}
        }
    }
}

/// @0x140171810 (1,188 bytes; panic anchor `loop_recovery.rs:130:52`):
/// For any loop immediately followed by `::label::`, rewrites `Goto(label)` inside the loop
/// body to `Break`.
fn rewrite_loop_exits_to_break(block: &Block) {
    for statement in block.iter() {
        for_each_nested_block(statement, &mut |child| {
            rewrite_loop_exits_to_break(child);
        });
    }

    for index in 0..block.len().saturating_sub(1) {
        let Statement::Label(label) = &block[index + 1] else {
            continue;
        };
        match &block[index] {
            Statement::While(while_stat) => {
                rewrite_gotos_to_break(&mut while_stat.block.lock(), label);
            }
            Statement::Repeat(repeat_stat) => {
                rewrite_gotos_to_break(&mut repeat_stat.block.lock(), label);
            }
            Statement::NumericFor(for_stat) => {
                rewrite_gotos_to_break(&mut for_stat.block.lock(), label);
            }
            Statement::GenericFor(for_stat) => {
                rewrite_gotos_to_break(&mut for_stat.block.lock(), label);
            }
            _ => {}
        }
    }
}

/// @0x140170c10 -> @0x140155120: Recursively removes unreferenced `Label` statements.
fn remove_unused_labels(block: &mut Block, used: &FxHashSet<Label>) {
    for statement in block.iter_mut() {
        for_each_nested_block_mut(statement, &mut |child| {
            remove_unused_labels(child, used);
        });
    }
    retain_referenced_labels(block, used);
}

// ---------------------------------------------------------------------------
// Post-pass: loop fusion with trailing `continue` (`0x140172030` + `0x140172b80`)
// ---------------------------------------------------------------------------

/// @0x140172030: Post-lowering normalization called at `0x1400c4336` with `inside_loop = false`.
///
/// Recurses through all nested blocks (`If` preserves `inside_loop`; loops pass `true`),
/// and whenever `!inside_loop`, repeatedly fuses `while C do B end; S1..Sk; continue`
/// into `while true do if C then B else S1..Sk end end`.
pub fn post_pass(block: &mut Block, inside_loop: bool) {
    for statement in block.iter_mut() {
        match statement {
            Statement::If(if_stat) => {
                post_pass(&mut if_stat.then_block.lock(), inside_loop);
                post_pass(&mut if_stat.else_block.lock(), inside_loop);
            }
            Statement::While(while_stat) => post_pass(&mut while_stat.block.lock(), true),
            Statement::Repeat(repeat_stat) => post_pass(&mut repeat_stat.block.lock(), true),
            Statement::NumericFor(for_stat) => post_pass(&mut for_stat.block.lock(), true),
            Statement::GenericFor(for_stat) => post_pass(&mut for_stat.block.lock(), true),
            _ => {}
        }
    }

    if !inside_loop {
        while fuse_while_with_continue(block) {}
    }
}

/// @0x14016be00: Returns `true` if `statement` is a `Goto`, or an `If` containing one.
fn contains_direct_goto(statement: &Statement) -> bool {
    match statement {
        Statement::Goto(_) => true,
        Statement::If(if_stat) => {
            if_stat.then_block.lock().iter().any(contains_direct_goto)
                || if_stat.else_block.lock().iter().any(contains_direct_goto)
        }
        _ => false,
    }
}

/// @0x140172b80 (1,726 bytes; panic anchors `loop_recovery.rs:75:53, 83:50, 84:9, 93:13`):
/// Performs one `while C do B end; S1..Sk; continue` -> `while true do if C then B else S1..Sk end end`
/// fusion step.
fn fuse_while_with_continue(block: &mut Block) -> bool {
    let Some(continue_index) = block
        .iter()
        .position(|stmt| matches!(stmt, Statement::Continue(_)))
    else {
        return false;
    };

    let Some(while_index) = block[..continue_index]
        .iter()
        .rposition(|stmt| matches!(stmt, Statement::While(_)))
    else {
        return false;
    };

    let Statement::While(old_while) = &block[while_index] else {
        unreachable!()
    };

    if old_while.block.lock().iter().any(contains_direct_goto) {
        return false;
    }

    let condition = old_while.condition.clone();
    let then_body = std::mem::take(&mut *old_while.block.lock());

    // Extract statements between `while_index` and `continue_index` (panic anchors 83:50, 84:9, 93:13).
    let else_body: Block = block[while_index + 1..continue_index].to_vec().into();

    let fused_if = Statement::If(If::new(condition, then_body, else_body));
    let fused_while = Statement::While(While::new(
        RValue::Literal(Literal::Boolean(true)),
        vec![fused_if].into(),
    ));

    // Replace `block[while_index..=continue_index]` with the single fused `While`.
    block.splice(while_index..=continue_index, std::iter::once(fused_while));
    true
}

// ---------------------------------------------------------------------------
// Shared nested-block walkers
// ---------------------------------------------------------------------------

fn for_each_nested_block(statement: &Statement, f: &mut impl FnMut(&Block)) {
    match statement {
        Statement::If(if_stat) => {
            f(&if_stat.then_block.lock());
            f(&if_stat.else_block.lock());
        }
        Statement::While(while_stat) => f(&while_stat.block.lock()),
        Statement::Repeat(repeat_stat) => f(&repeat_stat.block.lock()),
        Statement::NumericFor(for_stat) => f(&for_stat.block.lock()),
        Statement::GenericFor(for_stat) => f(&for_stat.block.lock()),
        _ => {}
    }
}

fn for_each_nested_block_mut(statement: &mut Statement, f: &mut impl FnMut(&mut Block)) {
    match statement {
        Statement::If(if_stat) => {
            f(&mut if_stat.then_block.lock());
            f(&mut if_stat.else_block.lock());
        }
        Statement::While(while_stat) => f(&mut while_stat.block.lock()),
        Statement::Repeat(repeat_stat) => f(&mut repeat_stat.block.lock()),
        Statement::NumericFor(for_stat) => f(&mut for_stat.block.lock()),
        Statement::GenericFor(for_stat) => f(&mut for_stat.block.lock()),
        _ => {}
    }
}
