<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/MarkdownView.vue (original __name: markdown_view, scopeId: data-v-2d362d5b)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed } from "vue";
import { openUrl } from "@tauri-apps/plugin-opener";
import { renderMarkdown } from "../lib/markdown.js";
import { activeTab } from "../state/workspace.js";

const renderedHtml = computed(() => renderMarkdown(activeTab.value?.content ?? ""));

function handleLinkClick(event) {
  const anchor = event.target.closest("a[data-external]");
  if (!anchor) {
    return;
  }
  event.preventDefault();
  const href = anchor.getAttribute("href");
  if (href && /^(https?:|mailto:)/i.test(href)) {
    openUrl(href);
  }
}
</script>

<template>
  <div class="markdown selectable" @click="handleLinkClick" v-html="renderedHtml" />
</template>

<style scoped>
.markdown {
  flex: 1;
  min-height: 0;
  overflow-y: auto;
  padding: 22px 32px 40px;
  background-color: var(--bg-editor);
  color: var(--text);
  font-size: 15px;
  line-height: 1.65;
}

.markdown :deep(> *) {
  max-width: 80ch;
}

.markdown :deep(h1),
.markdown :deep(h2),
.markdown :deep(h3),
.markdown :deep(h4),
.markdown :deep(h5),
.markdown :deep(h6) {
  margin: 1.6em 0 0.6em;
  font-weight: 600;
  line-height: 1.3;
}

.markdown :deep(> :first-child) {
  margin-top: 0;
}

.markdown :deep(h1) {
  font-size: 1.9em;
}

.markdown :deep(h2) {
  font-size: 1.45em;
}

.markdown :deep(h3) {
  font-size: 1.2em;
}

.markdown :deep(h4),
.markdown :deep(h5),
.markdown :deep(h6) {
  font-size: 1em;
}

.markdown :deep(h1),
.markdown :deep(h2) {
  padding-bottom: 0.24em;
  border-bottom: 1px solid var(--border);
}

.markdown :deep(p),
.markdown :deep(ul),
.markdown :deep(ol),
.markdown :deep(blockquote),
.markdown :deep(pre),
.markdown :deep(table) {
  margin: 0 0 1em;
}

.markdown :deep(ul),
.markdown :deep(ol) {
  padding-left: 1.6em;
}

.markdown :deep(li) {
  margin: 0.2em 0;
}

.markdown :deep(li > ul),
.markdown :deep(li > ol) {
  margin: 0.2em 0 0;
}

.markdown :deep(blockquote) {
  padding-left: 1em;
  border-left: 3px solid var(--border-strong);
  color: var(--text-muted);
}

.markdown :deep(code) {
  padding: 0.15em 0.4em;
  border-radius: var(--radius-sm);
  background-color: var(--bg-hover);
  font-family: var(--font-mono);
  font-size: 0.88em;
}

.markdown :deep(pre) {
  overflow-x: auto;
  padding: 12px 14px;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background-color: var(--bg-panel);
}

.markdown :deep(pre code) {
  padding: 0;
  border-radius: 0;
  background: none;
  font-size: 0.86em;
  line-height: 1.55;
}

.markdown :deep(a) {
  color: var(--accent);
  text-decoration: underline;
  text-underline-offset: 2px;
  cursor: pointer;
}

.markdown :deep(a:hover) {
  color: var(--accent-hover);
}

.markdown :deep(hr) {
  height: 1px;
  margin: 1.8em 0;
  border: none;
  background-color: var(--border);
}

.markdown :deep(table) {
  border-collapse: collapse;
}

.markdown :deep(th),
.markdown :deep(td) {
  padding: 5px 11px;
  border: 1px solid var(--border);
  text-align: left;
}

.markdown :deep(th) {
  background-color: var(--bg-hover);
  font-weight: 600;
}

.markdown :deep(del) {
  color: var(--text-muted);
}
</style>
