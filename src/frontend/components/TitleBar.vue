<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/TitleBar.vue (original __name: titlebar, scopeId: data-v-6bbcf480)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed, onMounted, onUnmounted, ref } from "vue";
import { getCurrentWindow } from "@tauri-apps/api/window";
import ClientPicker from "./ClientPicker.vue";
import { saveWindowMaximized } from "../lib/windowState.js";
import { resolvedTheme } from "../state/settings.js";

const props = defineProps({
  bare: {
    type: Boolean,
  },
});

const appWindow = "__TAURI_INTERNALS__" in window ? getCurrentWindow() : null;
const isMaximized = ref(false);

const glyphSize = computed(() => (resolvedTheme.value === "script-ware" ? 12 : 10));
const glyphViewBox = computed(() => `0 0 ${glyphSize.value} ${glyphSize.value}`);
const minimizePath = computed(() => `M0 ${glyphSize.value / 2 - 0.5}h${glyphSize.value}`);
const restoreBackPath = computed(
  () => `M2.5 2.5V0.5h${glyphSize.value - 3}v${glyphSize.value - 3}h-2`,
);

let unlistenResize;

onMounted(async () => {
  if (!appWindow) {
    return;
  }
  isMaximized.value = await appWindow.isMaximized();
  unlistenResize = await appWindow.onResized(async () => {
    isMaximized.value = await appWindow.isMaximized();
    if (!(await appWindow.isMinimized())) {
      saveWindowMaximized(isMaximized.value);
    }
  });
});

onUnmounted(() => {
  unlistenResize?.();
});
</script>

<template>
  <header :class="['titlebar', { 'is-bare': props.bare }]" data-tauri-drag-region>
    <span class="titlebar-title" data-tauri-drag-region>
      <span class="title-name">Potassium</span>
      <span class="title-extra">
        <span class="title-dash">-</span><span class="title-suffix">Ware</span>
        <span class="title-version">v3.0</span>
      </span>
    </span>
    <div class="titlebar-controls">
      <ClientPicker />
      <button
        class="titlebar-button"
        aria-label="Minimize"
        @click="appWindow?.minimize()"
      >
        <svg :width="glyphSize" :height="glyphSize" :viewBox="glyphViewBox">
          <path :d="minimizePath" stroke="currentColor" fill="none" />
        </svg>
      </button>
      <button
        class="titlebar-button"
        :aria-label="isMaximized ? 'Restore' : 'Maximize'"
        @click="appWindow?.toggleMaximize()"
      >
        <svg v-if="isMaximized" :width="glyphSize" :height="glyphSize" :viewBox="glyphViewBox">
          <path :d="restoreBackPath" stroke="currentColor" fill="none" stroke-linejoin="round" />
          <rect
            x="0.5"
            y="2.5"
            :width="glyphSize - 3"
            :height="glyphSize - 3"
            rx="1.5"
            stroke="currentColor"
            fill="none"
          />
        </svg>
        <svg v-else :width="glyphSize" :height="glyphSize" :viewBox="glyphViewBox">
          <rect
            x="0.5"
            y="0.5"
            :width="glyphSize - 1"
            :height="glyphSize - 1"
            rx="1.5"
            stroke="currentColor"
            fill="none"
          />
        </svg>
      </button>
      <button
        class="titlebar-button titlebar-close"
        aria-label="Close"
        @click="appWindow?.close()"
      >
        <svg width="10" height="10" viewBox="0 0 10 10">
          <path d="M0.5 0.5l9 9M9.5 0.5l-9 9" stroke="currentColor" fill="none" />
        </svg>
      </button>
    </div>
  </header>
</template>

<style scoped>
.titlebar {
  position: relative;
  flex: none;
  display: flex;
  align-items: center;
  justify-content: flex-end;
  height: 38px;
  background-color: var(--bg-chrome);
  border-bottom: 1px solid var(--border);
  user-select: none;
  -webkit-user-select: none;
  transition:
    background-color 0.26s ease,
    border-color 0.26s ease;
}

.titlebar.is-bare {
  background-color: transparent;
  border-bottom-color: transparent;
  color: #fff;
}

.titlebar.is-bare .titlebar-title {
  opacity: 0;
  visibility: hidden;
}

.titlebar.is-bare .titlebar-button svg {
  filter: drop-shadow(0 1px 2px rgba(0, 0, 0, 0.6));
}

.titlebar.is-bare .titlebar-button:hover {
  background-color: #ffffff24;
}

.titlebar-title {
  position: absolute;
  left: 50%;
  top: 50%;
  transform: translate(-50%, -50%);
  transition:
    opacity 0.26s ease,
    visibility 0.26s ease;
  font-size: 15px;
  color: var(--titlebar-fg, var(--text-muted));
  pointer-events: none;
}

.title-extra {
  display: none;
}

.titlebar-controls {
  display: flex;
  align-items: center;
  height: 100%;
}

.titlebar-button {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 46px;
  height: 100%;
  padding: 0;
  border: none;
  border-radius: 0;
  cursor: default;
  background: transparent;
  color: inherit;
}

.titlebar-button:hover {
  border: none;
  background-color: var(--bg-hover);
}

.titlebar-close:hover {
  background-color: var(--titlebar-close-hover, #c42b1c);
  color: #fff;
}
</style>
