<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/ThemeRain.vue (original __name: theme_rain, scopeId: data-v-2293201c)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed } from "vue";
import sirmemeImg from "../assets/sirmeme.png";
import { resolvedTheme } from "../state/settings.js";

const DROP_COUNT = 20;

const randomRange = (min, max) => min + Math.random() * (max - min);

const drops = Array.from({ length: DROP_COUNT }, () => ({
  left: randomRange(-4, 100),
  size: randomRange(20, 40),
  duration: randomRange(30, 75),
  delay: -randomRange(0, 75),
  opacity: randomRange(0.3, 0.8),
  drift: randomRange(-40, 40),
  spin: randomRange(-25, 25),
}));

const isActive = computed(() => resolvedTheme.value === "sirmeme");
</script>

<template>
  <div v-if="isActive" class="rain" aria-hidden="true">
    <img
      v-for="(drop, index) in drops"
      :key="index"
      class="drop"
      :src="sirmemeImg"
      alt=""
      :style="{
        left: `${drop.left}%`,
        width: `${drop.size}px`,
        opacity: drop.opacity,
        animationDuration: `${drop.duration}s`,
        animationDelay: `${drop.delay}s`,
        '--drift': `${drop.drift}px`,
        '--spin': `${drop.spin}deg`,
      }"
    />
  </div>
</template>

<style scoped>
.rain {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  z-index: 3;
  overflow: hidden;
  pointer-events: none;
  opacity: 0.16;
}

.drop {
  position: absolute;
  top: 0;
  height: auto;
  animation-name: fall;
  animation-timing-function: linear;
  animation-iteration-count: infinite;
  will-change: transform;
}

@keyframes fall {
  0% {
    transform: translate3d(0, -20vh, 0) rotate(0);
  }
  to {
    transform: translate3d(var(--drift), 120vh, 0) rotate(var(--spin));
  }
}
</style>
