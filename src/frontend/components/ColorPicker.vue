<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/ColorPicker.vue (original __name: color_picker, scopeId: data-v-0c709a21)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { onBeforeUnmount, ref } from "vue";

const POPOVER_WIDTH = 216;
const POPOVER_HEIGHT = 196;

const props = defineProps({
  hex: {},
  label: {},
});

const emit = defineEmits(["pick"]);

const isOpen = ref(false);
const anchor = ref(null);
const pop = ref(null);
const position = ref({ x: 0, y: 0 });
const hue = ref(0);
const saturation = ref(0);
const brightness = ref(0);

function hexToHsv(hexColor) {
  const rgbInt = parseInt(hexColor.slice(1), 16);
  const red = ((rgbInt >> 16) & 255) / 255;
  const green = ((rgbInt >> 8) & 255) / 255;
  const blue = (rgbInt & 255) / 255;
  const maxChannel = Math.max(red, green, blue);
  const minChannel = Math.min(red, green, blue);
  const delta = maxChannel - minChannel;

  let hueDeg = 0;
  if (delta !== 0) {
    if (maxChannel === red) {
      hueDeg = ((green - blue) / delta) % 6;
    } else if (maxChannel === green) {
      hueDeg = (blue - red) / delta + 2;
    } else {
      hueDeg = (red - green) / delta + 4;
    }
    hueDeg *= 60;
    if (hueDeg < 0) {
      hueDeg += 360;
    }
  }
  return {
    h: hueDeg,
    s: maxChannel === 0 ? 0 : delta / maxChannel,
    v: maxChannel,
  };
}

function hsvToHex(hueDeg, sat, val) {
  const channelHex = (offset) => {
    const sector = (offset + hueDeg / 60) % 6;
    const channel = val - val * sat * Math.max(0, Math.min(sector, 4 - sector, 1));
    return Math.round(channel * 255)
      .toString(16)
      .padStart(2, "0");
  };
  return `#${channelHex(5)}${channelHex(3)}${channelHex(1)}`;
}

function togglePopover() {
  if (isOpen.value) {
    closePopover();
    return;
  }
  const parsed = hexToHsv(/^#[0-9a-f]{6}$/i.test(props.hex) ? props.hex : "#000000");
  hue.value = parsed.h;
  saturation.value = parsed.s;
  brightness.value = parsed.v;

  const anchorRect = anchor.value.getBoundingClientRect();
  position.value = {
    x: Math.max(8, Math.min(anchorRect.right - POPOVER_WIDTH, window.innerWidth - POPOVER_WIDTH - 8)),
    y: Math.min(anchorRect.bottom + 6, window.innerHeight - POPOVER_HEIGHT - 8),
  };
  isOpen.value = true;
  window.addEventListener("pointerdown", handleOutsidePointerDown, true);
  window.addEventListener("keydown", handleEscapeKey, true);
}

function closePopover() {
  isOpen.value = false;
  window.removeEventListener("pointerdown", handleOutsidePointerDown, true);
  window.removeEventListener("keydown", handleEscapeKey, true);
}

function handleOutsidePointerDown(event) {
  const target = event.target;
  if (pop.value?.contains(target) || anchor.value?.contains(target)) {
    return;
  }
  closePopover();
}

function handleEscapeKey(event) {
  if (event.key === "Escape") {
    event.stopPropagation();
    closePopover();
  }
}

onBeforeUnmount(closePopover);

function startSquareDrag(downEvent) {
  const rect = downEvent.currentTarget.getBoundingClientRect();
  const updateFromPointer = (moveEvent) => {
    saturation.value = Math.max(0, Math.min(1, (moveEvent.clientX - rect.left) / rect.width));
    brightness.value = Math.max(0, Math.min(1, 1 - (moveEvent.clientY - rect.top) / rect.height));
    emit("pick", hsvToHex(hue.value, saturation.value, brightness.value));
  };
  updateFromPointer(downEvent);
  const stopDrag = () => {
    window.removeEventListener("pointermove", updateFromPointer);
    window.removeEventListener("pointerup", stopDrag);
  };
  window.addEventListener("pointermove", updateFromPointer);
  window.addEventListener("pointerup", stopDrag);
}

function startHueDrag(downEvent) {
  const rect = downEvent.currentTarget.getBoundingClientRect();
  const updateFromPointer = (moveEvent) => {
    hue.value = Math.max(0, Math.min(359.9, ((moveEvent.clientX - rect.left) / rect.width) * 360));
    emit("pick", hsvToHex(hue.value, saturation.value, brightness.value));
  };
  updateFromPointer(downEvent);
  const stopDrag = () => {
    window.removeEventListener("pointermove", updateFromPointer);
    window.removeEventListener("pointerup", stopDrag);
  };
  window.addEventListener("pointermove", updateFromPointer);
  window.addEventListener("pointerup", stopDrag);
}
</script>

<template>
  <button
    ref="anchor"
    class="well"
    :style="{ background: props.hex }"
    :aria-label="props.label ? `${props.label} colour` : 'Pick a colour'"
    @click="togglePopover"
  />
  <Teleport to="body">
    <div
      v-if="isOpen"
      ref="pop"
      class="picker"
      :style="{ left: `${position.x}px`, top: `${position.y}px` }"
    >
      <div
        class="square"
        :style="{ backgroundColor: `hsl(${hue} 100% 50%)` }"
        @pointerdown.prevent="startSquareDrag"
      >
        <span
          class="thumb"
          :style="{ left: `${saturation * 100}%`, top: `${(1 - brightness) * 100}%` }"
        />
      </div>
      <div class="hue" @pointerdown.prevent="startHueDrag">
        <span class="thumb" :style="{ left: `${(hue / 360) * 100}%`, top: '50%' }" />
      </div>
      <div class="readout">{{ hsvToHex(hue, saturation, brightness) }}</div>
    </div>
  </Teleport>
</template>

<style scoped>
.well {
  width: 30px;
  height: 24px;
  flex: none;
  border: 1px solid var(--border-strong);
  border-radius: 5px;
  cursor: pointer;
}

.picker {
  position: fixed;
  z-index: 200;
  width: 216px;
  padding: 8px;
  border: 1px solid var(--border-strong);
  border-radius: 8px;
  background-color: var(--bg-elevated);
  box-shadow: var(--shadow-menu);
}

.square {
  position: relative;
  height: 130px;
  border-radius: 5px;
  background-image:
    linear-gradient(to top, #000, transparent), linear-gradient(to right, #fff, transparent);
  cursor: crosshair;
  touch-action: none;
}

.hue {
  position: relative;
  height: 12px;
  margin-top: 8px;
  border-radius: 6px;
  background: linear-gradient(90deg, red, #ff0 17%, #0f0 33%, #0ff, #00f 67%, #f0f 83%, red);
  cursor: ew-resize;
  touch-action: none;
}

.thumb {
  position: absolute;
  width: 12px;
  height: 12px;
  border: 2px solid #fff;
  border-radius: 50%;
  box-shadow: 0 0 0 1px #0000008c;
  transform: translate(-50%, -50%);
  pointer-events: none;
}

.readout {
  margin-top: 8px;
  color: var(--text-muted);
  font-family: var(--font-mono);
  font-size: 11.5px;
  text-align: center;
}
</style>
