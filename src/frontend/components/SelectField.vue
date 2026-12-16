<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/SelectField.vue (original __name: select_field, scopeId: data-v-dcf135a4)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed, nextTick, ref } from "vue";
import AppIcon from "./AppIcon.vue";
import { useDismiss } from "../composables/useDismiss.js";

const props = defineProps({
  modelValue: {},
  options: {},
  ariaLabel: {},
  prefix: {},
});

const emit = defineEmits(["update:modelValue"]);

const root = ref();
const list = ref();
const isOpen = ref(false);
const isScrollable = ref(false);
const highlightedIndex = ref(0);

const selectedIndex = computed(() =>
  props.options.findIndex((option) => option.value === props.modelValue),
);
const selectedLabel = computed(() => props.options[selectedIndex.value]?.label ?? "");

useDismiss(root, closeDropdown);

function closeDropdown() {
  isOpen.value = false;
}

async function openDropdown() {
  isOpen.value = true;
  highlightedIndex.value = Math.max(0, selectedIndex.value);
  await nextTick();
  const listEl = list.value;
  if (!listEl) {
    return;
  }
  isScrollable.value = listEl.scrollHeight > listEl.clientHeight;
  listEl.querySelector(".is-active")?.scrollIntoView({ block: "nearest" });
}

function toggleDropdown() {
  if (isOpen.value) {
    closeDropdown();
  } else {
    openDropdown();
  }
}

function selectOption(index) {
  const option = props.options[index];
  if (option) {
    emit("update:modelValue", option.value);
  }
  closeDropdown();
  root.value?.querySelector("button")?.focus();
}

function moveHighlight(delta) {
  const count = props.options.length;
  if (!count) {
    return;
  }
  highlightedIndex.value = (highlightedIndex.value + delta + count) % count;
  list.value?.querySelector(".is-active")?.scrollIntoView({ block: "nearest" });
}

function handleTriggerKeydown(event) {
  switch (event.key) {
    case "Escape":
      if (!isOpen.value) {
        return;
      }
      closeDropdown();
      break;
    case "ArrowDown":
      if (isOpen.value) {
        moveHighlight(1);
      } else {
        openDropdown();
      }
      break;
    case "ArrowUp":
      if (isOpen.value) {
        moveHighlight(-1);
      } else {
        openDropdown();
      }
      break;
    case "Home":
      if (!isOpen.value) {
        return;
      }
      highlightedIndex.value = 0;
      break;
    case "End":
      if (!isOpen.value) {
        return;
      }
      highlightedIndex.value = props.options.length - 1;
      break;
    case "Enter":
    case " ":
      if (isOpen.value) {
        selectOption(highlightedIndex.value);
      } else {
        openDropdown();
      }
      break;
    default:
      return;
  }
  event.preventDefault();
}
</script>

<template>
  <div ref="root" class="select-field">
    <button
      type="button"
      :class="['trigger', { 'is-open': isOpen }]"
      role="combobox"
      aria-haspopup="listbox"
      :aria-expanded="isOpen"
      :aria-label="props.ariaLabel"
      @click="toggleDropdown"
      @keydown="handleTriggerKeydown"
    >
      <span v-if="props.prefix" class="prefix">{{ props.prefix }}</span>
      <span class="value">{{ selectedLabel }}</span>
      <AppIcon class="arrow" name="chevron-down" :size="14" />
    </button>
    <Transition name="drop">
      <ul v-if="isOpen" ref="list" :class="['menu list', { 'is-scrollable': isScrollable }]" role="listbox">
        <li
          v-for="(option, index) in props.options"
          :key="String(option.value)"
          :class="['option', { 'is-active': index === highlightedIndex }]"
          role="option"
          :aria-selected="index === selectedIndex"
          @click="selectOption(index)"
          @mousemove="highlightedIndex = index"
        >
          <AppIcon
            class="check"
            name="check"
            :size="14"
            :style="{ opacity: index === selectedIndex ? 1 : 0 }"
          />
          {{ option.label }}
        </li>
      </ul>
    </Transition>
  </div>
</template>

<style scoped>
.select-field {
  position: relative;
  display: flex;
  flex: none;
  min-width: 180px;
}

.trigger {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 100%;
  height: 32px;
  padding: 0 10px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background-color: var(--bg-input);
  color: var(--text);
  font-size: 14px;
  text-align: left;
  transition: border-color 0.12s ease;
}

.trigger:hover {
  border-color: var(--border-strong);
}

.trigger.is-open,
.trigger:focus-visible {
  border-color: var(--accent);
  outline: none;
}

.prefix {
  flex: none;
  color: var(--text-muted);
}

.value {
  flex: 1;
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.arrow {
  color: var(--text-muted);
  transition: transform 0.12s ease;
}

.trigger.is-open .arrow {
  transform: rotate(180deg);
}

.select-field .list {
  top: 36px;
  right: 0;
  left: auto;
  min-width: 100%;
  width: max-content;
  max-width: 320px;
  max-height: 240px;
  margin: 0;
  padding: 5px;
  overflow-y: auto;
  list-style: none;
}

.select-field .list.is-scrollable {
  padding-right: 0;
  scrollbar-gutter: stable;
}

.option {
  display: flex;
  align-items: center;
  gap: 8px;
  height: 32px;
  padding: 0 10px;
  border-radius: var(--radius-sm);
  color: var(--text);
  font-size: 14px;
  white-space: nowrap;
  cursor: pointer;
}

.option.is-active {
  background-color: var(--bg-hover);
}

.check {
  flex: none;
  color: var(--accent);
}
</style>
