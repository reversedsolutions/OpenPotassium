<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/EditorToolbar.vue (original __name: editor_toolbar, scopeId: data-v-cf73a66d)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed } from "vue";
import AppIcon from "./AppIcon.vue";
import { isMarkdownTab } from "../editor/languages.js";
import {
  activeTab,
  showingMarkdownSource,
  tabCrumbs,
  toggleMarkdownSource,
} from "../state/workspace.js";

const crumbs = computed(() => {
  const tab = activeTab.value;
  return !tab || tab.kind !== "file" ? [] : tabCrumbs(tab);
});

const isMarkdownFile = computed(() => {
  const tab = activeTab.value;
  return !!tab && tab.kind === "file" && isMarkdownTab(tab);
});

const isEditingMarkdown = computed(
  () => !!activeTab.value && showingMarkdownSource(activeTab.value.id),
);
</script>

<template>
  <div class="toolbar">
    <nav class="breadcrumb" aria-label="File path">
      <template v-for="(crumb, index) in crumbs" :key="index">
        <AppIcon v-if="index" class="sep" name="chevron-right" :size="13" />
        <span :class="['crumb', { 'is-leaf': index === crumbs.length - 1 }]">
          <AppIcon v-if="index === crumbs.length - 1" name="file-code" :size="15" />
          {{ crumb }}
        </span>
      </template>
    </nav>
    <button
      v-if="isMarkdownFile"
      v-tooltip="isEditingMarkdown ? 'Show it rendered' : 'Edit the source'"
      class="view-toggle"
      @click="activeTab && toggleMarkdownSource(activeTab.id)"
    >
      <AppIcon :name="isEditingMarkdown ? 'eye' : 'pencil'" :size="14" />
      {{ isEditingMarkdown ? "Preview" : "Edit" }}
    </button>
  </div>
</template>

<style scoped>
.toolbar {
  display: flex;
  align-items: center;
  gap: 10px;
  flex: none;
  height: 34px;
  padding: 0 8px 0 13px;
  background-color: var(--bg-editor);
  color: var(--text-muted);
  font-size: 13.5px;
}

.breadcrumb {
  display: flex;
  align-items: center;
  gap: 3px;
  flex: 1;
  min-width: 0;
  overflow: hidden;
}

.sep {
  flex: none;
  color: var(--text-faint);
}

.view-toggle {
  display: flex;
  align-items: center;
  gap: 5px;
  flex: none;
  height: 22px;
  padding: 0 8px;
  border: 1px solid transparent;
  border-radius: var(--radius-sm);
  background: none;
  color: var(--text-muted);
  font-size: 12.5px;
  line-height: 1;
}

.view-toggle:hover {
  border-color: var(--border);
  background-color: var(--bg-hover);
  color: var(--text);
}

.crumb {
  display: flex;
  align-items: center;
  gap: 6px;
  flex: none;
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.crumb.is-leaf {
  flex: 0 1 auto;
  color: var(--text);
}
</style>
