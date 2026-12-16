<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/NumberField.vue (original __name: number_field, scopeId: data-v-5a6d5b59)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import AppIcon from "./AppIcon.vue";

const props = defineProps({
  modelValue: {},
  min: {},
  max: {},
  step: {
    default: 1,
  },
  ariaLabel: {},
});

const emit = defineEmits(["update:modelValue"]);

const clampValue = (value) => Math.min(props.max, Math.max(props.min, Math.round(value)));

function stepBy(delta) {
  emit("update:modelValue", clampValue(props.modelValue + delta));
}

function handleInputChange(event) {
  const inputEl = event.target;
  const parsed = Number(inputEl.value);
  const nextValue =
    inputEl.value.trim() && Number.isFinite(parsed) ? clampValue(parsed) : props.modelValue;
  emit("update:modelValue", nextValue);
  inputEl.value = String(nextValue);
}
</script>

<template>
  <div class="number-field">
    <button
      v-tooltip="'Decrease'"
      type="button"
      class="step"
      :disabled="props.modelValue <= props.min"
      @click="stepBy(-props.step)"
    >
      <AppIcon name="minus" :size="14" />
    </button>
    <input
      class="input"
      type="number"
      inputmode="numeric"
      :value="props.modelValue"
      :min="props.min"
      :max="props.max"
      :step="props.step"
      :aria-label="props.ariaLabel"
      @change="handleInputChange"
    />
    <button
      v-tooltip="'Increase'"
      type="button"
      class="step"
      :disabled="props.modelValue >= props.max"
      @click="stepBy(props.step)"
    >
      <AppIcon name="plus" :size="14" />
    </button>
  </div>
</template>

<style scoped>
.number-field {
  display: flex;
  align-items: center;
  flex: none;
  height: 32px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background-color: var(--bg-input);
  overflow: hidden;
  transition: border-color 0.12s ease;
}

.number-field:hover {
  border-color: var(--border-strong);
}

.number-field:focus-within {
  border-color: var(--accent);
}

.step {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 30px;
  height: 100%;
  flex: none;
  color: var(--text-muted);
  transition:
    background-color 0.12s ease,
    color 0.12s ease;
}

.step:hover:not(:disabled) {
  background-color: var(--bg-hover);
  color: var(--text);
}

.step:disabled {
  opacity: 0.35;
  cursor: default;
}

.input {
  width: 52px;
  height: 100%;
  border: none;
  background: none;
  color: var(--text);
  font-size: 14px;
  text-align: center;
  outline: none;
  font-variant-numeric: tabular-nums;
}

.input::-webkit-outer-spin-button,
.input::-webkit-inner-spin-button {
  -webkit-appearance: none;
  -moz-appearance: none;
  appearance: none;
  margin: 0;
}
</style>
