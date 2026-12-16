<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/StatusBar.vue (original __name: status_bar, scopeId: data-v-24ee00b2)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed } from "vue";
import AppIcon from "./AppIcon.vue";
import { pickEditorLanguage, runEditorAction, showQuickPick } from "../editor/editorCommands.js";
import {
  LUAU_LANG,
  MARKDOWN_LANG,
  MOONSCRIPT_LANG,
  isMarkdownTab,
  isMoonscriptTab,
} from "../editor/languages.js";
import { diagnosticsCounts, openFindWidget } from "../editor/luauLsp.js";
import { INDENT_WIDTHS, settings } from "../state/settings.js";
import { activeTab, clients, cursor, session } from "../state/workspace.js";

const isFileTab = computed(() => activeTab.value?.kind === "file");

const LANGUAGE_LABELS = {
  [LUAU_LANG]: "Luau",
  [MOONSCRIPT_LANG]: "MoonScript",
  [MARKDOWN_LANG]: "Markdown",
};

const languageLabel = computed(() => {
  const fromSession = LANGUAGE_LABELS[session.language];
  if (fromSession) {
    return fromSession;
  }
  const tab = activeTab.value;
  if (!tab) {
    return "Luau";
  }
  if (isMoonscriptTab(tab)) {
    return "MoonScript";
  }
  if (isMarkdownTab(tab) || tab.kind === "notes") {
    return "Markdown";
  }
  return "Luau";
});

const problemsTooltip = computed(() => {
  const { errors, warnings } = diagnosticsCounts;
  if (!errors && !warnings) {
    return "No problems";
  }
  const parts = [];
  if (errors) {
    parts.push(`${errors} error${errors === 1 ? "" : "s"}`);
  }
  if (warnings) {
    parts.push(`${warnings} warning${warnings === 1 ? "" : "s"}`);
  }
  return `${parts.join(", ")} — click to go to the next`;
});

const cursorLabel = computed(() =>
  cursor.selected > 0
    ? `Ln ${cursor.line}, Col ${cursor.column} (${cursor.selected} selected)`
    : `Ln ${cursor.line}, Col ${cursor.column}`,
);

const indentLabel = computed(
  () => `${settings.insertSpaces ? "Spaces" : "Tab size"}: ${settings.indentWidth}`,
);

async function pickIndentation() {
  const pickedMode = await showQuickPick(
    [
      {
        label: "Indent using spaces",
        description: settings.insertSpaces ? "current" : undefined,
        run: () => {
          settings.insertSpaces = true;
        },
      },
      {
        label: "Indent using tabs",
        description: settings.insertSpaces ? undefined : "current",
        run: () => {
          settings.insertSpaces = false;
        },
      },
    ],
    "Select indentation",
  );
  if (!pickedMode) {
    return;
  }
  const modeLabel = settings.insertSpaces ? "Spaces" : "Tab size";
  showQuickPick(
    INDENT_WIDTHS.map((width) => ({
      label: String(width),
      description: settings.indentWidth === width ? "current" : undefined,
      run: () => {
        settings.indentWidth = width;
      },
    })),
    `${modeLabel}: select size`,
  );
}
</script>

<template>
  <footer class="status">
    <div class="group">
      <span class="item is-static">
        <AppIcon name="code" :size="15" />{{ activeTab?.title ?? "No file"
        }}<span v-if="activeTab?.dirty" class="dirty">•</span>
      </span>
      <button
        v-if="isFileTab && settings.diagnostics"
        v-tooltip="problemsTooltip"
        class="item problems"
        @click="openFindWidget"
      >
        <span :class="['count', { 'is-on': diagnosticsCounts.errors > 0 }]">
          <AppIcon name="circle-x" :size="15" />{{ diagnosticsCounts.errors }}
        </span>
        <span :class="['count is-warn', { 'is-on': diagnosticsCounts.warnings > 0 }]">
          <AppIcon name="triangle-alert" :size="15" />{{ diagnosticsCounts.warnings }}
        </span>
      </button>
    </div>
    <div class="group">
      <template v-if="isFileTab">
        <button
          v-tooltip="'Go to line or column (Ctrl+G)'"
          class="item"
          @click="runEditorAction('editor.action.gotoLine')"
        >
          {{ cursorLabel }}
        </button>
        <button v-tooltip="'Select indentation'" class="item" @click="pickIndentation">
          {{ indentLabel }}
        </button>
        <span v-tooltip="'Files are always UTF-8'" class="item is-static">
          {{ session.encoding }}
        </span>
        <button v-tooltip="'Select language mode'" class="item" @click="pickEditorLanguage">
          {{ languageLabel }}
        </button>
      </template>
      <span :class="['item is-static conn', clients.length ? 'is-attached' : 'is-detached']">
        <span class="conn-dot" />{{ clients.length ? "Attached" : "No client" }}
      </span>
    </div>
  </footer>
</template>

<style scoped>
.status {
  --glyph-nudge: 0px;
  --dot-nudge: 0px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  flex: none;
  height: 31px;
  padding: 1px 6px 0;
  background-color: var(--bg-status);
  box-shadow: inset 0 1px 0 var(--border);
  color: var(--text-muted);
  font-family: var(--font-field);
  font-size: 13px;
  -webkit-user-select: none;
  user-select: none;
}

.group {
  display: flex;
  align-items: center;
  gap: 2px;
  min-width: 0;
}

.item {
  display: inline-block;
  height: 26px;
  padding: 1px 8px 0;
  border-radius: var(--radius-sm);
  color: inherit;
  font-size: 13px;
  line-height: 25px;
  white-space: nowrap;
}

button.item {
  transition:
    background-color 0.1s ease,
    color 0.1s ease;
}

@media (prefers-reduced-motion: reduce) {
  button.item {
    transition: none;
  }
}

.item svg {
  display: inline-block;
  margin-right: 6px;
  vertical-align: -3px;
  transform: translateY(var(--glyph-nudge));
}

.dirty {
  margin-left: 6px;
}

.group:first-child .item:first-child {
  padding-left: 7px;
}

button.item:hover {
  background-color: var(--bg-hover);
  color: var(--text);
}

.item.is-static {
  cursor: default;
}

.item.is-on,
.dirty {
  color: var(--accent);
}

.problems {
  padding: 0 6px;
  font-size: 13px;
}

.count + .count {
  margin-left: 7px;
}

.count svg {
  margin-right: 4px;
  transform: translateY(var(--glyph-nudge));
}

.count.is-on {
  color: var(--danger);
}

.count.is-warn.is-on {
  color: var(--warn);
}

.conn-dot {
  display: inline-block;
  width: 9px;
  height: 9px;
  margin-right: 6px;
  vertical-align: 0;
  border-radius: 50%;
}

.item.is-attached .conn-dot {
  background-color: var(--ok);
}

.item.is-detached .conn-dot {
  background-color: var(--danger);
}
</style>
