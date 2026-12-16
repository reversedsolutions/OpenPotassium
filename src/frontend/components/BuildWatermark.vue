<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/BuildWatermark.vue (original __name: build_watermark, scopeId: data-v-092313fd)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction; release build compiles watermark v-if away to empty comment node)
  Pending Blocks : 0
-->
<script setup>
const showBuildWatermark = false;
</script>

<template>
  <div v-if="showBuildWatermark" class="build-mark" aria-hidden="true" />
</template>

<style scoped>
.build-mark {
  position: fixed;
  top: -50%;
  right: -50%;
  bottom: -50%;
  left: -50%;
  z-index: 900;
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(300px, 1fr));
  gap: 58px 44px;
  place-content: center;
  overflow: hidden;
  transform: rotate(-24deg);
  color: var(--text);
  font: 600 14px var(--font-ui);
  letter-spacing: 0.16em;
  text-transform: uppercase;
  white-space: nowrap;
  text-align: center;
  opacity: 0.04;
  pointer-events: none;
  -webkit-user-select: none;
  user-select: none;
}
</style>
