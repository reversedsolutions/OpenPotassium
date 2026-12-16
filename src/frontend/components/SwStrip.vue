<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/SwStrip.vue (original __name: sw_strip, scopeId: data-v-6ab2288c)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { layout } from "../state/workspace.js";
</script>

<template>
  <div class="sw-strip">
    <button
      v-tooltip="'Toggle files (Ctrl+B)'"
      :class="['sw-strip-tab', { 'is-on': layout.sidebar }]"
      @click="layout.sidebar = !layout.sidebar"
    >
      <span>Files</span>
    </button>
    <button
      v-tooltip="'Settings'"
      class="sw-strip-tab is-bottom"
      @click="layout.settings = true"
    >
      <span>Menu</span>
    </button>
  </div>
</template>

<style scoped>
.sw-strip {
  position: relative;
  flex: none;
  width: 23px;
  background-color: var(--bg-sidebar);
  border-right: 1px solid var(--border);
}

.sw-strip-tab {
  position: absolute;
  left: 0;
  right: 0;
  height: 56px;
  background-color: #0e121a;
  color: var(--text);
  font-size: 14px;
  font-weight: 600;
}

.sw-strip-tab:not(.is-bottom) {
  top: 0;
}

.sw-strip-tab.is-bottom {
  bottom: 36px;
  height: 62px;
}

.sw-strip-tab span {
  position: absolute;
  left: 50%;
  top: 50%;
  transform: translate(-50%, -50%) rotate(-90deg);
  white-space: nowrap;
}
</style>
