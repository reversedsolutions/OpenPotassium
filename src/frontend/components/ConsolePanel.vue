<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/ConsolePanel.vue (original __name: console_panel, scopeId: data-v-b9c2c03b)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed, nextTick, reactive, ref, watch } from "vue";
import AppIcon from "./AppIcon.vue";
import { useDismiss } from "../composables/useDismiss.js";
import { diagnosticsCounts, diagnosticsList, revealDiagnostic } from "../editor/luauLsp.js";
import { settings } from "../state/settings.js";
import { clearLog, layout, logLines } from "../state/workspace.js";

const FILTER_MENU_ESTIMATED_HEIGHT = 142;

const props = defineProps({
  dragging: {
    type: Boolean,
  },
});

const searchQuery = ref("");
const body = ref();
const activeView = ref("console");

const consoleTabs = [
  { id: "console", label: "Console" },
  { id: "problems", label: "Problems" },
];

function switchView(viewId) {
  activeView.value = viewId;
  searchQuery.value = "";
  layout.panelCollapsed = false;
}

const logLevelFilters = [
  { id: "info", label: "Output" },
  { id: "warn", label: "Warnings" },
  { id: "error", label: "Errors" },
  { id: "system", label: "System" },
];

const hiddenLevels = reactive(new Set());
const filterMenuOpen = ref(false);
const filterEl = ref();
const filterMenuStyle = ref({});

useDismiss(filterEl, () => {
  filterMenuOpen.value = false;
});

function toggleFilterMenu() {
  if (filterMenuOpen.value) {
    filterMenuOpen.value = false;
    return;
  }
  const rect = filterEl.value?.getBoundingClientRect();
  if (rect) {
    const rightPx = `${window.innerWidth - rect.right}px`;
    const fitsBelow = rect.bottom + 4 + FILTER_MENU_ESTIMATED_HEIGHT <= window.innerHeight;
    filterMenuStyle.value = fitsBelow
      ? { top: `${rect.bottom + 4}px`, right: rightPx }
      : { bottom: `${window.innerHeight - rect.top + 4}px`, right: rightPx };
  }
  filterMenuOpen.value = true;
}

function toggleLevelFilter(levelId) {
  if (hiddenLevels.has(levelId)) {
    hiddenLevels.delete(levelId);
  } else {
    hiddenLevels.add(levelId);
  }
}

const filteredLogLines = computed(() => {
  const query = searchQuery.value.trim().toLowerCase();
  return logLines.filter(
    (line) => !hiddenLevels.has(line.level) && (!query || line.text.toLowerCase().includes(query)),
  );
});

const filteredDiagnostics = computed(() => {
  const query = searchQuery.value.trim().toLowerCase();
  return query
    ? diagnosticsList.filter((problem) => problem.message.toLowerCase().includes(query))
    : diagnosticsList;
});

const totalProblemsCount = computed(() => diagnosticsCounts.errors + diagnosticsCounts.warnings);

const collapsedSummary = computed(() => {
  if (activeView.value === "problems") {
    return `${totalProblemsCount.value} ${totalProblemsCount.value === 1 ? "problem" : "problems"}`;
  }
  const count = logLines.length;
  return `${count} ${count === 1 ? "line" : "lines"}`;
});

const searchPlaceholder = computed(() =>
  activeView.value === "problems" ? "Filter problems" : "Search output",
);

function isPinnedToBottom() {
  const el = body.value;
  return el ? el.scrollHeight - el.scrollTop - el.clientHeight < 24 : true;
}

function scrollBodyToBottom(el) {
  el.scrollTop = el.scrollHeight;
}

watch(
  () => logLines[logLines.length - 1]?.id,
  async () => {
    const shouldStick = isPinnedToBottom();
    await nextTick();
    if (shouldStick && body.value) {
      scrollBodyToBottom(body.value);
    }
  },
);

watch(
  () => layout.panelCollapsed,
  async (collapsed) => {
    if (!collapsed) {
      await nextTick();
      if (body.value) {
        scrollBodyToBottom(body.value);
      }
    }
  },
);
</script>

<template>
  <section :class="['console', { 'is-static': props.dragging || !layout.panelAnimate }]">
    <header class="head">
      <nav class="tabs" aria-label="Console views">
        <button
          v-for="tab in consoleTabs"
          :key="tab.id"
          :class="['tab', { 'is-on': activeView === tab.id }]"
          @click="switchView(tab.id)"
        >
          {{ tab.label }}
          <span
            v-if="tab.id === 'problems' && totalProblemsCount"
            :class="['badge', { 'is-error': diagnosticsCounts.errors > 0 }]"
          >
            {{ totalProblemsCount }}
          </span>
        </button>
      </nav>
      <span v-if="layout.panelCollapsed" class="summary">{{ collapsedSummary }}</span>
      <div v-if="!layout.panelCollapsed" class="search">
        <AppIcon class="search-glyph" name="search" :size="14" />
        <input
          v-model="searchQuery"
          class="search-input"
          :placeholder="searchPlaceholder"
          spellcheck="false"
        />
      </div>
      <div class="actions">
        <button
          v-if="!layout.panelCollapsed && activeView !== 'problems'"
          v-tooltip="'Clear console'"
          class="icon-button"
          @click="clearLog()"
        >
          <AppIcon name="eraser" :size="16" />
        </button>
        <div
          v-if="!layout.panelCollapsed && activeView !== 'problems'"
          ref="filterEl"
          class="filter"
        >
          <button
            v-tooltip="'Filter output'"
            :class="['icon-button', { 'is-on': filterMenuOpen || hiddenLevels.size > 0 }]"
            @click="toggleFilterMenu()"
          >
            <AppIcon name="settings-2" :size="16" />
          </button>
          <Transition name="drop">
            <div v-if="filterMenuOpen" class="menu filter-menu" :style="filterMenuStyle">
              <button
                v-for="filter in logLevelFilters"
                :key="filter.id"
                class="menu-item"
                @click="toggleLevelFilter(filter.id)"
              >
                <AppIcon
                  class="check"
                  name="check"
                  :size="14"
                  :style="{ opacity: hiddenLevels.has(filter.id) ? 0 : 1 }"
                />
                {{ filter.label }}
              </button>
            </div>
          </Transition>
        </div>
        <button
          v-tooltip="layout.panelCollapsed ? 'Expand console' : 'Collapse console'"
          class="icon-button"
          @click="layout.panelCollapsed = !layout.panelCollapsed"
        >
          <AppIcon
            :class="['chevron', { 'is-collapsed': layout.panelCollapsed }]"
            name="chevron-down"
            :size="16"
          />
        </button>
        <button
          v-tooltip="'Hide console (Ctrl+`)'"
          class="icon-button"
          @click="layout.panel = false"
        >
          <AppIcon name="x" :size="16" />
        </button>
      </div>
    </header>
    <div v-if="activeView === 'problems'" v-show="!layout.panelCollapsed" class="body problems">
      <p v-if="!filteredDiagnostics.length" class="empty">
        {{ diagnosticsList.length ? "no problems match your filter" : "no problems" }}
      </p>
      <button
        v-for="(problem, index) in filteredDiagnostics"
        :key="index"
        :class="['problem', `is-${problem.severity}`]"
        @click="revealDiagnostic(problem)"
      >
        <AppIcon
          :name="problem.severity === 'error' ? 'circle-x' : 'triangle-alert'"
          :size="15"
        />
        <span class="message">{{ problem.message }}</span>
        <span class="where">Ln {{ problem.line }}, Col {{ problem.column }}</span>
      </button>
    </div>
    <div v-else v-show="!layout.panelCollapsed" ref="body" class="body selectable">
      <p v-if="!filteredLogLines.length && logLines.length" class="empty">
        {{
          searchQuery.trim() ? "no output matches your search" : "no output matches your filter"
        }}
      </p>
      <div v-else-if="!filteredLogLines.length" class="idle" aria-label="No output yet">
        <div class="bars" aria-hidden="true">
          <span class="bar" style="width: 42%" />
          <span class="bar" style="width: 28%" />
          <span class="bar" style="width: 36%" />
          <span class="bar" style="width: 22%" />
        </div>
        <span class="idle-label">Output appears here</span>
      </div>
      <p
        v-for="line in filteredLogLines"
        :key="line.id"
        :class="['line', `is-${line.level}`]"
      >
        <span v-if="settings.consoleTimestamps" class="time">{{ line.time }}</span>
        <span class="text">{{ line.text }}</span>
      </p>
    </div>
  </section>
</template>

<style scoped>
.console {
  display: flex;
  flex-direction: column;
  flex: none;
  min-height: 0;
  overflow: hidden;
  background-color: var(--bg-panel);
  transition: height 0.14s ease;
}

.console.is-static {
  transition: none;
}

.head {
  display: flex;
  align-items: center;
  gap: 10px;
  flex: none;
  height: var(--panel-header-height);
  padding: 0 8px 0 13px;
  color: var(--text-muted);
}

.tabs {
  display: flex;
  align-items: stretch;
  align-self: stretch;
  flex: none;
  margin-left: -8px;
}

.tab {
  display: flex;
  align-items: center;
  padding: 0 9px 0 10px;
  color: var(--text-muted);
  font-size: 12px;
  font-weight: 600;
  letter-spacing: 1px;
  text-transform: uppercase;
  white-space: nowrap;
  transition: color 0.1s ease;
}

.tab:hover,
.tab.is-on {
  color: var(--text);
}

.tab.is-on {
  background-image: linear-gradient(
    color-mix(in srgb, var(--text) 50%, transparent),
    color-mix(in srgb, var(--text) 50%, transparent)
  );
  background-size: calc(100% - 20px) 1px;
  background-position: 10px calc(100% - 5px);
  background-repeat: no-repeat;
}

.badge {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  min-width: 16px;
  height: 16px;
  margin-left: 4px;
  padding: 0 5px;
  border-radius: 999px;
  background-color: var(--bg-active);
  color: var(--text);
  font-size: 11px;
  letter-spacing: 0;
}

.badge.is-error {
  background-color: color-mix(in srgb, var(--danger) 18%, transparent);
  color: var(--danger);
}

.body.problems {
  padding: 4px 6px 4px 8px;
  font-family: var(--font-ui);
  font-size: 13px;
  line-height: 20px;
}

.problem {
  display: flex;
  align-items: center;
  gap: 8px;
  width: 100%;
  padding: 3px 7px;
  border-radius: var(--radius-sm);
  color: var(--text);
  text-align: left;
}

.problem:hover {
  background-color: var(--bg-hover);
}

.problem svg {
  flex: none;
  color: var(--warn);
}

.problem.is-error svg {
  color: var(--danger);
}

.problem .message {
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.problem .where {
  flex: none;
  margin-left: auto;
  color: var(--text-faint);
  font-size: 12px;
  font-variant-numeric: tabular-nums;
}

.body.problems .empty {
  padding: 0 7px;
  font-family: var(--font-console);
  font-size: 13.5px;
  line-height: 24px;
}

.chevron {
  transition: transform 0.18s ease;
}

.chevron.is-collapsed {
  transform: rotate(180deg);
}

.actions {
  display: flex;
  align-items: center;
  gap: 1px;
  flex: none;
}

.summary {
  margin-left: auto;
  color: var(--text-faint);
  font-size: 12.5px;
}

.search {
  position: relative;
  display: flex;
  align-items: center;
  flex: none;
  width: 190px;
  margin-left: auto;
}

.search-glyph {
  position: absolute;
  left: 9px;
  color: var(--text-faint);
  pointer-events: none;
}

.search-input {
  width: 100%;
  height: 28px;
  padding: 0 10px 0 29px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background-color: var(--bg-input);
  font-size: 13px;
  outline: none;
}

.search-input::placeholder {
  color: var(--text-faint);
}

.search-input:focus {
  border-color: var(--accent);
}

.icon-button {
  width: 26px;
  height: 26px;
}

.filter {
  display: flex;
}

.filter-menu {
  position: fixed;
  min-width: 150px;
  width: max-content;
}

.body {
  flex: 1;
  min-height: 0;
  overflow-y: auto;
  scrollbar-gutter: stable;
  padding: 1px 13px 4px 15px;
  font-family: var(--font-console);
  font-size: 13.5px;
  line-height: 24px;
}

.empty {
  margin: 0;
  color: var(--text-faint);
  opacity: 0.75;
}

.line {
  margin: 0;
  white-space: pre-wrap;
  word-break: break-word;
}

.idle {
  display: grid;
  margin: 6px 0;
  font-family: var(--font-ui);
}

.bars {
  grid-area: 1 / 1;
  display: flex;
  flex-direction: column;
  gap: 16px;
  padding: 4px 0;
}

.bar {
  height: 8px;
  border-radius: 4px;
  background-color: color-mix(in srgb, var(--text) 5%, transparent);
}

.idle-label {
  grid-area: 1 / 1;
  place-self: center;
  padding: 4px 10px;
  background-color: var(--bg-panel);
  color: var(--text-faint);
  font-size: 13px;
  line-height: 20px;
}

.time {
  margin-right: 12px;
  color: var(--text-faint);
  font-variant-numeric: tabular-nums;
}

.line.is-info .text {
  color: var(--text);
}

.line.is-system .text {
  color: var(--text-muted);
}

.line.is-warn .text {
  color: var(--warn);
}

.line.is-error .text {
  color: var(--danger);
}
</style>
