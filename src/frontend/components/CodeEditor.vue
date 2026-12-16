<script setup>
import { nextTick, onBeforeUnmount, onMounted, reactive, ref, watch } from "vue";
import * as monaco from "monaco-editor";
import AppIcon from "./AppIcon.vue";
import { useDismiss } from "../composables/useDismiss.js";
import { tabLanguage } from "../editor/languages.js";
import { registerLuauCompletionProvider, scheduleDiagnostics } from "../editor/luauLsp.js";
import { editorTheme } from "../editor/monacoSetup.js";
import { resolvedTheme, settings } from "../state/settings.js";
import {
  activeTab,
  activeTabId,
  activeTabRuns,
  cursor,
  editorActions,
  newUntitled,
  runActiveSelection,
  runActiveTab,
  saveTab,
  session,
  tabs,
} from "../state/workspace.js";

const host = ref();
let editorInstance;
let resizeObserver;
const modelsByTabId = new Map();
const viewStatesByTabId = new Map();
let currentModelTabId = null;

const menuEl = ref();
const contextMenu = reactive({
  open: false,
  x: 0,
  y: 0,
  hasSelection: false,
});
let lastCopiedLinesText = "";

function closeContextMenu() {
  contextMenu.open = false;
}

useDismiss(menuEl, closeContextMenu);

function openContextMenu(clientX, clientY) {
  if (!editorInstance) {
    return;
  }
  contextMenu.hasSelection = (editorInstance.getSelections() ?? []).some((sel) => !sel.isEmpty());
  contextMenu.x = clientX;
  contextMenu.y = clientY;
  contextMenu.open = true;
  nextTick(() => {
    const el = menuEl.value;
    if (!el) {
      return;
    }
    const rect = el.getBoundingClientRect();
    if (rect.right > window.innerWidth - 6) {
      contextMenu.x -= rect.right - window.innerWidth + 6;
    }
    if (rect.bottom > window.innerHeight - 6) {
      contextMenu.y = Math.max(6, window.innerHeight - 6 - rect.height);
    }
  });
}

function openContextMenuAtCursor() {
  if (!editorInstance) {
    return;
  }
  const position = editorInstance.getPosition();
  const domNode = editorInstance.getDomNode();
  if (!position || !domNode) {
    return;
  }
  const visiblePos = editorInstance.getScrolledVisiblePosition(position);
  const rect = domNode.getBoundingClientRect();
  openContextMenu(
    rect.left + (visiblePos?.left ?? 0),
    rect.top + (visiblePos?.top ?? 0) + (visiblePos?.height ?? 0),
  );
}

function runMenuAction(action) {
  closeContextMenu();
  editorInstance?.focus();
  action();
}

const normalizeLineEndings = (text) => text.replace(/\r\n/g, "\n");

function readSelectionOrLines() {
  const model = editorInstance?.getModel();
  const selections = editorInstance?.getSelections() ?? [];
  if (!model || !selections.length) {
    return { text: "", lines: false };
  }
  const eol = model.getEOL();
  if (selections.every((sel) => sel.isEmpty())) {
    return {
      text: selections.map((sel) => model.getLineContent(sel.positionLineNumber)).join(eol) + eol,
      lines: true,
    };
  }
  return {
    text: selections
      .filter((sel) => !sel.isEmpty())
      .map((sel) => model.getValueInRange(sel))
      .join(eol),
    lines: false,
  };
}

async function copyText() {
  const { text, lines } = readSelectionOrLines();
  if (text) {
    await navigator.clipboard.writeText(text);
    lastCopiedLinesText = lines ? normalizeLineEndings(text) : "";
  }
}

async function cutText() {
  if (!editorInstance) {
    return;
  }
  const { text, lines } = readSelectionOrLines();
  if (!text) {
    return;
  }
  await navigator.clipboard.writeText(text);
  lastCopiedLinesText = lines ? normalizeLineEndings(text) : "";
  if (lines) {
    await editorInstance.getAction("editor.action.deleteLines")?.run();
    return;
  }
  const edits = (editorInstance.getSelections() ?? [])
    .filter((sel) => !sel.isEmpty())
    .map((sel) => ({ range: sel, text: "" }));
  editorInstance.pushUndoStop();
  editorInstance.executeEdits("menu", edits);
  editorInstance.pushUndoStop();
}

async function pasteText() {
  if (!editorInstance) {
    return;
  }
  const text = await navigator.clipboard.readText();
  if (text) {
    editorInstance.trigger("menu", "paste", {
      text,
      pasteOnNewLine: lastCopiedLinesText !== "" && normalizeLineEndings(text) === lastCopiedLinesText,
      multicursorText: null,
    });
  }
}

function selectAll() {
  const model = editorInstance?.getModel();
  if (model) {
    editorInstance?.setSelection(model.getFullModelRange());
  }
}

function triggerEditorAction(actionId) {
  editorInstance?.getAction(actionId)?.run();
}

function executeSelection() {
  const model = editorInstance?.getModel();
  if (!model) {
    return;
  }
  const selectedText = (editorInstance?.getSelections() ?? [])
    .filter((sel) => !sel.isEmpty())
    .map((sel) => model.getValueInRange(sel))
    .join(model.getEOL());
  runActiveSelection(selectedText);
}

function getOrCreateModel(tab) {
  const existing = modelsByTabId.get(tab.id);
  if (existing) {
    return existing;
  }
  const model = monaco.editor.createModel(
    tab.content,
    tabLanguage(tab),
    monaco.Uri.parse(`inmemory://potassium/${tab.id}.luau`),
  );
  model.updateOptions({
    tabSize: settings.indentWidth,
    insertSpaces: settings.insertSpaces,
  });
  model.setEOL(monaco.editor.EndOfLineSequence.LF);
  model.onDidChangeContent(() => {
    const targetTab = tabs.find((item) => item.id === tab.id);
    if (targetTab) {
      targetTab.content = model.getValue();
      targetTab.dirty = true;
    }
  });
  modelsByTabId.set(tab.id, model);
  return model;
}

function syncActiveTabModel() {
  if (!editorInstance) {
    return;
  }
  if (currentModelTabId) {
    const state = editorInstance.saveViewState();
    if (state) {
      viewStatesByTabId.set(currentModelTabId, state);
    }
  }
  const tab = activeTab.value;
  if (!tab || tab.kind !== "file") {
    editorInstance.setModel(null);
    currentModelTabId = null;
    return;
  }
  const model = getOrCreateModel(tab);
  editorInstance.setModel(model);
  const savedState = viewStatesByTabId.get(tab.id);
  if (savedState) {
    editorInstance.restoreViewState(savedState);
  }
  currentModelTabId = tab.id;
  syncCursor();
  syncLanguage();
  syncDiagnostics();
}

function syncCursor() {
  const position = editorInstance?.getPosition();
  const selection = editorInstance?.getSelection();
  const model = editorInstance?.getModel();
  cursor.line = position?.lineNumber ?? 1;
  cursor.column = position?.column ?? 1;
  cursor.selected = model && selection ? model.getValueInRange(selection).length : 0;
}

function syncLanguage() {
  session.language = editorInstance?.getModel()?.getLanguageId() ?? "";
}

function syncDiagnostics() {
  scheduleDiagnostics(editorInstance?.getModel() ?? null);
}

function buildEditorOptions() {
  return {
    fontSize: settings.fontSize,
    lineHeight: Math.round(settings.fontSize * 1.6),
    tabSize: settings.indentWidth,
    insertSpaces: settings.insertSpaces,
    wordWrap: settings.wordWrap ? "on" : "off",
    minimap: {
      enabled: settings.minimap,
      renderCharacters: false,
    },
    lineNumbers: settings.lineNumbers ? "on" : "off",
    bracketPairColorization: {
      enabled: settings.bracketColors,
    },
    cursorSmoothCaretAnimation: settings.smoothCursor ? "on" : "off",
    smoothScrolling: settings.smoothScrolling,
    folding: settings.folding,
    stickyScroll: {
      enabled: settings.stickyScroll,
    },
    fontLigatures: settings.fontLigatures,
    quickSuggestions: settings.autocomplete
      ? {
          other: true,
          comments: false,
          strings: true,
        }
      : false,
    suggestOnTriggerCharacters: settings.autocomplete,
    wordBasedSuggestions: settings.autocomplete ? "currentDocument" : "off",
    padding: {
      top: resolvedTheme.value === "potassium-classic" ? 6 : 0,
      bottom: 8,
    },
  };
}

function applyEditorOptions() {
  editorInstance?.updateOptions(buildEditorOptions());
  for (const model of modelsByTabId.values()) {
    model.updateOptions({
      tabSize: settings.indentWidth,
      insertSpaces: settings.insertSpaces,
    });
  }
}

onMounted(() => {
  registerLuauCompletionProvider();
  const fontFamily = getComputedStyle(document.documentElement)
    .getPropertyValue("--font-mono")
    .trim();
  editorInstance = monaco.editor.create(host.value, {
    ...buildEditorOptions(),
    model: null,
    theme: editorTheme(resolvedTheme.value),
    fontFamily,
    scrollBeyondLastLine: false,
    cursorBlinking: "smooth",
    renderLineHighlight: "line",
    renderWhitespace: "selection",
    lineNumbersMinChars: 5,
    lineDecorationsWidth: 12,
    glyphMargin: false,
    overviewRulerLanes: 3,
    overviewRulerBorder: false,
    hideCursorInOverviewRuler: true,
    automaticLayout: false,
    fixedOverflowWidgets: true,
    scrollbar: {
      verticalScrollbarSize: 10,
      horizontalScrollbarSize: 10,
      useShadows: false,
    },
    guides: {
      indentation: true,
      bracketPairs: false,
    },
    contextmenu: false,
  });
  editorInstance.onDidChangeCursorPosition(syncCursor);
  editorInstance.onDidChangeCursorSelection(syncCursor);
  editorInstance.onDidChangeModelLanguage(syncLanguage);
  editorInstance.onDidChangeModelContent(syncLanguage);
  editorInstance.onDidChangeModelLanguage(syncDiagnostics);
  editorInstance.onDidChangeModelContent(syncDiagnostics);
  editorInstance.addCommand(monaco.KeyMod.CtrlCmd | monaco.KeyCode.KeyS, () =>
    saveTab(activeTabId.value),
  );
  editorInstance.addCommand(monaco.KeyMod.CtrlCmd | monaco.KeyCode.Enter, () => runActiveTab());
  editorInstance.addCommand(monaco.KeyMod.CtrlCmd | monaco.KeyCode.KeyN, () => newUntitled());
  editorInstance.addCommand(monaco.KeyMod.Shift | monaco.KeyCode.F10, openContextMenuAtCursor);
  editorInstance.addCommand(monaco.KeyCode.ContextMenu, openContextMenuAtCursor);
  editorInstance.onContextMenu((event) => {
    event.event.preventDefault();
    openContextMenu(event.event.browserEvent.clientX, event.event.browserEvent.clientY);
  });
  editorInstance.onDidScrollChange(closeContextMenu);
  resizeObserver = new ResizeObserver(() => editorInstance?.layout());
  resizeObserver.observe(host.value);
  syncActiveTabModel();
});

onBeforeUnmount(() => {
  resizeObserver?.disconnect();
  editorInstance?.dispose();
  for (const model of modelsByTabId.values()) {
    model.dispose();
  }
  modelsByTabId.clear();
});

watch(() => activeTabId.value, syncActiveTabModel);
watch(() => activeTabId.value, closeContextMenu);

watch(
  () => [activeTab.value?.path, activeTab.value?.title],
  () => {
    const tab = activeTab.value;
    const model = tab && modelsByTabId.get(tab.id);
    if (tab && model) {
      monaco.editor.setModelLanguage(model, tabLanguage(tab));
    }
  },
);

watch(
  () => tabs.map((tab) => tab.id),
  (tabIds) => {
    for (const [tabId, model] of modelsByTabId) {
      if (!tabIds.includes(tabId)) {
        if (editorInstance?.getModel() === model) {
          editorInstance.setModel(null);
        }
        model.dispose();
        modelsByTabId.delete(tabId);
        viewStatesByTabId.delete(tabId);
      }
    }
  },
);

watch(settings, applyEditorOptions, { deep: true });
watch(() => settings.diagnostics, syncDiagnostics);
watch(resolvedTheme, (theme) => {
  monaco.editor.setTheme(editorTheme(theme));
  applyEditorOptions();
});

defineExpose({
  focus: () => editorInstance?.focus(),
});

editorActions.clear = () => {
  const model = editorInstance?.getModel();
  if (!editorInstance || !model) {
    return;
  }
  editorInstance.executeEdits("clear", [
    {
      range: model.getFullModelRange(),
      text: "",
    },
  ]);
  editorInstance.focus();
};
</script>

<template>
  <div class="editor-shell">
    <div ref="host" class="editor" />
    <Teleport to="body">
      <Transition name="drop">
        <div
          v-if="contextMenu.open"
          ref="menuEl"
          class="menu context-menu editor-menu"
          :style="{ left: `${contextMenu.x}px`, top: `${contextMenu.y}px` }"
          @contextmenu.prevent
        >
          <template v-if="activeTabRuns">
            <button class="menu-item" @click="runMenuAction(runActiveTab)">
              <AppIcon name="play" :size="16" filled />
              Execute
              <span class="keys">Ctrl+Enter</span>
            </button>
            <button
              v-if="contextMenu.hasSelection"
              class="menu-item"
              @click="runMenuAction(executeSelection)"
            >
              <AppIcon name="play" :size="16" />
              Execute selection
            </button>
            <div class="menu-separator" />
          </template>
          <button class="menu-item" @click="runMenuAction(cutText)">
            <AppIcon name="scissors" :size="16" />
            Cut
            <span class="keys">Ctrl+X</span>
          </button>
          <button class="menu-item" @click="runMenuAction(copyText)">
            <AppIcon name="copy" :size="16" />
            Copy
            <span class="keys">Ctrl+C</span>
          </button>
          <button class="menu-item" @click="runMenuAction(pasteText)">
            <AppIcon name="clipboard" :size="16" />
            Paste
            <span class="keys">Ctrl+V</span>
          </button>
          <div class="menu-separator" />
          <button class="menu-item" @click="runMenuAction(selectAll)">
            <AppIcon name="square-dashed" :size="16" />
            Select all
            <span class="keys">Ctrl+A</span>
          </button>
          <button class="menu-item" @click="runMenuAction(() => triggerEditorAction('actions.find'))">
            <AppIcon name="search" :size="16" />
            Find
            <span class="keys">Ctrl+F</span>
          </button>
          <button
            class="menu-item"
            @click="runMenuAction(() => triggerEditorAction('editor.action.startFindReplaceAction'))"
          >
            <AppIcon name="replace" :size="16" />
            Replace
            <span class="keys">Ctrl+H</span>
          </button>
          <button
            class="menu-item"
            @click="runMenuAction(() => triggerEditorAction('editor.action.gotoLine'))"
          >
            <AppIcon name="corner-down-right" :size="16" />
            Go to line
            <span class="keys">Ctrl+G</span>
          </button>
          <div class="menu-separator" />
          <button
            class="menu-item"
            @click="runMenuAction(() => triggerEditorAction('editor.action.commentLine'))"
          >
            <AppIcon name="message-square" :size="16" />
            Toggle comment
            <span class="keys">Ctrl+/</span>
          </button>
          <button
            class="menu-item"
            @click="runMenuAction(() => triggerEditorAction('editor.action.changeAll'))"
          >
            <AppIcon name="pencil" :size="16" />
            Change all occurrences
            <span class="keys">Ctrl+F2</span>
          </button>
          <div class="menu-separator" />
          <button class="menu-item" @click="runMenuAction(() => saveTab(activeTabId))">
            <AppIcon name="save" :size="16" />
            Save
            <span class="keys">Ctrl+S</span>
          </button>
        </div>
      </Transition>
    </Teleport>
  </div>
</template>

<style scoped>
.editor-shell {
  display: flex;
  flex-direction: column;
  flex: 1;
  min-height: 0;
}

.editor-menu {
  position: fixed;
  min-width: 260px;
}

.editor-menu .keys {
  margin-left: auto;
  padding-left: 24px;
  color: var(--text-faint);
  font-size: 12px;
}

.editor {
  position: relative;
  flex: 1;
  min-height: 0;
  background-color: var(--bg-editor);
}
</style>
