//! [OpenPotassium] Reconstructed from B2 Stage-2 (`stage2_Decompiler.exe`)
//! Source SHA-256 : eb9cdc2394b3a807de2edb19d7dc1b8115227e4bc5686a93cd9f712de5b4952f
//! Literal Path   : `restructure\src\goto_lowering.rs` (fork-only module)
//! Compiler       : rustc nightly-x86_64-pc-windows-msvc (`e370b60cf2b0d3e4b55923ec1558c5b5f8970cfb`)
//! Panic Anchors  : lines 345:66 (`0x14018cf10`), 489:34 (`0x14019a630`),
//!                  525:38, 536:22, 838:45, 841:42, 1172:54 (`0x140180fc0`),
//!                  640:39 (`0x14017d870`),
//!                  746:25, 748:39, 750:38, 750:62, 756:15 (`0x140177740`),
//!                  1166:59 (`0x14018cb40`)

use ast::{
    Assign, Binary, BinaryOperation, Block, Break, Call, Continue, GenericForNext, Global, Goto,
    If, LValue, Label, Literal, LocalRw, RValue, RcLocal, SideEffects, Statement, While,
};
use parking_lot::Mutex;
use rustc_hash::{FxHashMap, FxHashSet};
use triomphe::Arc;

use crate::loop_recovery::retain_referenced_labels;

/// @0x140177740 (4,942 bytes; panic anchors `goto_lowering.rs:746,748,750,756`):
/// Module entry point, called from `GraphStructurer::structure` (`0x1400c4327`) between
/// `loop_recovery::recover` and `loop_recovery::post_pass`.
///
/// Pipeline:
/// 1. Iteratively analyze label facts (`0x14017d870`) and fold one resolvable `Goto`
///    (`0x140189e10`) by splicing its target label's label-stripped successors in place.
/// 2. Collect surviving `Goto` targets (`0x1401881a0`) and remove unused `Label`s (`0x14018c710`).
/// 3. Seed `LabelGenerator` (`0x14018aac0` + `0x140193e60`) with remaining label names.
/// 4. Lower structured control-flow (`If`/`While`/`Repeat`/`NumericFor`/`GenericFor`) to
///    `Label`/`Goto` form (`0x14017ecd0` -> `0x14018cf10`).
/// 5. Walk bottom-up (`0x140177150`) and dispatch every block that still contains a `Label`
///    through the state-machine worker (`0x140180fc0`).
/// 6. Clean up surviving `NumForInit`/`NumForNext`/`GenericForNext` scaffolding (`0x14018af40`).
pub fn lower(mut block: Block) -> Block {
    // 1/2. Fixpoint goto-folding pass.
    loop {
        let mut facts = FxHashMap::default();
        let mut blocks = FxHashMap::default();
        collect_label_facts(
            &block,
            0,
            Continuation::Outside,
            Scope::Top,
            &mut facts,
            &mut blocks,
        );
        if facts.is_empty() {
            break;
        }
        let Some(site) = resolve_foldable_goto(
            &block,
            0,
            Continuation::Outside,
            Scope::Top,
            &facts,
        ) else {
            break;
        };
        fold_goto_site(&mut block, &site, &facts, &blocks);
    }

    // 3. Dead-label cleanup (@0x1401881a0 + @0x14018c710 -> @0x140155120).
    let mut referenced = FxHashSet::default();
    collect_goto_labels(&block, &mut referenced);
    remove_unused_labels(&mut block, &referenced);

    // 4. Seed fresh-label generator (@0x14018aac0 + @0x140193e60).
    let mut generator = LabelGenerator::from_block(&block);

    // 5. Lower structured loops/ifs to flat Label/Goto form (@0x14017ecd0 -> @0x14018cf10).
    let block = lower_control_flow_to_gotos(block, &mut generator);

    // 6. Convert every block containing a `Label` into a `while true` state machine
    //    (@0x140177150 -> @0x140180fc0).
    let mut block = walk_and_lower_blocks(block);

    // 7. Fork-specific for-scaffolding cleanup (@0x14018af40).
    // UNCERTAIN: `0x14018af40` has no panic Location anchor, so whether it originally lived
    // in `goto_lowering.rs` or replaced `ast/src/cleanup_for_statements.rs` is medium confidence.
    cleanup_for_scaffolding(&mut block);

    block
}

// ---------------------------------------------------------------------------
// Label-use analysis, resolution & folding (`0x14017d870`, `0x140189e10`, `0x14017ace0`)
// ---------------------------------------------------------------------------

/// Unique block identity matching the binary's `Arc<Mutex<Block>>` lock-word address
/// (`0` for the top-level function body).
type BlockId = usize;

fn block_id(block: &Arc<Mutex<Block>>) -> BlockId {
    Arc::as_ptr(block) as usize
}

/// Incoming continuation of a frame (3 machine words in `LabelFact +0x10..+0x28`).
#[derive(Clone, Copy, PartialEq, Eq)]
enum Continuation {
    Outside,
    NestedBlock(BlockId),
    Next(BlockId, usize),
}

/// Nearest enclosing non-`If` scope (`LabelFact +0x00..+0x10`).
#[derive(Clone, Copy, PartialEq, Eq)]
enum Scope {
    Top,
    Nested(BlockId),
}

/// 0x40-byte record stored in the `Label -> LabelFact` map (@0x140194f50).
#[derive(Clone)]
struct LabelFact {
    scope: Scope,
    continuation: Continuation,
    block: BlockId,
    index: usize,
    prev_is_return: bool,
    has_goto_after: bool,
    terminated: bool,
}

struct ResolvedGoto {
    block: BlockId,
    index: usize,
    label: Label,
}

/// @0x14017d870 (1,458 bytes; panic anchor `goto_lowering.rs:640:39`):
/// Collects a `LabelFact` for every `Label` and registers all nested `Arc<Mutex<Block>>` handles.
fn collect_label_facts(
    statements: &[Statement],
    block: BlockId,
    continuation: Continuation,
    scope: Scope,
    facts: &mut FxHashMap<Label, LabelFact>,
    blocks: &mut FxHashMap<BlockId, Arc<Mutex<Block>>>,
) {
    for (index, statement) in statements.iter().enumerate() {
        match statement {
            Statement::If(if_stat) => {
                let after = successor(statements, index, block, continuation);
                for branch in [&if_stat.then_block, &if_stat.else_block] {
                    let id = block_id(branch);
                    blocks.insert(id, branch.clone()); // @0x140195b60
                    let guard = branch.lock();
                    collect_label_facts(&guard, id, after, scope, facts, blocks);
                }
            }
            Statement::Label(label) => {
                // Panic anchor: goto_lowering.rs:640:39
                let rest = &statements[index + 1..];
                let prev_is_return =
                    index > 0 && matches!(statements[index - 1], Statement::Return(_));
                let has_goto_after = contains_goto(rest); // @0x1401768f0
                let terminated = rest.iter().any(contains_break_or_continue); // @0x14018cd00
                facts.insert(
                    label.clone(),
                    LabelFact {
                        scope,
                        continuation,
                        block,
                        index,
                        prev_is_return,
                        has_goto_after,
                        terminated,
                    },
                );
            }
            _ => {
                for child in nested_blocks(statement) {
                    let id = block_id(&child);
                    blocks.insert(id, child.clone());
                    let guard = child.lock();
                    collect_label_facts(
                        &guard,
                        id,
                        Continuation::NestedBlock(id),
                        Scope::Nested(id),
                        facts,
                        blocks,
                    );
                }
            }
        }
    }
}

fn successor(
    statements: &[Statement],
    index: usize,
    block: BlockId,
    incoming: Continuation,
) -> Continuation {
    if index + 1 < statements.len() {
        Continuation::Next(block, index + 1)
    } else {
        incoming
    }
}

/// @0x14017a330: Collects all `Arc<Mutex<Block>>` handles directly owned by `statement`.
fn nested_blocks(statement: &Statement) -> Vec<Arc<Mutex<Block>>> {
    match statement {
        Statement::If(if_stat) => vec![if_stat.then_block.clone(), if_stat.else_block.clone()],
        Statement::While(while_stat) => vec![while_stat.block.clone()],
        Statement::Repeat(repeat_stat) => vec![repeat_stat.block.clone()],
        Statement::NumericFor(for_stat) => vec![for_stat.block.clone()],
        Statement::GenericFor(for_stat) => vec![for_stat.block.clone()],
        _ => Vec::new(),
    }
}

/// @0x1401768f0: Returns `true` if `statements` contains any `Goto` recursively.
fn contains_goto(statements: &[Statement]) -> bool {
    statements.iter().any(|statement| match statement {
        Statement::Goto(_) => true,
        Statement::If(if_stat) => {
            contains_goto(&if_stat.then_block.lock()) || contains_goto(&if_stat.else_block.lock())
        }
        Statement::While(while_stat) => contains_goto(&while_stat.block.lock()),
        Statement::Repeat(repeat_stat) => contains_goto(&repeat_stat.block.lock()),
        Statement::NumericFor(for_stat) => contains_goto(&for_stat.block.lock()),
        Statement::GenericFor(for_stat) => contains_goto(&for_stat.block.lock()),
        _ => false,
    })
}

/// @0x14018cd00: Returns `true` if `statement` is `Continue`/`Break` or an `If` containing one.
fn contains_break_or_continue(statement: &Statement) -> bool {
    match statement {
        Statement::Continue(_) | Statement::Break(_) => true,
        Statement::If(if_stat) => {
            if_stat
                .then_block
                .lock()
                .iter()
                .any(contains_break_or_continue)
                || if_stat
                    .else_block
                    .lock()
                    .iter()
                    .any(contains_break_or_continue)
        }
        _ => false,
    }
}

/// @0x140189e10: Finds the first `Goto` eligible to be folded with its target label's tail.
fn resolve_foldable_goto(
    statements: &[Statement],
    block: BlockId,
    continuation: Continuation,
    scope: Scope,
    facts: &FxHashMap<Label, LabelFact>,
) -> Option<ResolvedGoto> {
    for (index, statement) in statements.iter().enumerate() {
        let after = successor(statements, index, block, continuation);
        match statement {
            Statement::If(if_stat) => {
                for branch in [&if_stat.then_block, &if_stat.else_block] {
                    let guard = branch.lock();
                    if let Some(site) =
                        resolve_foldable_goto(&guard, block_id(branch), after, scope, facts)
                    {
                        return Some(site);
                    }
                }
            }
            Statement::Goto(goto) => {
                if let Some(fact) = facts.get(&goto.0) {
                    let same_continuation = fact.prev_is_return || fact.continuation == after;
                    let same_scope = !fact.terminated || fact.scope == scope;
                    if !fact.has_goto_after && same_continuation && same_scope {
                        return Some(ResolvedGoto {
                            block,
                            index,
                            label: goto.0.clone(),
                        });
                    }
                }
            }
            _ => {
                for child in nested_blocks(statement) {
                    let id = block_id(&child);
                    let guard = child.lock();
                    if let Some(site) = resolve_foldable_goto(
                        &guard,
                        id,
                        Continuation::NestedBlock(id),
                        Scope::Nested(id),
                        facts,
                    ) {
                        return Some(site);
                    }
                }
            }
        }
    }
    None
}

/// Entry fold inside `0x140177740` (panic anchors `goto_lowering.rs:746,748,750,756`):
/// Clones statements after the target label, strips all `Label` statements from the clone
/// (`0x14017ace0`), and splices them over the single `Goto` statement.
fn fold_goto_site(
    root: &mut Block,
    site: &ResolvedGoto,
    facts: &FxHashMap<Label, LabelFact>,
    blocks: &FxHashMap<BlockId, Arc<Mutex<Block>>>,
) {
    // Panic anchor 746:25 (`facts[&site.label]`)
    let target = &facts[&site.label];

    let mut successors = if target.block == 0 {
        // Panic anchor 748:39
        root[target.index + 1..].to_vec()
    } else {
        // Panic anchors 750:38, 750:62
        let target_guard = blocks[&target.block].lock();
        target_guard[target.index + 1..].to_vec()
    };

    // Strip all `Label` statements from the cloned region (@0x14017ace0).
    successors.retain(|stmt| !matches!(stmt, Statement::Label(_)));
    for stmt in &mut successors {
        strip_labels_in_nested_blocks(stmt);
    }

    if site.block == 0 {
        root.splice(site.index..site.index + 1, successors);
    } else {
        // Panic anchor 756:15
        blocks[&site.block]
            .lock()
            .splice(site.index..site.index + 1, successors);
    }
}

/// @0x14017ace0: Recursively strips every `Label` statement from `block` and its children.
fn strip_all_labels(block: &mut Block) {
    block.retain(|stmt| !matches!(stmt, Statement::Label(_)));
    for stmt in block.iter_mut() {
        strip_labels_in_nested_blocks(stmt);
    }
}

fn strip_labels_in_nested_blocks(statement: &mut Statement) {
    for child in nested_blocks(statement) {
        strip_all_labels(&mut child.lock());
    }
}

// ---------------------------------------------------------------------------
// Dead-label cleanup & fresh-label generator
// (`0x1401881a0`, `0x14018c710`, `0x14018aac0`, `0x140176e10`)
// ---------------------------------------------------------------------------

/// @0x1401881a0: Collects all `Goto` targets recursively.
fn collect_goto_labels(block: &Block, out: &mut FxHashSet<Label>) {
    for statement in block.iter() {
        if let Statement::Goto(goto) = statement {
            out.insert(goto.0.clone());
        }
        for child in nested_blocks(statement) {
            collect_goto_labels(&child.lock(), out);
        }
    }
}

/// @0x14018c710 -> @0x140155120: Removes unreferenced `Label` statements recursively.
fn remove_unused_labels(block: &mut Block, referenced: &FxHashSet<Label>) {
    retain_referenced_labels(block, referenced);
    for statement in block.iter_mut() {
        for child in nested_blocks(statement) {
            remove_unused_labels(&mut child.lock(), referenced);
        }
    }
}

/// @0x14018aac0: Collects all existing `Label` names recursively to prevent collisions.
fn collect_label_names(block: &Block, out: &mut FxHashSet<String>) {
    for statement in block.iter() {
        if let Statement::Label(Label(name)) = statement {
            out.insert(name.clone());
        }
        for child in nested_blocks(statement) {
            collect_label_names(&child.lock(), out);
        }
    }
}

/// Collision-free `flat{N}` label generator (`0x140176e10`, descriptor `04 "flat" c0 00` @0x1402161b0).
#[derive(Default)]
struct LabelGenerator {
    used: FxHashSet<String>,
    counter: u64,
}

impl LabelGenerator {
    /// @0x14018aac0 + @0x140193e60: Seeds collision set from all labels still in `block`.
    fn from_block(block: &Block) -> Self {
        let mut used = FxHashSet::default();
        collect_label_names(block, &mut used);
        Self { used, counter: 0 }
    }

    /// @0x140176e10: Emits `flat0`, `flat1`, ..., retrying on collision (`0x1400eae10`).
    fn fresh_label(&mut self) -> Label {
        loop {
            let candidate = format!("flat{}", self.counter);
            self.counter += 1;
            if !self.used.contains(&candidate) {
                return Label(candidate);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Structured control-flow -> Label/Goto lowering (`0x14017ecd0` + `0x14018cf10`)
// ---------------------------------------------------------------------------

/// @0x14017ecd0: Bottom-up driver lowering structured statements to flat `Label`/`Goto` form.
fn lower_control_flow_to_gotos(block: Block, generator: &mut LabelGenerator) -> Block {
    let mut out = Block::default();
    for statement in block.0 {
        for child in nested_blocks(&statement) {
            let mut guard = child.lock();
            let lowered = lower_control_flow_to_gotos(std::mem::take(&mut *guard), generator);
            *guard = lowered;
        }
        out.extend(lower_single_statement(statement, generator).0);
    }
    out
}

/// @0x14018cf10 (11,163 bytes; panic anchor `goto_lowering.rs:345:66`):
/// Lowers `If`, `While`, `Repeat`, `NumericFor`, and `GenericFor` into `Label`/`Goto` sequences.
fn lower_single_statement(statement: Statement, generator: &mut LabelGenerator) -> Block {
    match statement {
        Statement::If(if_stat) => lower_if(if_stat, generator),
        Statement::While(while_stat) => lower_while(while_stat, generator),
        Statement::Repeat(repeat_stat) => lower_repeat(repeat_stat, generator),
        Statement::NumericFor(for_stat) => lower_numeric_for(for_stat, generator),
        Statement::GenericFor(for_stat) => lower_generic_for(for_stat, generator),
        other => vec![other].into(),
    }
}

/// `If` arm (@0x14018cf6f): `else_label` then `end_label`.
fn lower_if(if_stat: If, generator: &mut LabelGenerator) -> Block {
    let else_label = generator.fresh_label();
    let end_label = generator.fresh_label();

    let then_body = std::mem::take(&mut *if_stat.then_block.lock());
    let else_body = std::mem::take(&mut *if_stat.else_block.lock());

    let mut out = Block::default();
    out.push(make_if_goto(if_stat.condition, else_label.clone()));
    out.extend(then_body.0);
    out.push(Statement::Goto(Goto::new(end_label.clone())));
    out.push(Statement::Label(else_label));
    out.extend(else_body.0);
    out.push(Statement::Label(end_label));
    out
}

/// `While` arm (@0x14018d8ab): `head`, `exit`, plus `body` unless condition is literal `true`.
fn lower_while(while_stat: While, generator: &mut LabelGenerator) -> Block {
    let head = generator.fresh_label();
    let exit = generator.fresh_label();

    let mut body = std::mem::take(&mut *while_stat.block.lock());
    replace_break_and_continue(&mut body, &exit, &head); // @0x14018a770

    let is_literal_true = matches!(while_stat.condition, RValue::Literal(Literal::Boolean(true)));

    let mut out = Block::default();
    out.push(Statement::Label(head.clone()));
    if !is_literal_true {
        let body_label = generator.fresh_label();
        out.push(make_if_goto(while_stat.condition, body_label.clone()));
        out.push(Statement::Goto(Goto::new(exit.clone())));
        out.push(Statement::Label(body_label));
    }
    out.extend(body.0);
    out.push(Statement::Goto(Goto::new(head)));
    out.push(Statement::Label(exit));
    out
}

/// `Repeat` arm (@0x14018d454): `head`, `cond`, `exit`.
fn lower_repeat(repeat_stat: ast::Repeat, generator: &mut LabelGenerator) -> Block {
    let head = generator.fresh_label();
    let cond = generator.fresh_label();
    let exit = generator.fresh_label();

    let mut body = std::mem::take(&mut *repeat_stat.block.lock());
    replace_break_and_continue(&mut body, &exit, &cond); // @0x14018a770

    let mut out = Block::default();
    out.push(Statement::Label(head.clone()));
    out.extend(body.0);
    out.push(Statement::Label(cond));
    out.push(make_if_goto(repeat_stat.condition, exit.clone()));
    out.push(Statement::Goto(Goto::new(head)));
    out.push(Statement::Label(exit));
    out
}

/// `NumericFor` arm (@0x14018da4b): `head`, `body`, `continue`, `exit`.
fn lower_numeric_for(for_stat: ast::NumericFor, generator: &mut LabelGenerator) -> Block {
    let head = generator.fresh_label();
    let body_label = generator.fresh_label();
    let continue_label = generator.fresh_label();
    let exit = generator.fresh_label();

    let mut body = std::mem::take(&mut *for_stat.block.lock());
    replace_break_and_continue(&mut body, &exit, &continue_label); // @0x14018a770

    let mut out = Block::default();
    let induction_var = RcLocal::default();
    out.push(make_assign_local(induction_var.clone(), for_stat.initial));

    let limit = materialize_rvalue(for_stat.limit, &mut out); // @0x140176f40
    let step = materialize_rvalue(for_stat.step, &mut out); // @0x140176f40

    out.push(Statement::Label(head.clone()));
    let bound_test = make_numeric_for_condition(
        RValue::Local(induction_var.clone()),
        limit,
        step.clone(),
    ); // @0x14017a4d0
    out.push(make_if_goto(bound_test, body_label.clone()));
    out.push(Statement::Goto(Goto::new(exit.clone())));

    out.push(Statement::Label(body_label));
    out.push(make_assign_local(
        for_stat.counter,
        RValue::Local(induction_var.clone()),
    ));
    out.extend(body.0);

    out.push(Statement::Label(continue_label));
    out.push(make_assign_local(
        induction_var.clone(),
        RValue::Binary(Binary::new(
            RValue::Local(induction_var),
            step,
            BinaryOperation::Add,
        )),
    ));
    out.push(Statement::Goto(Goto::new(head)));
    out.push(Statement::Label(exit));
    out
}

/// `GenericFor` arm (@0x14018e559; panic anchor `goto_lowering.rs:345:66` on `res_locals[0]`):
/// `head`, `body`, `exit`.
fn lower_generic_for(for_stat: ast::GenericFor, generator: &mut LabelGenerator) -> Block {
    let gen_local = RcLocal::default();
    let state_local = RcLocal::default();
    let control_local = RcLocal::default();

    let head = generator.fresh_label();
    let body_label = generator.fresh_label();
    let exit = generator.fresh_label();

    let mut body = std::mem::take(&mut *for_stat.block.lock());
    replace_break_and_continue(&mut body, &exit, &head); // @0x14018a770

    let mut out = Block::default();
    out.push(Statement::Assign(Assign::new(
        vec![
            LValue::Local(gen_local.clone()),
            LValue::Local(state_local.clone()),
            LValue::Local(control_local.clone()),
        ],
        for_stat.right,
    )));

    out.push(Statement::Label(head.clone()));
    let left: Vec<LValue> = for_stat
        .res_locals
        .iter()
        .cloned()
        .map(LValue::Local)
        .collect();
    out.push(make_generic_for_iteration(
        left,
        RValue::Local(gen_local),
        RValue::Local(state_local),
        RValue::Local(control_local.clone()),
    )); // @0x14017dfb0

    // Panic anchor: goto_lowering.rs:345:66
    let first_result = RValue::Local(for_stat.res_locals[0].clone());
    let not_nil = RValue::Binary(Binary::new(
        first_result.clone(),
        RValue::Literal(Literal::Nil),
        BinaryOperation::NotEqual,
    ));
    out.push(make_if_goto(not_nil, body_label.clone()));
    out.push(Statement::Goto(Goto::new(exit.clone())));

    out.push(Statement::Label(body_label));
    out.push(make_assign_local(control_local, first_result));
    out.extend(body.0);
    out.push(Statement::Goto(Goto::new(head)));
    out.push(Statement::Label(exit));
    out
}

/// @0x14018a770: Rewrites `Continue` -> `Goto(continue_label)` and `Break` -> `Goto(break_label)`
/// within top-level statements and `If` branches only (nested loops are untouched).
fn replace_break_and_continue(body: &mut Block, break_label: &Label, continue_label: &Label) {
    for statement in body.iter_mut() {
        match statement {
            Statement::If(if_stat) => {
                replace_break_and_continue(&mut if_stat.then_block.lock(), break_label, continue_label);
                replace_break_and_continue(&mut if_stat.else_block.lock(), break_label, continue_label);
            }
            Statement::Continue(_) => {
                *statement = Statement::Goto(Goto::new(continue_label.clone()));
            }
            Statement::Break(_) => {
                *statement = Statement::Goto(Goto::new(break_label.clone()));
            }
            _ => {}
        }
    }
}

// ---------------------------------------------------------------------------
// Recursive walker & `while true` state-machine worker (`0x140177150` + `0x140180fc0`)
// ---------------------------------------------------------------------------

/// @0x140177150: Recursively lowers nested blocks first, then runs `lower_labeled_block`
/// on any block that still contains a `Label`.
fn walk_and_lower_blocks(mut block: Block) -> Block {
    for statement in block.iter_mut() {
        for child in nested_blocks(statement) {
            let mut guard = child.lock();
            let lowered = walk_and_lower_blocks(std::mem::take(&mut *guard));
            *guard = lowered;
        }
    }

    if block.iter().any(|stmt| matches!(stmt, Statement::Label(_))) {
        lower_labeled_block(&block)
    } else {
        block
    }
}

struct BasicBlock {
    statements: Vec<Statement>,
    index: usize,
}

#[derive(Default)]
struct ExitFlags {
    saw_break: bool,
    saw_continue: bool,
}

/// @0x140180fc0 (10,060 bytes; panic anchors `goto_lowering.rs:525,536,838,841,1172`):
/// Partitions a flat labeled statement list into basic blocks and lowers it into a
/// `while true` dispatcher state machine:
///
/// ```lua
/// local <cross-block locals>
/// counter = 0
/// while true do
///     if counter == N-1 then ... end
///     ...
///     if counter == 0 then ... end
/// end
/// if counter == -2 then break end
/// if counter == -3 then continue end
/// ```
fn lower_labeled_block(input: &[Statement]) -> Block {
    // Phase 1: partition statements at `Label` boundaries.
    let mut blocks: Vec<BasicBlock> = Vec::new();
    let mut label_to_block: FxHashMap<Label, usize> = FxHashMap::default();

    for statement in input {
        match statement {
            Statement::Label(label) => {
                if blocks.is_empty() || !blocks.last().unwrap().statements.is_empty() {
                    let index = blocks.len();
                    blocks.push(BasicBlock {
                        statements: Vec::new(),
                        index,
                    });
                }
                label_to_block.insert(label.clone(), blocks.len() - 1); // @0x140195780
            }
            _ => {
                if blocks.is_empty() {
                    blocks.push(BasicBlock {
                        statements: Vec::new(),
                        index: 0,
                    });
                }
                blocks.last_mut().unwrap().statements.push(statement.clone());
            }
        }
    }

    // Phase 2: forward cross-block local statistics (`0x140181500` + `0x140186e10`)
    // and hoist filter (`0x140197d40` + `0x14019a630`).
    let (block_counts, active_locals, candidates) = collect_cross_block_local_stats(&blocks);
    let hoisted_locals = filter_hoisted_locals(candidates, &block_counts, &active_locals);

    // Phase 3: rewrite blocks in reverse order (last block first) into `if counter == idx` arms.
    let counter = RcLocal::default();
    let mut exit_flags = ExitFlags::default();
    let mut dispatcher_body = Block::default();

    for block in blocks.iter().rev() {
        let mut arm = Block::default();
        arm.push(make_assign_number(counter.clone(), -1.0)); // @0x14017a1f0

        rewrite_control_flow(
            &mut arm,
            &block.statements,
            &label_to_block,
            &counter,
            0,
            &mut exit_flags,
        ); // @0x14017b2a0

        let mut fallthrough = Block::default();
        if !ends_with_terminator(&arm) {
            let has_next_block = block.index + 1 < blocks.len();
            emit_fallthrough_terminator(
                &mut fallthrough,
                &counter,
                has_next_block,
                (block.index + 1) as f64,
            ); // @0x140186400
        }

        if !expand_for_next_tail(&mut arm, &fallthrough) {
            arm.extend(fallthrough.0);
        }

        dispatcher_body.push(make_if_counter_equals(
            counter.clone(),
            block.index as f64,
            arm,
        ));
    }

    // Phase 4 + 5: prepend hoisted local declaration, `counter = 0`, `while true`,
    // and optional `-2`/`-3` sentinel propagation guards.
    let mut out = Block::default();
    if !hoisted_locals.is_empty() {
        out.push(make_local_declaration(hoisted_locals)); // @0x14015bdd0
    }
    out.push(make_assign_number(counter.clone(), 0.0));
    out.push(Statement::While(While::new(
        RValue::Literal(Literal::Boolean(true)),
        dispatcher_body,
    )));
    if exit_flags.saw_break {
        out.push(make_if_counter_equals(
            counter.clone(),
            -2.0,
            vec![Statement::Break(Break {})].into(),
        ));
    }
    if exit_flags.saw_continue {
        out.push(make_if_counter_equals(
            counter,
            -3.0,
            vec![Statement::Continue(Continue {})].into(),
        ));
    }
    out
}

/// @0x14017b2a0 (5,196 bytes): Recursive control-flow rewriter for one state-machine block arm.
/// `loop_depth == 0` at the top level of the arm; `> 0` inside nested loops (`0x140186580`).
fn rewrite_control_flow(
    out: &mut Block,
    statements: &[Statement],
    label_map: &FxHashMap<Label, usize>,
    counter: &RcLocal,
    loop_depth: u8,
    exit_flags: &mut ExitFlags,
) -> bool {
    let mut jumped_to_dispatcher = false;

    for statement in statements {
        match statement {
            Statement::If(if_stat) => {
                let cloned = If {
                    condition: if_stat.condition.clone(),
                    then_block: ast::clone_shared_block(&if_stat.then_block),
                    else_block: ast::clone_shared_block(&if_stat.else_block),
                };
                let then_jumped = rewrite_shared_block(
                    &cloned.then_block,
                    label_map,
                    counter,
                    loop_depth,
                    exit_flags,
                );
                let else_jumped = rewrite_shared_block(
                    &cloned.else_block,
                    label_map,
                    counter,
                    loop_depth,
                    exit_flags,
                );
                out.push(Statement::If(cloned));
                jumped_to_dispatcher |= then_jumped || else_jumped;
            }
            Statement::Goto(goto) => {
                if let Some(&target_index) = label_map.get(&goto.0) {
                    out.push(make_assign_number(counter.clone(), target_index as f64));
                    out.push(if loop_depth == 0 {
                        Statement::Continue(Continue {})
                    } else {
                        Statement::Break(Break {})
                    });
                    jumped_to_dispatcher = true;
                } else {
                    out.push(statement.clone());
                }
            }
            Statement::Label(label) => {
                // Drop labels handled by the state machine (@0x140193a80); keep outer labels.
                if !label_map.contains_key(label) {
                    out.push(statement.clone());
                }
            }
            Statement::While(_)
            | Statement::Repeat(_)
            | Statement::NumericFor(_)
            | Statement::GenericFor(_) => {
                let cloned = statement.clone();
                let child = nested_blocks(&cloned).into_iter().next().unwrap();
                // @0x140186580: rewrite nested loop body at `loop_depth + 1`.
                let body_jumped = rewrite_shared_block(
                    &child,
                    label_map,
                    counter,
                    loop_depth.saturating_add(1),
                    exit_flags,
                );
                out.push(cloned);
                if body_jumped {
                    // @0x140186c90: propagate dispatcher jump out of enclosing loops.
                    out.push(make_if_counter_ne_minus_one(counter.clone(), loop_depth));
                }
                jumped_to_dispatcher |= body_jumped;
            }
            Statement::Continue(_) if loop_depth == 0 => {
                exit_flags.saw_continue = true;
                out.push(make_assign_number(counter.clone(), -3.0));
                out.push(Statement::Break(Break {}));
            }
            Statement::Break(_) if loop_depth == 0 => {
                exit_flags.saw_break = true;
                out.push(make_assign_number(counter.clone(), -2.0));
                out.push(Statement::Break(Break {}));
            }
            _ => {
                out.push(statement.clone());
            }
        }

        if ends_with_terminator(out) {
            break;
        }
    }

    jumped_to_dispatcher
}

/// @0x140186580: Locks `body`, rewrites its statements via `rewrite_control_flow`,
/// and writes the result back.
fn rewrite_shared_block(
    body: &Arc<Mutex<Block>>,
    label_map: &FxHashMap<Label, usize>,
    counter: &RcLocal,
    loop_depth: u8,
    exit_flags: &mut ExitFlags,
) -> bool {
    let mut guard = body.lock();
    let old = std::mem::take(&mut *guard);
    let mut rewritten = Block::default();
    let jumped = rewrite_control_flow(
        &mut rewritten,
        &old,
        label_map,
        counter,
        loop_depth,
        exit_flags,
    );
    *guard = rewritten;
    jumped
}

/// @0x140186c90: Builds `if counter ~= -1 then <continue|break> end`.
fn make_if_counter_ne_minus_one(counter: RcLocal, loop_depth: u8) -> Statement {
    let terminator = if loop_depth == 0 {
        Statement::Continue(Continue {})
    } else {
        Statement::Break(Break {})
    };
    Statement::If(If::new(
        RValue::Binary(Binary::new(
            RValue::Local(counter),
            RValue::Literal(Literal::Number(-1.0)),
            BinaryOperation::NotEqual,
        )),
        vec![terminator].into(),
        Block::default(),
    ))
}

/// @0x140186400: Emits `counter = next_index; continue` when `has_next_block` is true,
/// or a bare `break` otherwise.
fn emit_fallthrough_terminator(
    out: &mut Block,
    counter: &RcLocal,
    has_next_block: bool,
    next_index: f64,
) {
    if has_next_block {
        out.push(make_assign_number(counter.clone(), next_index));
        out.push(Statement::Continue(Continue {}));
    } else {
        out.push(Statement::Break(Break {}));
    }
}

fn ends_with_terminator(block: &Block) -> bool {
    matches!(
        block.last(),
        Some(Statement::Return(_) | Statement::Continue(_) | Statement::Break(_))
    )
}

/// For-next latch tail inside `0x140180fc0` (`0x1401822d0`, `0x1401827f0`, `0x1401824aa`):
/// Scans `arm` for the first `NumForNext` or `GenericForNext`, splits off the suffix +
/// fallthrough, and expands the latch in place.
fn expand_for_next_tail(arm: &mut Block, fallthrough: &Block) -> bool {
    let Some(index) = arm
        .iter()
        .position(|stmt| matches!(stmt, Statement::NumForNext(_) | Statement::GenericForNext(_)))
    else {
        return false;
    };

    let latch = arm.remove(index);
    let mut suffix = Block(arm.0.split_off(index));
    suffix.extend(fallthrough.0.iter().cloned());

    match latch {
        Statement::NumForNext(next) => {
            // @0x14018ad10: `counter.0 = counter.1 + step`
            arm.push(make_num_for_increment(&next));
            // @0x14017a4d0 + @0x1400172f0: `if <bound> then <suffix> else break end`
            arm.push(Statement::If(If::new(
                make_numeric_for_condition(next.counter.1, next.limit, next.step),
                suffix,
                vec![Statement::Break(Break {})].into(),
            )));
        }
        Statement::GenericForNext(next) => {
            // @0x14018c940 -> @0x14017dfb0: `if type(gen) == "function" then ... else ... end`
            arm.push(make_generic_for_next_iteration(&next));

            // @0x14018cb40: `internal_control = res_locals[0]` followed by suffix
            let mut then_block = Block::default();
            then_block.push(make_internal_control_assignment(&next));
            then_block.extend(suffix.0);

            // @0x140186170 + @0x140038b30 (NotEqual) + @0x1400172f0
            // Panic anchor: goto_lowering.rs:1172:54 on `res_locals[0]`
            let cond = RValue::Binary(Binary::new(
                next.res_locals[0].clone().into_rvalue(),
                RValue::Literal(Literal::Nil),
                BinaryOperation::NotEqual,
            ));
            arm.push(Statement::If(If::new(
                cond,
                then_block,
                vec![Statement::Break(Break {})].into(),
            )));
        }
        _ => unreachable!(),
    }

    true
}

// ---------------------------------------------------------------------------
// Forward cross-block local statistics & filter (`0x140181500`, `0x140186e10`,
// `0x140197d40`, `0x14019a630`)
// ---------------------------------------------------------------------------

/// Forward statistics pass in `0x140180fc0` (`0x140181500` + `0x140186e10`).
///
/// UNCERTAIN: Source-level variable names of `block_counts` and `active_locals` are inferred;
/// semantics are proven (`block_counts[local]` = number of basic blocks reading or writing
/// `local`, `active_locals` = union of all per-block read/write locals).
fn collect_cross_block_local_stats(
    blocks: &[BasicBlock],
) -> (FxHashMap<RcLocal, u64>, FxHashSet<RcLocal>, Vec<RcLocal>) {
    let mut block_counts: FxHashMap<RcLocal, u64> = FxHashMap::default();
    let mut active_locals: FxHashSet<RcLocal> = FxHashSet::default();
    let mut candidates: Vec<RcLocal> = Vec::new();
    let mut seen: FxHashSet<RcLocal> = FxHashSet::default();

    for block in blocks {
        let mut block_locals: FxHashSet<RcLocal> = FxHashSet::default();
        for statement in &block.statements {
            collect_statement_locals(statement, &mut block_locals);
        }
        for local in &block_locals {
            active_locals.insert(local.clone());
            *block_counts.entry(local.clone()).or_insert(0) += 1;
            if seen.insert(local.clone()) {
                candidates.push(local.clone());
            }
        }
    }

    (block_counts, active_locals, candidates)
}

/// @0x140186e10: Recursively inserts all `values_read` and `values_written` of `statement`.
fn collect_statement_locals(statement: &Statement, out: &mut FxHashSet<RcLocal>) {
    out.extend(statement.values_read().into_iter().cloned());
    out.extend(statement.values_written().into_iter().cloned());
    for child in nested_blocks(statement) {
        for nested in child.lock().iter() {
            collect_statement_locals(nested, out);
        }
    }
}

/// @0x140197d40 + @0x14019a630 (panic anchor `goto_lowering.rs:489:34` on `"no entry found for key"`):
/// Keeps locals appearing across more than one basic block (`block_counts[&local] > 1`).
fn filter_hoisted_locals(
    candidates: Vec<RcLocal>,
    block_counts: &FxHashMap<RcLocal, u64>,
    active_locals: &FxHashSet<RcLocal>,
) -> Vec<RcLocal> {
    candidates
        .into_iter()
        .filter(|local| block_counts[local] > 1 && active_locals.contains(local))
        .collect()
}

// ---------------------------------------------------------------------------
// Fork-specific for-scaffolding cleanup (`0x14018af40`)
// ---------------------------------------------------------------------------

/// @0x14018af40: Removes side-effect-free `NumForInit`/`NumForNext` scaffolding,
/// keeps side-effecting `NumForInit` unchanged, replaces side-effecting `NumForNext`
/// with `counter.0 = counter.1 + step` (`0x14018ad10`), and expands `GenericForNext`
/// into the iteration `If` (`0x14018c940` -> `0x14017dfb0`) plus `internal_control = res_locals[0]`
/// (`0x14018cb40`).
fn cleanup_for_scaffolding(block: &mut Block) {
    let old = std::mem::take(&mut block.0);
    let mut cleaned = Vec::with_capacity(old.len());

    for statement in old {
        match statement {
            Statement::NumForInit(init) => {
                if init.counter.1.has_side_effects()
                    || init.limit.1.has_side_effects()
                    || init.step.1.has_side_effects()
                {
                    cleaned.push(Statement::NumForInit(init));
                }
            }
            Statement::NumForNext(next) => {
                if next.counter.1.has_side_effects()
                    || next.limit.has_side_effects()
                    || next.step.has_side_effects()
                {
                    cleaned.push(make_num_for_increment(&next));
                }
            }
            Statement::GenericForNext(next) => {
                cleaned.push(make_generic_for_next_iteration(&next));
                cleaned.push(make_internal_control_assignment(&next));
            }
            Statement::If(if_stat) => {
                cleanup_for_scaffolding(&mut if_stat.then_block.lock());
                cleanup_for_scaffolding(&mut if_stat.else_block.lock());
                cleaned.push(Statement::If(if_stat));
            }
            Statement::While(while_stat) => {
                cleanup_for_scaffolding(&mut while_stat.block.lock());
                cleaned.push(Statement::While(while_stat));
            }
            Statement::Repeat(repeat_stat) => {
                cleanup_for_scaffolding(&mut repeat_stat.block.lock());
                cleaned.push(Statement::Repeat(repeat_stat));
            }
            Statement::NumericFor(for_stat) => {
                cleanup_for_scaffolding(&mut for_stat.block.lock());
                cleaned.push(Statement::NumericFor(for_stat));
            }
            Statement::GenericFor(for_stat) => {
                cleanup_for_scaffolding(&mut for_stat.block.lock());
                cleaned.push(Statement::GenericFor(for_stat));
            }
            other => cleaned.push(other),
        }
    }

    block.0 = cleaned;
}

// ---------------------------------------------------------------------------
// AST statement & expression constructors (all proven from binary)
// ---------------------------------------------------------------------------

/// @0x1401929c0: Builds `if condition then goto label end`.
fn make_if_goto(condition: RValue, label: Label) -> Statement {
    Statement::If(If::new(
        condition,
        vec![Statement::Goto(Goto::new(label))].into(),
        Block::default(),
    ))
}

/// @0x14017a070: Builds `local = value`.
fn make_assign_local(local: RcLocal, value: RValue) -> Statement {
    Statement::Assign(Assign::new(vec![LValue::Local(local)], vec![value]))
}

/// @0x14017a1f0: Builds `local = <f64>`.
fn make_assign_number(local: RcLocal, value: f64) -> Statement {
    make_assign_local(local, RValue::Literal(Literal::Number(value)))
}

/// @0x14015bdd0: Builds `local a, b, ...` declaration (`prefix = true`, empty `right`).
fn make_local_declaration(locals: Vec<RcLocal>) -> Statement {
    Statement::Assign(Assign {
        left: locals.into_iter().map(LValue::Local).collect(),
        right: Vec::new(),
        prefix: true,
        parallel: false,
    })
}

/// @0x140038b30 (op 7 `Equal`) + @0x1400172f0 (`If`): Builds `if counter == value then <arm> end`.
fn make_if_counter_equals(counter: RcLocal, value: f64, arm: Block) -> Statement {
    Statement::If(If::new(
        RValue::Binary(Binary::new(
            RValue::Local(counter),
            RValue::Literal(Literal::Number(value)),
            BinaryOperation::Equal,
        )),
        arm,
        Block::default(),
    ))
}

/// @0x140176f40: Passes `RValue::Literal` through unchanged; otherwise materializes into a fresh
/// temporary `tmp = expr` appended to `out` and returns `RValue::Local(tmp)`.
fn materialize_rvalue(value: RValue, out: &mut Block) -> RValue {
    if matches!(value, RValue::Literal(_)) {
        return value;
    }
    let tmp = RcLocal::default();
    out.push(make_assign_local(tmp.clone(), value));
    RValue::Local(tmp)
}

/// @0x14017a4d0: Builds numeric-for bound test:
/// - literal `step >= 0`: `counter <= limit`
/// - literal `step < 0`: `counter >= limit`
/// - non-literal `step`: `(step > 0 and counter <= limit) or (step <= 0 and counter >= limit)`
fn make_numeric_for_condition(counter: RValue, limit: RValue, step: RValue) -> RValue {
    if let RValue::Literal(Literal::Number(value)) = &step {
        let op = if *value >= 0.0 {
            BinaryOperation::LessThanOrEqual
        } else {
            BinaryOperation::GreaterThanOrEqual
        };
        return RValue::Binary(Binary::new(counter, limit, op));
    }

    let step_positive = RValue::Binary(Binary::new(
        step.clone(),
        RValue::Literal(Literal::Number(0.0)),
        BinaryOperation::GreaterThan,
    ));
    let step_non_positive = RValue::Binary(Binary::new(
        step,
        RValue::Literal(Literal::Number(0.0)),
        BinaryOperation::LessThanOrEqual,
    ));
    let ascending = RValue::Binary(Binary::new(
        step_positive,
        RValue::Binary(Binary::new(
            counter.clone(),
            limit.clone(),
            BinaryOperation::LessThanOrEqual,
        )),
        BinaryOperation::And,
    ));
    let descending = RValue::Binary(Binary::new(
        step_non_positive,
        RValue::Binary(Binary::new(
            counter,
            limit,
            BinaryOperation::GreaterThanOrEqual,
        )),
        BinaryOperation::And,
    ));
    RValue::Binary(Binary::new(ascending, descending, BinaryOperation::Or))
}

/// @0x14018ad10: Builds `counter.0 = counter.1 + step`.
fn make_num_for_increment(next: &ast::NumForNext) -> Statement {
    Statement::Assign(Assign::new(
        vec![next.counter.0.clone()],
        vec![RValue::Binary(Binary::new(
            next.counter.1.clone(),
            next.step.clone(),
            BinaryOperation::Add,
        ))],
    ))
}

/// @0x14017dfb0: Builds the generic-for iteration head:
/// ```lua
/// if type(generator) == "function" then
///     <left> = generator(state, control)
/// else
///     <left> = next(generator, control)
/// end
/// ```
fn make_generic_for_iteration(
    left: Vec<LValue>,
    generator: RValue,
    state: RValue,
    control: RValue,
) -> Statement {
    let function_branch = Statement::Assign(Assign::new(
        left.clone(),
        vec![RValue::Call(Call::new(
            generator.clone(),
            vec![state, control.clone()],
        ))],
    ));

    let table_branch = Statement::Assign(Assign::new(
        left,
        vec![RValue::Call(Call::new(
            RValue::Global(Global::new(b"next".to_vec())),
            vec![generator.clone(), control],
        ))],
    ));

    let condition = RValue::Binary(Binary::new(
        RValue::Call(Call::new(
            RValue::Global(Global::new(b"type".to_vec())),
            vec![generator],
        )),
        RValue::Literal(Literal::String(b"function".to_vec())),
        BinaryOperation::Equal,
    ));

    Statement::If(If::new(
        condition,
        vec![function_branch].into(),
        vec![table_branch].into(),
    ))
}

/// @0x14018c940 -> @0x14017dfb0: Builds the iteration `If` for a `GenericForNext`.
fn make_generic_for_next_iteration(next: &GenericForNext) -> Statement {
    make_generic_for_iteration(
        next.res_locals.clone(),
        next.generator.clone(),
        next.state.clone(),
        RValue::Local(next.internal_control.clone()),
    )
}

/// @0x14018cb40 (panic anchor `goto_lowering.rs:1166:59` on `res_locals[0]`):
/// Builds `internal_control = res_locals[0]`.
fn make_internal_control_assignment(next: &GenericForNext) -> Statement {
    Statement::Assign(Assign::new(
        vec![LValue::Local(next.internal_control.clone())],
        vec![next.res_locals[0].clone().into_rvalue()],
    ))
}
