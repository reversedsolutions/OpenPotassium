/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/editor/editorCommands.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:328..333]

import * as monaco from "monaco-editor";
import { StandaloneServices } from "monaco-editor/esm/vs/editor/standalone/browser/standaloneServices";
import { IQuickInputService } from "monaco-editor/esm/vs/platform/quickinput/common/quickInput";
import { LUAU_LANG, MARKDOWN_LANG, MOONSCRIPT_LANG } from "./languages.js";

async function showQuickPick(items, placeHolder) {
  monaco.editor.getEditors()[0]?.focus();
  const picked = await StandaloneServices.get(IQuickInputService).pick(
    items.map((item) => ({
      label: item.label,
      description: item.description,
      detail: item.detail,
      run: item.run,
    })),
    {
      placeHolder,
      canPickMany: false,
    },
  );
  picked?.run();
  return picked;
}

const getActiveEditor = () => monaco.editor.getEditors()[0];

function runEditorAction(actionId) {
  const editor = getActiveEditor();
  if (!editor) {
    return;
  }
  editor.focus();
  editor.getAction(actionId)?.run();
}

function getEditorLanguageId() {
  return getActiveEditor()?.getModel()?.getLanguageId() ?? "";
}

function setEditorLanguage(languageId) {
  const model = getActiveEditor()?.getModel();
  if (model) {
    monaco.editor.setModelLanguage(model, languageId);
  }
}

function pickEditorLanguage() {
  const currentLang = getEditorLanguageId();
  showQuickPick(
    [
      {
        label: "Luau",
        id: LUAU_LANG,
      },
      {
        label: "MoonScript",
        id: MOONSCRIPT_LANG,
      },
      {
        label: "Markdown",
        id: MARKDOWN_LANG,
      },
    ].map((language) => ({
      label: language.label,
      description: language.id === currentLang ? "current" : undefined,
      run: () => setEditorLanguage(language.id),
    })),
    "Select language mode",
  );
}

export {
  showQuickPick,
  getActiveEditor,
  runEditorAction,
  getEditorLanguageId,
  setEditorLanguage,
  pickEditorLanguage,
};
