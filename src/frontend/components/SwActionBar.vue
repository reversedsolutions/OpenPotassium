<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/SwActionBar.vue (original __name: sw_action_bar, scopeId: data-v-50773a30)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { ref } from "vue";
import AppIcon from "./AppIcon.vue";
import {
  activeTab,
  activeTabId,
  activeTabRuns,
  attach,
  attaching,
  clients,
  editorActions,
  killSelected,
  openScratch,
  runActiveTab,
  saveTab,
} from "../state/workspace.js";

const picker = ref();

function triggerFileOpen() {
  picker.value?.click();
}

async function handleFileSelected(event) {
  const inputEl = event.target;
  const file = inputEl.files?.[0];
  inputEl.value = "";
  if (!file) {
    return;
  }
  const content = await file.text();
  openScratch(file.name, content);
}

function handleSaveActive() {
  if (activeTab.value?.kind === "file") {
    saveTab(activeTabId.value);
  }
}
</script>

<template>
  <footer class="sw-bar">
    <button class="sw-action" :disabled="!activeTabRuns" @click="runActiveTab()">
      <AppIcon class="is-blue" name="play" :size="14" filled />
      Execute
    </button>
    <button
      class="sw-action"
      :disabled="activeTab?.kind !== 'file'"
      @click="editorActions.clear?.()"
    >
      <AppIcon class="is-red" name="eraser" :size="15" />
      Clear
    </button>
    <button class="sw-action" @click="triggerFileOpen()">
      <AppIcon class="is-yellow" name="folder-filled" :size="15" />
      Open File
    </button>
    <button
      class="sw-action"
      :disabled="activeTab?.kind !== 'file'"
      @click="handleSaveActive()"
    >
      <AppIcon class="is-blue" name="save-filled" :size="15" />
      Save File
    </button>
    <button class="sw-action" :disabled="attaching" @click="attach()">
      <AppIcon class="is-green" name="attach" :size="15" />
      {{ attaching ? "Attaching…" : "Attach" }}
    </button>
    <button class="sw-action" :disabled="!clients.length" @click="killSelected()">
      <AppIcon class="is-red" name="circle-x" :size="15" filled />
      Close Roblox
    </button>
    <input
      ref="picker"
      class="sw-picker"
      type="file"
      accept=".lua,.luau,.txt,.moon"
      @change="handleFileSelected"
    />
  </footer>
</template>

<style scoped>
.sw-bar {
  display: flex;
  align-items: center;
  gap: 2px;
  flex: none;
  height: 36px;
  padding: 0 6px;
  background-color: var(--bg-status);
  border-top: 1px solid var(--border);
}

.sw-action {
  display: inline-flex;
  align-items: center;
  gap: 7px;
  height: 28px;
  padding: 0 8px 0 6px;
  border-radius: var(--radius-sm);
  color: var(--text);
  font-size: 14px;
  white-space: nowrap;
  transition: background-color 0.12s ease;
}

.sw-action:hover:not(:disabled) {
  background-color: var(--bg-hover);
}

.sw-action:disabled {
  opacity: 0.45;
  cursor: default;
}

.is-blue {
  color: #488ad8;
}

.is-red {
  color: #d84848;
}

.is-yellow {
  color: #ffca28;
}

.is-green {
  color: #5fea5a;
}

.sw-picker {
  display: none;
}
</style>
