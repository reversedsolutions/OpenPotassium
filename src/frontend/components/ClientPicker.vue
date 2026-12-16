<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/ClientPicker.vue (original __name: client_picker, scopeId: data-v-68dfae1c)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed, ref } from "vue";
import AppIcon from "./AppIcon.vue";
import { useDismiss } from "../composables/useDismiss.js";
import {
  ALL_CLIENTS,
  clientLabel,
  clients,
  killSelected,
  selectClient,
  session,
} from "../state/workspace.js";

const isOpen = ref(false);
const root = ref();

useDismiss(root, () => {
  isOpen.value = false;
});

const selectedClientLabel = computed(() =>
  session.client === ALL_CLIENTS
    ? "All clients"
    : session.client
      ? clientLabel(session.client)
      : "No client",
);

function chooseClient(clientId) {
  selectClient(clientId);
  isOpen.value = false;
}

function handleKillSelected() {
  isOpen.value = false;
  killSelected();
}
</script>

<template>
  <Transition name="picker">
    <div v-if="clients.length" ref="root" class="picker">
      <button :class="['picker-button', { 'is-open': isOpen }]" @click="isOpen = !isOpen">
        <AppIcon name="link" :size="15" />
        <span class="picker-label">{{ selectedClientLabel }}</span>
        <AppIcon class="arrow" name="chevron-down" :size="13" />
      </button>
      <Transition name="drop">
        <div v-if="isOpen" class="menu picker-menu">
          <button class="menu-item" @click="chooseClient(ALL_CLIENTS)">
            <AppIcon
              class="check"
              name="check"
              :size="14"
              :style="{ opacity: session.client === ALL_CLIENTS ? 1 : 0 }"
            />
            All clients
          </button>
          <button
            v-for="clientId in clients"
            :key="clientId"
            class="menu-item"
            @click="chooseClient(clientId)"
          >
            <AppIcon
              class="check"
              name="check"
              :size="14"
              :style="{ opacity: session.client === clientId ? 1 : 0 }"
            />
            {{ clientLabel(clientId, true) }}
          </button>
          <div class="menu-separator" />
          <button class="menu-item is-danger" @click="handleKillSelected">
            <AppIcon class="check" name="detach" :size="14" />
            Kill selected
          </button>
        </div>
      </Transition>
    </div>
  </Transition>
</template>

<style scoped>
.picker {
  position: relative;
  display: flex;
  flex: none;
  align-items: center;
  margin-right: 6px;
}

.picker-button {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  height: 26px;
  padding: 0 8px;
  border-radius: var(--radius-sm);
  color: var(--titlebar-fg, var(--text-muted));
  font-size: 14px;
  transition:
    background-color 0.12s ease,
    color 0.12s ease;
}

.picker-button:hover,
.picker-button.is-open {
  background-color: var(--bg-hover);
  color: var(--text);
}

.arrow {
  transition: transform 0.12s ease;
}

.picker-button.is-open .arrow {
  transform: rotate(180deg);
}

.picker-label {
  max-width: 160px;
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.picker-menu {
  top: 32px;
  right: 0;
  min-width: 0;
  width: max-content;
}

.menu-item.is-danger {
  color: var(--danger);
}

.menu-item.is-danger .check {
  color: currentColor;
}

.menu-item.is-danger:hover {
  background-color: color-mix(in srgb, var(--danger) 14%, transparent);
}

.picker-enter-active {
  transition:
    opacity 0.22s ease-out,
    transform 0.26s cubic-bezier(0.33, 1, 0.68, 1);
}

.picker-leave-active {
  transition:
    opacity 0.15s ease-in,
    transform 0.15s ease-in;
}

.picker-enter-from,
.picker-leave-to {
  opacity: 0;
  transform: translateY(-4px);
}
</style>
