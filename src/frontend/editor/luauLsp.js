/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/editor/luauLsp.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:71..93]
// Monaco completion & diagnostics providers backed by Rust Luau C++ analyzer

import { reactive } from "vue";
import * as monaco from "monaco-editor";
import { LUAU_LANG } from "./languages.js";
import { apiLuauComplete, apiLuauDiagnostics } from "../lib/ipc.js";
import { settings } from "../state/settings.js";

const CompletionItemKind = monaco.languages.CompletionItemKind;

const LUAU_COMPLETION_KIND_MAP = {
  0: CompletionItemKind.Field,
  1: CompletionItemKind.Variable,
  2: CompletionItemKind.Keyword,
  3: CompletionItemKind.Constant,
  4: CompletionItemKind.Class,
  5: CompletionItemKind.Module,
  6: CompletionItemKind.Function,
  7: CompletionItemKind.File,
  8: CompletionItemKind.Text,
};

function resolveCompletionKind(item) {
  const looksCallable = item.detail?.trimStart().startsWith("(") ?? false;
  if (looksCallable && item.kind === 0) {
    return CompletionItemKind.Method;
  }
  if (looksCallable && item.kind === 1) {
    return CompletionItemKind.Function;
  }
  return LUAU_COMPLETION_KIND_MAP[item.kind] ?? CompletionItemKind.Property;
}

function completionSortText(item) {
  const deprecatedRank = item.deprecated ? "1" : "0";
  const lowercaseRank = /^[a-z]/.test(item.label) ? "1" : "0";
  return `${deprecatedRank}${lowercaseRank}${item.label}`;
}

const KIND_EVENT_HANDLER = 6;
const PARENS_NONE = 0;
const PARENS_EMPTY = 1;

const insertAsSnippetRule = () => monaco.languages.CompletionItemInsertTextRule.InsertAsSnippet;

function buildCompletionInsertText(item, closeOuterCall) {
  if (item.kind === KIND_EVENT_HANDLER && item.insertText) {
    const fnMatch = item.insertText.match(/^function\s*\((.*)\)\s*end$/s);
    if (fnMatch) {
      const closingParen = closeOuterCall ? ")" : "";
      return {
        insertText: `function(${fnMatch[1]})\n\t$0\nend${closingParen}`,
        insertTextRules: insertAsSnippetRule(),
      };
    }
  }
  if (item.insertText) {
    return { insertText: item.insertText };
  }
  if (item.parens === PARENS_EMPTY) {
    return { insertText: `${item.label}()` };
  }
  if (item.parens !== PARENS_NONE) {
    return {
      insertText: `${item.label}($0)`,
      insertTextRules: insertAsSnippetRule(),
    };
  }
  return { insertText: item.label };
}

function hasUnclosedCallParen(model, position) {
  const lineText = model.getLineContent(position.lineNumber);
  const beforeCursor = lineText.slice(0, position.column - 1);
  let openDepth = 0;
  for (const ch of beforeCursor) {
    if (ch === "(") {
      openDepth++;
    } else if (ch === ")") {
      openDepth--;
    }
  }
  const nextChar = lineText.charAt(position.column - 1);
  return openDepth > 0 && nextChar !== ")";
}

let luauCompletionRegistered = false;

function registerLuauCompletionProvider() {
  if (luauCompletionRegistered) {
    return;
  }
  luauCompletionRegistered = true;
  monaco.languages.registerCompletionItemProvider(LUAU_LANG, {
    triggerCharacters: [".", ":", '"', "'"],
    async provideCompletionItems(model, position, _context, cancellationToken) {
      if (!settings.autocomplete) {
        return { suggestions: [] };
      }
      const items = await apiLuauComplete(
        model.getValue(),
        position.lineNumber - 1,
        position.column - 1,
      );
      if (cancellationToken.isCancellationRequested) {
        return { suggestions: [] };
      }
      const word = model.getWordUntilPosition(position);
      const range = new monaco.Range(
        position.lineNumber,
        word.startColumn,
        position.lineNumber,
        word.endColumn,
      );
      const needsClosingParen = hasUnclosedCallParen(model, position);
      return {
        suggestions: items.map((item) => {
          const suggestion = {
            label: item.label,
            kind: resolveCompletionKind(item),
            detail: item.detail,
            sortText: completionSortText(item),
            range,
            ...buildCompletionInsertText(item, needsClosingParen),
          };
          if (item.deprecated) {
            suggestion.tags = [monaco.languages.CompletionItemTag.Deprecated];
          }
          return suggestion;
        }),
      };
    },
  });
}

const LUAU_MARKER_OWNER = "luau";
const DIAGNOSTICS_DEBOUNCE_MS = 400;

const diagnosticsCounts = reactive({
  errors: 0,
  warnings: 0,
});
const diagnosticsList = reactive([]);

let diagnosticsTimer;
let diagnosticsSeq = 0;

function clearDiagnostics(model) {
  diagnosticsCounts.errors = 0;
  diagnosticsCounts.warnings = 0;
  diagnosticsList.splice(0, diagnosticsList.length);
  if (model) {
    monaco.editor.setModelMarkers(model, LUAU_MARKER_OWNER, []);
  }
}

function scheduleDiagnostics(model) {
  window.clearTimeout(diagnosticsTimer);
  diagnosticsSeq += 1;
  if (!settings.diagnostics || !model || model.getLanguageId() !== LUAU_LANG) {
    clearDiagnostics(model);
    return;
  }
  const requestSeq = diagnosticsSeq;
  diagnosticsTimer = window.setTimeout(
    () => void runDiagnostics(model, requestSeq),
    DIAGNOSTICS_DEBOUNCE_MS,
  );
}

async function runDiagnostics(model, requestSeq) {
  let diagnostics;
  try {
    diagnostics = await apiLuauDiagnostics(model.getValue());
  } catch {
    return;
  }
  if (requestSeq !== diagnosticsSeq || model.isDisposed()) {
    return;
  }
  monaco.editor.setModelMarkers(
    model,
    LUAU_MARKER_OWNER,
    diagnostics.map((diag) => ({
      startLineNumber: diag.startLine + 1,
      startColumn: diag.startColumn + 1,
      endLineNumber: diag.endLine + 1,
      endColumn: diag.endColumn + 1,
      message: diag.message,
      severity:
        diag.severity === "error" ? monaco.MarkerSeverity.Error : monaco.MarkerSeverity.Warning,
      source: "luau",
    })),
  );
  diagnosticsCounts.errors = diagnostics.filter((diag) => diag.severity === "error").length;
  diagnosticsCounts.warnings = diagnostics.length - diagnosticsCounts.errors;

  const sortedProblems = diagnostics
    .map((diag) => ({
      severity: diag.severity === "error" ? "error" : "warning",
      message: diag.message,
      line: diag.startLine + 1,
      column: diag.startColumn + 1,
    }))
    .sort((left, right) => left.line - right.line || left.column - right.column);
  diagnosticsList.splice(0, diagnosticsList.length, ...sortedProblems);
}

function revealDiagnostic(problem) {
  const editor = monaco.editor.getEditors()[0];
  if (!editor) {
    return;
  }
  editor.setPosition({
    lineNumber: problem.line,
    column: problem.column,
  });
  editor.revealLineInCenter(problem.line);
  editor.focus();
}

function openFindWidget() {
  const editor = monaco.editor.getEditors()[0];
  if (!editor) {
    return;
  }
  editor.focus();
  editor.getAction("editor.action.marker.next")?.run();
}

export {
  registerLuauCompletionProvider,
  diagnosticsCounts,
  diagnosticsList,
  clearDiagnostics,
  scheduleDiagnostics,
  revealDiagnostic,
  openFindWidget,
};
