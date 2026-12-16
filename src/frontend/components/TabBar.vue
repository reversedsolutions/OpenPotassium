<script setup>
import { computed, nextTick, onMounted, reactive, ref, watch } from "vue";
import AppIcon from "./AppIcon.vue";
import { useDismiss } from "../composables/useDismiss.js";
import { isMarkdownTab, isMoonscriptTab } from "../editor/languages.js";
import {
  ALL_CLIENTS,
  activateTab,
  activeTabId,
  activeTabRuns,
  attach,
  attaching,
  clients,
  closeAllTabs,
  closeOtherTabs,
  closeTab,
  layout,
  moveTabBefore,
  newUntitled,
  renameNode,
  runActiveTab,
  runTab,
  saveTab,
  tabs,
  togglePin,
} from "../state/workspace.js";

const SCROLL_EASING = 0.2;
const TAB_SCROLL_STORAGE_KEY = "potassium.tabScroll";

const kindGlyphs = {
  start: "star",
  explore: "globe",
  chat: "sparkles",
  notes: "zap",
};

function tabGlyph(tab) {
  if (tab.kind !== "file") {
    return kindGlyphs[tab.kind];
  }
  return isMoonscriptTab(tab) ? "moon" : "file-code";
}

let targetScrollLeft = 0;
let scrollRafId = 0;

function animateScroll(stripEl) {
  if (!stripEl.isConnected) {
    scrollRafId = 0;
    return;
  }
  const delta = targetScrollLeft - stripEl.scrollLeft;
  if (Math.abs(delta) < 1) {
    stripEl.scrollLeft = targetScrollLeft;
    scrollRafId = 0;
    return;
  }
  const step = delta * SCROLL_EASING;
  const previous = stripEl.scrollLeft;
  stripEl.scrollLeft += Math.abs(step) < 1 ? Math.sign(step) : step;
  if (stripEl.scrollLeft === previous) {
    scrollRafId = 0;
    return;
  }
  scrollRafId = requestAnimationFrame(() => animateScroll(stripEl));
}

function clampScrollTarget(stripEl, desired, movingRight) {
  const maxScroll = Math.max(0, stripEl.scrollWidth - stripEl.clientWidth);
  const clamped = Math.min(maxScroll, Math.max(0, desired));
  const newTabBtn = stripEl.querySelector(".new-tab");
  if (!newTabBtn) {
    return clamped;
  }
  const beforeNewTab = Math.max(0, newTabBtn.offsetLeft - stripEl.clientWidth);
  if (clamped <= beforeNewTab || clamped >= maxScroll) {
    return clamped;
  }
  return movingRight ? maxScroll : beforeNewTab;
}

function handleStripWheel(event) {
  const stripEl = event.currentTarget;
  if (
    stripEl.scrollWidth - stripEl.clientWidth <= 0 ||
    Math.abs(event.deltaX) > Math.abs(event.deltaY)
  ) {
    return;
  }
  event.preventDefault();
  const baseScroll = scrollRafId ? targetScrollLeft : stripEl.scrollLeft;
  smoothScrollTo(stripEl, baseScroll + event.deltaY);
}

function lockLeavingPosition(el) {
  const left = el.offsetLeft;
  const top = el.offsetTop;
  el.style.position = "absolute";
  el.style.left = `${left}px`;
  el.style.top = `${top}px`;
  el.style.margin = "0";
}

function clearTransitionPosition(el) {
  el.style.position = "";
  el.style.left = "";
  el.style.top = "";
  el.style.margin = "";
}

const bar = ref();
let saveScrollTimer;

function handleStripScroll(event) {
  const stripEl = event.currentTarget;
  clearTimeout(saveScrollTimer);
  saveScrollTimer = setTimeout(() => {
    try {
      localStorage.setItem(TAB_SCROLL_STORAGE_KEY, String(Math.round(stripEl.scrollLeft)));
    } catch {}
  }, 200);
}

onMounted(async () => {
  await nextTick();
  const stripEl = bar.value?.querySelector(".strip");
  if (!stripEl) {
    return;
  }
  const saved = Number(localStorage.getItem(TAB_SCROLL_STORAGE_KEY));
  if (Number.isFinite(saved) && saved > 0) {
    stripEl.scrollLeft = saved;
  }
});

function smoothScrollTo(stripEl, desired) {
  const current = scrollRafId ? targetScrollLeft : stripEl.scrollLeft;
  targetScrollLeft = clampScrollTarget(stripEl, desired, desired > current);
  if (!scrollRafId) {
    animateScroll(stripEl);
  }
}

function revealActiveTab() {
  const stripEl = bar.value?.querySelector(".strip");
  const activeEl = stripEl?.querySelector(".tab.is-active");
  if (!stripEl || !activeEl) {
    return;
  }
  const left = activeEl.offsetLeft;
  const right = left + activeEl.offsetWidth;
  const current = scrollRafId ? targetScrollLeft : stripEl.scrollLeft;
  if (left < current) {
    smoothScrollTo(stripEl, left);
  } else if (right > current + stripEl.clientWidth) {
    const tabEls = stripEl.querySelectorAll(".tab");
    const isLastTab = tabEls[tabEls.length - 1] === activeEl;
    smoothScrollTo(stripEl, isLastTab ? stripEl.scrollWidth : right - stripEl.clientWidth);
  }
}

watch([activeTabId, () => tabs.length], () => void nextTick(revealActiveTab));

const menuEl = ref();
const contextMenu = reactive({
  open: false,
  tabId: "",
  x: 0,
  y: 0,
});

useDismiss(menuEl, () => {
  contextMenu.open = false;
});

const menuTab = computed(() => tabs.find((tab) => tab.id === contextMenu.tabId));

const menuTabCanRun = computed(() => {
  const tab = menuTab.value;
  return !!tab && tab.kind === "file" && !isMarkdownTab(tab);
});

const menuTabHasActionsAfterClose = computed(() => menuTab.value?.kind !== "start");

const otherClosableCount = computed(
  () => tabs.filter((tab) => tab.id !== contextMenu.tabId && tab.closable && !tab.pinned).length,
);

const renamingTabId = ref("");
const renameDraft = ref("");

const menuTabCanRename = computed(() => menuTab.value?.kind === "file");

function startRenamingTab(tabId) {
  const tab = tabs.find((item) => item.id === tabId);
  if (!tab || tab.kind !== "file") {
    return;
  }
  activateTab(tabId);
  renamingTabId.value = tabId;
  renameDraft.value = tab.title;
}

let focusedRenameTabId = "";

function bindRenameInput(el) {
  if (el === null) {
    focusedRenameTabId = "";
    return;
  }
  if (!(el instanceof HTMLInputElement) || focusedRenameTabId === renamingTabId.value) {
    return;
  }
  focusedRenameTabId = renamingTabId.value;
  el.value = renameDraft.value;
  el.focus();
  const dotIndex = el.value.lastIndexOf(".");
  el.setSelectionRange(0, dotIndex > 0 ? dotIndex : el.value.length);
}

function commitRename(tab) {
  if (renamingTabId.value !== tab.id) {
    return;
  }
  const nextTitle = renameDraft.value.trim();
  renamingTabId.value = "";
  if (!nextTitle || nextTitle === tab.title) {
    return;
  }
  if (tab.section && tab.path) {
    renameNode(`${tab.section}:${tab.path}`, nextTitle);
  } else {
    tab.title = nextTitle;
  }
}

function openContextMenu(tabId, event) {
  contextMenu.tabId = tabId;
  contextMenu.x = event.clientX;
  contextMenu.y = event.clientY;
  contextMenu.open = true;
  nextTick(() => {
    const el = menuEl.value;
    if (!el) {
      return;
    }
    const rect = el.getBoundingClientRect();
    if (rect.right > window.innerWidth - 6) {
      contextMenu.x -= rect.right - window.innerWidth + 6;
    }
    if (rect.bottom > window.innerHeight - 6) {
      contextMenu.y -= rect.height + 4;
    }
  });
}

function runMenuAction(action) {
  action();
  contextMenu.open = false;
}

const draggingTabId = ref("");
let pendingDragTabId = "";
let dragOriginX = 0;
let lastPointerX = 0;
let isReordering = false;

function handleTabPointerDown(tabId, event) {
  if (event.button !== 0 || event.target.closest(".tab-close")) {
    return;
  }
  pendingDragTabId = tabId;
  dragOriginX = event.clientX;
  lastPointerX = event.clientX;
  window.addEventListener("pointermove", handleTabPointerMove);
  window.addEventListener("pointerup", handleTabPointerEnd, { once: true });
  window.addEventListener("pointercancel", handleTabPointerEnd, { once: true });
}

function handleTabPointerMove(event) {
  if (!pendingDragTabId || (!draggingTabId.value && Math.abs(event.clientX - dragOriginX) < 4)) {
    return;
  }
  draggingTabId.value = pendingDragTabId;
  const direction = Math.sign(event.clientX - lastPointerX);
  lastPointerX = event.clientX;
  if (isReordering) {
    return;
  }
  const stripEl = bar.value?.querySelector(".strip");
  if (!stripEl) {
    return;
  }
  const stripOriginX = stripEl.getBoundingClientRect().left - stripEl.scrollLeft;
  const pointerStripX = event.clientX - stripOriginX;
  const targetEl = [...stripEl.querySelectorAll(".tab")].find(
    (tabEl) =>
      pointerStripX >= tabEl.offsetLeft && pointerStripX < tabEl.offsetLeft + tabEl.offsetWidth,
  );
  const targetTabId = targetEl?.dataset.tabId;
  if (!targetEl || !targetTabId || targetTabId === pendingDragTabId) {
    return;
  }
  const midpoint = targetEl.offsetLeft + targetEl.offsetWidth / 2;
  if ((direction > 0 && pointerStripX < midpoint) || (direction < 0 && pointerStripX > midpoint)) {
    return;
  }
  isReordering = true;
  moveTabBefore(pendingDragTabId, targetTabId);
  nextTick(() => {
    isReordering = false;
  });
}

function handleTabPointerEnd() {
  window.removeEventListener("pointermove", handleTabPointerMove);
  pendingDragTabId = "";
  draggingTabId.value = "";
  isReordering = false;
}
</script>

<template>
  <div ref="bar" class="tab-bar">
    <div :class="['reveal', { 'is-shown': !layout.sidebar }]">
      <button
        v-tooltip="'Show explorer (Ctrl+B)'"
        class="icon-button"
        :tabindex="layout.sidebar ? -1 : 0"
        :aria-hidden="layout.sidebar"
        @click="layout.sidebar = true"
      >
        <AppIcon name="panels" :size="16" />
      </button>
    </div>
    <TransitionGroup
      tag="div"
      name="tab"
      class="strip"
      role="tablist"
      @wheel="handleStripWheel"
      @scroll="handleStripScroll"
    >
      <div
        v-for="tab in tabs"
        :key="tab.id"
        :class="[
          'tab',
          {
            'is-active': tab.id === activeTabId,
            'no-close': !tab.closable || tab.pinned,
            'is-dragging': tab.id === draggingTabId,
          },
        ]"
        role="tab"
        :aria-selected="tab.id === activeTabId"
        tabindex="0"
        :data-tab-id="tab.id"
        :data-kind="tab.kind"
        @click="activateTab(tab.id)"
        @keydown.enter="activateTab(tab.id)"
        @auxclick.middle="closeTab(tab.id)"
        @contextmenu.prevent="openContextMenu(tab.id, $event)"
        @pointerdown="handleTabPointerDown(tab.id, $event)"
      >
        <AppIcon v-if="tab.pinned" class="tab-glyph" name="pin" :size="14" />
        <AppIcon v-else class="tab-glyph" :name="tabGlyph(tab)" :size="16" />
        <input
          v-if="renamingTabId === tab.id"
          :ref="bindRenameInput"
          v-model="renameDraft"
          class="tab-rename"
          @click.stop
          @pointerdown.stop
          @blur="commitRename(tab)"
          @keydown.enter.stop.prevent="commitRename(tab)"
          @keydown.esc.stop.prevent="renamingTabId = ''"
        />
        <span v-else class="tab-title">{{ tab.title }}</span>
        <button
          v-if="tab.closable"
          v-tooltip="tab.dirty ? 'Unsaved changes' : 'Close'"
          :class="['tab-close', { 'is-dirty': tab.dirty }]"
          @click.stop="closeTab(tab.id)"
        >
          <AppIcon v-if="tab.dirty" class="dirty-dot" name="dot" :size="9" filled />
          <AppIcon class="close-x" name="x" :size="14" />
          <AppIcon class="close-circle" name="close-disc" :size="14" filled />
        </button>
      </div>
      <button
        key="new-tab"
        v-tooltip="'New script (Ctrl+N)'"
        class="new-tab icon-button"
        @click="newUntitled()"
      >
        <AppIcon name="plus" :size="16" />
      </button>
    </TransitionGroup>
    <Transition name="drop">
      <div
        v-if="contextMenu.open"
        ref="menuEl"
        class="menu context-menu"
        :style="{ left: `${contextMenu.x}px`, top: `${contextMenu.y}px` }"
      >
        <button
          v-if="menuTab?.closable"
          class="menu-item"
          @click="runMenuAction(() => closeTab(contextMenu.tabId))"
        >
          <AppIcon name="x" :size="16" />
          Close
        </button>
        <button
          v-if="otherClosableCount"
          class="menu-item"
          @click="runMenuAction(() => closeOtherTabs(contextMenu.tabId))"
        >
          <AppIcon name="list-x" :size="16" />
          Close others
        </button>
        <button class="menu-item" @click="runMenuAction(closeAllTabs)">
          <AppIcon name="square-x" :size="16" />
          Close all
        </button>
        <div v-if="menuTabHasActionsAfterClose" class="menu-separator" />
        <template v-if="menuTabCanRun">
          <button class="menu-item" @click="runMenuAction(() => runTab(contextMenu.tabId))">
            <AppIcon name="play" :size="16" filled />
            Execute
          </button>
          <template v-if="clients.length > 1">
            <button
              class="menu-item"
              @click="runMenuAction(() => runTab(contextMenu.tabId, ALL_CLIENTS))"
            >
              <AppIcon name="display" :size="16" />
              Execute on all clients
            </button>
            <button
              v-for="client in clients"
              :key="client"
              class="menu-item"
              @click="runMenuAction(() => runTab(contextMenu.tabId, client))"
            >
              <AppIcon name="display" :size="16" />
              Execute on {{ client }}
            </button>
          </template>
          <div class="menu-separator" />
        </template>
        <button
          v-if="menuTab?.kind !== 'start'"
          class="menu-item"
          @click="runMenuAction(() => togglePin(contextMenu.tabId))"
        >
          <AppIcon name="pin" :size="16" />
          {{ menuTab?.pinned ? "Unpin" : "Pin" }}
        </button>
        <button
          v-if="menuTab?.kind === 'file'"
          class="menu-item"
          @click="runMenuAction(() => saveTab(contextMenu.tabId))"
        >
          <AppIcon name="save" :size="16" />
          Save
        </button>
        <button
          v-if="menuTabCanRename"
          class="menu-item"
          @click="runMenuAction(() => startRenamingTab(contextMenu.tabId))"
        >
          <AppIcon name="pencil" :size="16" />
          Rename
        </button>
      </div>
    </Transition>
    <div class="actions">
      <Transition
        name="run"
        @before-enter="clearTransitionPosition"
        @before-leave="lockLeavingPosition"
      >
        <button
          v-if="activeTabRuns"
          v-tooltip="'Run script (Ctrl+Enter)'"
          class="chip-button is-accent"
          @click="runActiveTab()"
        >
          <AppIcon name="play" :size="13" filled />
          Run
        </button>
      </Transition>
      <button
        v-tooltip="attaching ? 'Injecting…' : 'Attach to running clients'"
        class="chip-button attach"
        :disabled="attaching"
        @click="attach()"
      >
        <span class="glyph-swap" aria-hidden="true">
          <AppIcon
            :class="['swap-item', { 'is-shown': !attaching }]"
            name="attach"
            :size="16"
          />
          <span :class="['spinner swap-item', { 'is-shown': attaching }]" />
        </span>
        Attach
      </button>
    </div>
  </div>
</template>

<style scoped>
.tab-bar {
  position: relative;
  display: flex;
  align-items: center;
  gap: 0;
  flex: none;
  height: 44px;
  padding-right: 6px;
  background-color: var(--bg-chrome);
  box-shadow: inset 0 -1px 0 var(--border);
}

.tab-bar:after {
  content: "";
  position: absolute;
  right: 0;
  bottom: 0;
  left: 0;
  z-index: 1;
  height: 1px;
  background-color: var(--tab-underline-front, transparent);
  pointer-events: none;
}

.strip {
  position: relative;
  display: flex;
  align-items: stretch;
  flex: 1;
  min-width: 0;
  height: 100%;
  overflow-x: auto;
  scrollbar-width: none;
}

.strip::-webkit-scrollbar {
  height: 0;
}

.tab {
  position: relative;
  display: flex;
  align-items: center;
  gap: 8px;
  flex: none;
  max-width: 220px;
  padding: 0 10px 0 13px;
  color: var(--text-muted);
  font-size: 14px;
  cursor: pointer;
  outline: none;
  -webkit-user-select: none;
  user-select: none;
  transition:
    background-color 0.15s ease,
    color 0.15s ease,
    box-shadow 0.15s ease;
}

.tab.is-dragging {
  opacity: 0.7;
  cursor: grabbing;
}

.menu {
  position: fixed;
}

.tab:hover {
  background-color: var(--bg-hover);
}

.tab.no-close {
  padding-right: 16px;
}

.tab:after {
  content: "";
  position: absolute;
  top: 0;
  right: 0;
  bottom: 1px;
  width: var(--tab-divider-width, 1px);
  background-color: var(--border);
}

.tab.is-active {
  background-color: var(--tab-active-bg, var(--bg-editor));
  color: var(--text);
  background-image: linear-gradient(var(--tab-rule), var(--tab-rule));
  background-repeat: no-repeat;
  background-position: top left;
  background-size: calc(100% - var(--tab-divider-width, 1px)) 2px;
}

.tab.is-active:before {
  content: "";
  position: absolute;
  left: calc(0px - var(--tab-divider-width, 1px));
  bottom: 0;
  width: var(--tab-divider-width, 1px);
  height: 1px;
  background-color: var(--bg-chrome);
  pointer-events: none;
}

.tab:focus-visible {
  box-shadow: inset 0 0 0 1px var(--accent);
}

.tab-glyph {
  color: var(--text-faint);
}

.tab.is-active .tab-glyph {
  color: var(--tab-glyph);
}

.tab-title {
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.tab-rename {
  width: 100%;
  min-width: 0;
  height: 22px;
  padding: 0 4px;
  border: 1px solid var(--accent);
  border-radius: 3px;
  background-color: var(--bg-input);
  color: var(--text);
  font-family: inherit;
  font-size: inherit;
  outline: none;
}

.tab-pin {
  color: var(--text-faint);
}

.tab-close {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  position: relative;
  width: 22px;
  height: 22px;
  flex: none;
  border-radius: var(--radius-sm);
  color: var(--text-muted);
}

.tab-close:hover {
  background-color: var(--bg-active);
  color: var(--text);
}

.dirty-dot {
  color: color-mix(in srgb, var(--tab-accent) 55%, var(--text-muted));
}

.close-circle,
.tab-close.is-dirty .close-x {
  display: none;
}

.tab-close.is-dirty:hover .close-x {
  display: block;
}

.tab-close.is-dirty:hover .dirty-dot {
  display: none;
}

.new-tab {
  align-self: center;
  margin-left: 6px;
  margin-right: 2px;
  width: 28px;
  height: 28px;
}

.actions {
  display: flex;
  align-items: center;
  gap: 6px;
  flex: none;
  margin-left: 4px;
}

.reveal {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: center;
  align-self: stretch;
  flex: none;
  width: 0;
  opacity: 0;
  overflow: hidden;
  pointer-events: none;
  transition:
    width 0.14s ease,
    opacity 0.14s ease;
}

.reveal:after {
  content: "";
  position: absolute;
  top: 0;
  right: 0;
  bottom: 1px;
  width: 1px;
  background-color: var(--border);
}

.reveal:has(+ .strip > .tab.is-active:first-child):before {
  content: "";
  position: absolute;
  right: 0;
  bottom: 0;
  width: 1px;
  height: 1px;
  background-color: var(--bg-chrome);
}

.reveal.is-shown {
  width: 44px;
  opacity: 1;
  pointer-events: auto;
}

.reveal .icon-button {
  width: 28px;
  height: 28px;
  flex: none;
}

@media (prefers-reduced-motion: reduce) {
  .reveal {
    transition: none;
  }
}

.actions .chip-button {
  height: 32px;
  padding: 0 10px;
  border-radius: var(--radius-sm);
  font-size: 14px;
}

.chip-button.attach:disabled {
  cursor: default;
}

.glyph-swap {
  display: grid;
  place-items: center;
  width: 16px;
  height: 16px;
  flex: none;
}

.swap-item {
  grid-area: 1 / 1;
  opacity: 0;
  transition: opacity 0.3s ease;
}

.swap-item.is-shown {
  opacity: 1;
}

.glyph-swap .spinner {
  animation-play-state: paused;
}

.glyph-swap .spinner.is-shown {
  animation-play-state: running;
}

@media (prefers-reduced-motion: reduce) {
  .swap-item {
    transition: none;
  }
}

.tab-enter-active,
.tab-leave-active {
  transition:
    opacity 0.18s ease-out,
    transform 0.22s cubic-bezier(0.33, 1, 0.68, 1);
  pointer-events: none;
}

.tab-enter-from,
.tab-leave-to {
  opacity: 0;
  transform: scale(0.88);
}

.tab-leave-active {
  position: absolute;
  height: 100%;
}

.tab-move {
  transition: transform 0.22s cubic-bezier(0.33, 1, 0.68, 1);
}

.new-tab.tab-move {
  transition: none;
}

.run-enter-active {
  transition:
    opacity 0.13s ease-out,
    transform 0.13s cubic-bezier(0.33, 1, 0.68, 1);
}

.run-leave-active {
  box-shadow: 0 0 0 6px var(--bg-chrome);
  transition:
    opacity 0.11s ease-out,
    transform 0.17s ease-out;
}

.run-enter-from {
  opacity: 0;
  transform: scale(0.9);
}

.run-leave-to {
  opacity: 0;
  transform: scale(0.96);
}

@media (prefers-reduced-motion: reduce) {
  .tab-enter-active,
  .tab-leave-active,
  .tab-move,
  .run-enter-active,
  .run-leave-active {
    transition: none;
  }
}
</style>
