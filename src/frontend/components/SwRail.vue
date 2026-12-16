<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/SwRail.vue (original __name: sw_rail, scopeId: data-v-d306c471)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed } from "vue";
import AppIcon from "./AppIcon.vue";
import { activateTab, activeTab, layout, openExplore, tabs } from "../state/workspace.js";

const activeKind = computed(() => activeTab.value?.kind ?? "start");
const isEditorActive = computed(
  () =>
    !layout.settings &&
    (activeKind.value === "file" || activeKind.value === "start" || activeKind.value === "notes"),
);
const isExploreActive = computed(() => !layout.settings && activeKind.value === "explore");

function showEditor() {
  layout.settings = false;
  if (activeKind.value === "file" || activeKind.value === "start") {
    return;
  }
  const targetTab = tabs.find((tab) => tab.kind === "file") ?? tabs.find((tab) => tab.kind === "start");
  if (targetTab) {
    activateTab(targetTab.id);
  }
}

function showScriptHub() {
  layout.settings = false;
  openExplore();
}

function showSettings() {
  layout.settings = true;
}
</script>

<template>
  <nav class="sw-rail" aria-label="Views">
    <button
      v-tooltip="'Script hub'"
      :class="['sw-rail-button', { 'is-active': isExploreActive }]"
      @click="showScriptHub()"
    >
      <AppIcon name="cloud" :size="20" />
    </button>
    <button
      v-tooltip="'Editor'"
      :class="['sw-rail-button', { 'is-active': isEditorActive }]"
      @click="showEditor()"
    >
      <AppIcon name="code" :size="20" />
    </button>
    <button
      v-tooltip="'Settings'"
      :class="['sw-rail-button', { 'is-active': layout.settings }]"
      @click="showSettings()"
    >
      <AppIcon name="wrench" :size="20" />
    </button>
    <div class="sw-rail-bottom">
      <button v-tooltip="'Account'" class="sw-rail-button" @click="showSettings()">
        <AppIcon name="user" :size="20" />
      </button>
      <button v-tooltip="'Settings'" class="sw-rail-button" @click="showSettings()">
        <AppIcon name="gear" :size="20" />
      </button>
    </div>
  </nav>
</template>

<style scoped>
.sw-rail {
  display: flex;
  flex-direction: column;
  flex: none;
  width: 50px;
  background-color: #0a0e18;
}

.sw-rail-bottom {
  display: flex;
  flex-direction: column;
  margin-top: auto;
  padding-bottom: 4px;
}

.sw-rail-button {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: center;
  width: 50px;
  height: 50px;
  color: var(--text-muted);
  transition:
    color 0.12s ease,
    background-color 0.12s ease;
}

.sw-rail-button:hover {
  color: var(--text);
}

.sw-rail-button.is-active {
  background-color: #0c121e;
  color: var(--text);
}

.sw-rail-button.is-active:before {
  content: "";
  position: absolute;
  left: 1px;
  top: 0;
  bottom: 0;
  width: 3px;
  background-color: #3e6b9b;
}
</style>
