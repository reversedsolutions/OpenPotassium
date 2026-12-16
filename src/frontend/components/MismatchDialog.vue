<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/MismatchDialog.vue (original __name: mismatch_dialog, scopeId: data-v-680f5046)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed } from "vue";
import AppIcon from "./AppIcon.vue";
import { dismissMismatch, mismatch, repair, resolveMismatch } from "../state/workspace.js";

const hasInstallDir = computed(() => !!mismatch.value?.installDir);

function handleKeydown(event) {
  if (event.key === "Escape") {
    dismissMismatch();
  }
}
</script>

<template>
  <Teleport to="body">
    <Transition name="dialog" :duration="{ enter: 240, leave: 160 }">
      <div
        v-if="mismatch"
        class="backdrop"
        role="dialog"
        aria-modal="true"
        aria-labelledby="mismatch-title"
        tabindex="-1"
        @keydown="handleKeydown"
        @click.self="dismissMismatch()"
      >
        <div class="dialog">
          <header class="head">
            <span class="glyph">
              <AppIcon name="ban" :size="18" />
            </span>
            <div>
              <h2 id="mismatch-title">Channel build mismatch</h2>
              <p class="sub">This client is on a build Potassium doesn't support.</p>
            </div>
          </header>
          <div class="body">
            <template v-if="hasInstallDir">
              <p>Potassium can download the build it supports and replace this one.</p>
              <p class="note">
                Roblox has to close first. Nothing outside this folder changes.
              </p>
              <p class="path selectable private">{{ mismatch?.installDir }}</p>
            </template>
            <p v-else class="note is-warn">
              Potassium can't tell where this client is installed. Reinstall Roblox, then attach
              again.
            </p>
            <div v-if="repair.running || repair.done || repair.error" class="progress">
              <div class="bar">
                <div
                  :class="['fill', { 'is-error': repair.error }]"
                  :style="{ width: `${repair.error ? 100 : repair.percent}%` }"
                />
              </div>
              <p :class="['status', { 'is-error': repair.error }]">
                {{ repair.error || repair.label }}
              </p>
            </div>
          </div>
          <footer class="foot">
            <button
              class="chip-button"
              :disabled="repair.running"
              @click="dismissMismatch()"
            >
              {{ repair.done || repair.error ? "Close" : "Not now" }}
            </button>
            <button
              v-if="hasInstallDir && !repair.done"
              class="chip-button is-accent"
              :disabled="repair.running"
              @click="resolveMismatch()"
            >
              {{ repair.error ? "Retry" : repair.running ? "Fixing…" : "Fix it" }}
            </button>
          </footer>
        </div>
      </div>
    </Transition>
  </Teleport>
</template>

<style scoped>
.backdrop {
  position: fixed;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  z-index: 100;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 24px;
  background-color: color-mix(in srgb, var(--bg-app) 72%, transparent);
  backdrop-filter: blur(3px);
  -webkit-backdrop-filter: blur(3px);
}

.dialog {
  width: 100%;
  max-width: 440px;
  border: 1px solid var(--border-strong);
  border-radius: var(--radius-md);
  background-color: var(--bg-elevated);
  box-shadow: 0 18px 48px #00000073;
  overflow: hidden;
}

.head {
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 18px 18px 0;
}

.glyph {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 32px;
  height: 32px;
  flex: none;
  border-radius: 50%;
  background-color: color-mix(in srgb, var(--danger) 18%, transparent);
  color: var(--danger);
}

.head h2 {
  margin: 0;
  font-size: 16px;
  font-weight: 600;
}

.sub {
  margin: 3px 0 0;
  color: var(--text-muted);
  font-size: 13px;
}

.body {
  padding: 14px 18px 4px;
  font-size: 13.5px;
  line-height: 1.5;
}

.body p {
  margin: 0 0 10px;
}

.note {
  color: var(--text-muted);
  font-size: 13px;
}

.note.is-warn {
  color: var(--danger);
}

.path {
  padding: 7px 9px;
  border-radius: var(--radius-sm);
  background-color: var(--bg-app);
  color: var(--text-muted);
  font-family: var(--font-mono, monospace);
  font-size: 12px;
  word-break: break-all;
}

.progress {
  margin-top: 4px;
}

.bar {
  height: 4px;
  border-radius: 999px;
  background-color: var(--bg-app);
  overflow: hidden;
}

.fill {
  height: 100%;
  background-color: var(--accent);
  transition: width 0.2s ease;
}

.fill.is-error {
  background-color: var(--danger);
}

.status {
  margin: 7px 0 0;
  color: var(--text-muted);
  font-size: 12.5px;
}

.status.is-error {
  color: var(--danger);
}

.foot {
  display: flex;
  justify-content: flex-end;
  gap: 8px;
  padding: 14px 18px 18px;
}

.foot .chip-button {
  height: 32px;
  padding: 0 10px;
  border-radius: var(--radius-sm);
  font-size: 14px;
}

.foot .chip-button:disabled {
  cursor: default;
  opacity: 0.6;
}

.dialog-enter-active {
  transition: opacity 0.15s ease-out;
}

.dialog-leave-active {
  transition: opacity 0.14s ease-in;
}

.dialog-enter-active .dialog {
  transition:
    opacity 0.12s ease-out,
    transform 0.24s cubic-bezier(0.4, 0, 0.2, 1),
    filter 0.18s ease-out;
}

.dialog-leave-active .dialog {
  transition:
    opacity 0.1s ease-in,
    transform 0.16s cubic-bezier(0.5, 0, 0.75, 0.6),
    filter 0.14s ease-in;
}

.dialog-enter-from,
.dialog-leave-to {
  opacity: 0;
}

.dialog-enter-from .dialog {
  opacity: 0;
  transform: scale(0.94);
  filter: blur(8px);
}

.dialog-leave-to .dialog {
  opacity: 0;
  transform: scale(0.96);
  filter: blur(6px);
}

@media (prefers-reduced-motion: reduce) {
  .dialog-enter-active,
  .dialog-leave-active,
  .dialog-enter-active .dialog,
  .dialog-leave-active .dialog,
  .fill {
    transition: none;
  }
}
</style>
