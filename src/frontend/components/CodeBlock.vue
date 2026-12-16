<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/CodeBlock.vue (original __name: code_block, scopeId: data-v-a8d0a31e)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { onBeforeUnmount, ref, watch } from "vue";
import * as monaco from "monaco-editor";
import AppIcon from "./AppIcon.vue";
import { LUAU_LANG, MARKDOWN_LANG, MOONSCRIPT_LANG } from "../editor/languages.js";
import { resolvedTheme } from "../state/settings.js";

const props = defineProps({
  code: {},
  lang: {},
});

function resolveHighlightLanguage(rawLang) {
  const normalized = (rawLang ?? "").trim().toLowerCase();
  if (!normalized || normalized === "lua" || normalized === "luau") {
    return LUAU_LANG;
  }
  if (normalized === "moon" || normalized === "moonscript") {
    return MOONSCRIPT_LANG;
  }
  if (normalized === "md" || normalized === "markdown") {
    return MARKDOWN_LANG;
  }
  return null;
}

const highlightedHtml = ref("");

async function highlightCode() {
  const languageId = resolveHighlightLanguage(props.lang);
  if (!languageId) {
    highlightedHtml.value = "";
    return;
  }
  try {
    highlightedHtml.value = await monaco.editor.colorize(props.code, languageId, {
      tabSize: 4,
    });
  } catch {
    highlightedHtml.value = "";
  }
}

watch(
  () => [props.code, props.lang, resolvedTheme.value],
  () => void highlightCode(),
  { immediate: true },
);

const copied = ref(false);
let copyResetTimer;

async function copyCode() {
  try {
    await navigator.clipboard.writeText(props.code);
  } catch {
    return;
  }
  copied.value = true;
  window.clearTimeout(copyResetTimer);
  copyResetTimer = window.setTimeout(() => {
    copied.value = false;
  }, 1400);
}

onBeforeUnmount(() => window.clearTimeout(copyResetTimer));
</script>

<template>
  <figure class="block">
    <figcaption class="bar">
      <span class="lang">{{ props.lang || "luau" }}</span>
      <button :class="['copy', { 'is-done': copied }]" @click="copyCode">
        <AppIcon :name="copied ? 'check' : 'copy'" :size="13" />
        {{ copied ? "Copied" : "Copy" }}
      </button>
    </figcaption>
    <pre v-if="highlightedHtml" class="code"><code v-html="highlightedHtml" /></pre>
    <pre v-else class="code"><code>{{ props.code }}</code></pre>
  </figure>
</template>

<style scoped>
.block {
  margin: 10px 0;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background-color: var(--bg-editor);
  overflow: hidden;
}

.bar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 8px;
  padding: 5px 6px 5px 11px;
  border-bottom: 1px solid var(--border);
  background-color: var(--bg-elevated);
}

.lang {
  color: var(--text-faint);
  font-size: 11px;
  font-weight: 600;
  letter-spacing: 0.05em;
  text-transform: uppercase;
}

.copy {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  flex: none;
  height: 22px;
  padding: 0 8px;
  border-radius: var(--radius-sm);
  color: var(--text-muted);
  font-size: 11.5px;
  line-height: 1;
  transition:
    background-color 0.12s ease,
    color 0.12s ease;
}

.copy:hover {
  background-color: var(--bg-hover);
  color: var(--text);
}

.copy.is-done {
  color: var(--ok);
}

.code {
  margin: 0;
  padding: 10px 12px;
  overflow-x: auto;
}

.code code {
  color: var(--text);
  font-family: var(--font-mono);
  font-size: 12.5px;
  line-height: 1.55;
  white-space: pre;
}

.code :deep(span) {
  font-family: inherit;
  font-size: inherit;
  line-height: inherit;
}
</style>
