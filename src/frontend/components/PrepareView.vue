<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/PrepareView.vue (original __name: prepare, scopeId: data-v-5bfd0058)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed, ref, watch } from "vue";

const props = defineProps({
  run: {},
  progress: {},
  error: {},
});

const emit = defineEmits(["retry"]);

const isDone = computed(() => props.progress?.stage === "ready");
const hasStartedDownload = ref(false);

watch(
  () => props.progress?.stage,
  (stage) => {
    if (stage === "downloading") {
      hasStartedDownload.value = true;
    }
    if (!stage) {
      hasStartedDownload.value = false;
    }
  },
  { immediate: true },
);

const showPercent = computed(() => !props.error && !isDone.value && hasStartedDownload.value);

const statusLabel = computed(() => {
  if (props.error) {
    return props.error;
  }
  const current = props.progress;
  if (props.run === "update") {
    if (current?.stage === "downloading") {
      return `Updating to ${current.file}`;
    }
    if (current?.stage === "ready") {
      return "Restarting";
    }
    return "Checking for updates";
  }
  if (current?.stage === "ready") {
    return "Ready";
  }
  return hasStartedDownload.value ? "Downloading files" : "Checking for updates";
});

const percentLabel = computed(() => {
  const current = props.progress;
  const rawPercent = props.run === "update" ? current?.filePercent : current?.percent;
  return `${Math.round(rawPercent ?? 0)}%`;
});
</script>

<template>
  <main :class="['prep', { 'is-done': isDone && !props.error, 'is-failed': !!props.error }]">
    <div class="vignette" aria-hidden="true" />
    <section class="col">
      <svg class="spin" viewBox="0 0 32 32" width="38" height="38" aria-hidden="true">
        <circle class="ring" cx="16" cy="16" r="13.25" />
        <circle class="arc" cx="16" cy="16" r="13.25" />
        <path class="tick" d="M10.5 16.5l3.6 3.6L21.5 12.6" />
        <path class="cross" d="M11.5 11.5l9 9M20.5 11.5l-9 9" />
      </svg>
      <div class="label" role="status" aria-live="polite">
        <Transition name="roll">
          <span :key="statusLabel" class="line">{{ statusLabel }}</span>
        </Transition>
      </div>
      <div :class="['pct', { 'is-hidden': !showPercent }]">{{ percentLabel }}</div>
      <Transition name="retry">
        <button v-if="props.error" class="retry" @click="emit('retry')">Try again</button>
      </Transition>
    </section>
  </main>
</template>

<style scoped>
.prep {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: center;
  flex: 1;
  min-height: 0;
  padding: 24px;
  overflow: hidden;
  color: #f2f0f7;
}

.vignette {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  pointer-events: none;
  background: radial-gradient(ellipse 46% 40% at 50% 50%, rgba(10, 8, 18, 0.34), transparent 100%);
}

.col {
  position: relative;
  display: flex;
  flex-direction: column;
  align-items: center;
  width: 100%;
  max-width: 420px;
  margin-top: -8%;
  animation: col-in 0.22s cubic-bezier(0.33, 1, 0.68, 1);
}

@keyframes col-in {
  0% {
    opacity: 0;
    transform: translateY(6px);
  }
}

.spin {
  flex: none;
  margin-top: 8px;
  overflow: visible;
}

.spin .ring {
  fill: none;
  stroke: #ffffff38;
  stroke-width: 2.5;
}

.spin .arc {
  fill: none;
  stroke: #fff;
  stroke-width: 2.5;
  stroke-linecap: round;
  stroke-dasharray: 24 60;
  transform-origin: 50% 50%;
  animation: turn 0.9s linear infinite;
  transition: stroke-dasharray 0.35s cubic-bezier(0.2, 0.7, 0.2, 1);
}

@keyframes turn {
  to {
    transform: rotate(360deg);
  }
}

.is-done .spin .arc,
.is-failed .spin .arc {
  animation-play-state: paused;
  stroke-dasharray: 84 0;
}

.is-failed .spin .arc {
  stroke: #ffb4b4;
}

.spin .tick,
.spin .cross {
  fill: none;
  stroke: #fff;
  stroke-width: 2.5;
  stroke-linecap: round;
  stroke-linejoin: round;
  stroke-dasharray: 20;
  stroke-dashoffset: 20;
}

.spin .cross {
  stroke: #ffb4b4;
  stroke-dasharray: 13;
  stroke-dashoffset: 13;
}

.is-done .spin .tick,
.is-failed .spin .cross {
  animation: draw 0.25s cubic-bezier(0.2, 0.7, 0.2, 1) 0.2s forwards;
}

@keyframes draw {
  to {
    stroke-dashoffset: 0;
  }
}

.label {
  display: grid;
  max-width: 100%;
  margin-top: 12px;
  padding: 0 8px;
  overflow: hidden;
  font-size: 15.5px;
  font-weight: 500;
  line-height: 22px;
  text-shadow: 0 1px 3px rgba(0, 0, 0, 0.55);
}

.line {
  grid-area: 1 / 1;
  text-align: center;
  white-space: nowrap;
}

.is-failed .line {
  color: #ffb4b4;
  white-space: normal;
}

.roll-enter-active,
.roll-leave-active {
  transition:
    transform 0.3s cubic-bezier(0.2, 0.7, 0.2, 1),
    opacity 0.3s cubic-bezier(0.2, 0.7, 0.2, 1);
}

.roll-enter-from {
  opacity: 0;
  transform: translateY(100%);
}

.roll-leave-to {
  opacity: 0;
  transform: translateY(-100%);
}

.pct {
  height: 18px;
  margin-top: 6px;
  color: #d5d2e0;
  font-size: 13px;
  line-height: 18px;
  font-variant-numeric: tabular-nums;
  text-shadow: 0 1px 3px rgba(0, 0, 0, 0.55);
  transition: opacity 0.18s ease;
}

.pct.is-hidden {
  opacity: 0;
}

.retry {
  display: block;
  width: 220px;
  height: 40px;
  margin-top: 6px;
  border-radius: var(--radius-sm);
  background-color: #fff;
  color: #16161a;
  font-size: 15px;
  font-weight: 550;
  transition: background-color 0.12s ease;
}

.retry:hover {
  background-color: #e9e7f0;
}

.retry-enter-active {
  transition: opacity 0.22s ease-out 0.2s;
}

.retry-enter-from {
  opacity: 0;
}

@media (prefers-reduced-motion: reduce) {
  .col {
    animation: none;
  }
  .roll-enter-active,
  .roll-leave-active,
  .retry-enter-active,
  .pct {
    transition: none;
  }
}
</style>
