<script setup>
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from "vue";
import AppIcon from "./AppIcon.vue";
import ChatPanel from "./ChatPanel.vue";
import CodeEditor from "./CodeEditor.vue";
import ConsolePanel from "./ConsolePanel.vue";
import EditorToolbar from "./EditorToolbar.vue";
import ExploreView from "./ExploreView.vue";
import MarkdownView from "./MarkdownView.vue";
import MismatchDialog from "./MismatchDialog.vue";
import SettingsView from "./SettingsView.vue";
import SideBar from "./SideBar.vue";
import StartView from "./StartView.vue";
import StatusBar from "./StatusBar.vue";
import SwActionBar from "./SwActionBar.vue";
import SwRail from "./SwRail.vue";
import SwStrip from "./SwStrip.vue";
import TabBar from "./TabBar.vue";
import ThemeRain from "./ThemeRain.vue";
import { useResizeDrag } from "../composables/useResizeDrag.js";
import { isMarkdownTab } from "../editor/languages.js";
import { resetZoom, resolvedTheme, settings, stepZoom } from "../state/settings.js";
import {
  activateTab,
  activeTab,
  activeTabId,
  activeTabRuns,
  checkReleaseNotes,
  closeTab,
  importFromPreviousVersion,
  layout,
  newUntitled,
  refreshTree,
  runActiveTab,
  saveTab,
  showingMarkdownSource,
  snapPanelHeight,
  tabs,
  toggleChat,
} from "../state/workspace.js";

const SW_SIDEBAR_WIDTH = 180;
const SW_PANEL_HEIGHT = 139;

const props = defineProps({
  username: {},
});

const emit = defineEmits(["logout"]);

const activeKind = computed(() => activeTab.value?.kind ?? "start");
const isScriptWare = computed(() => resolvedTheme.value === "script-ware");

let savedSidebarWidth = layout.sidebarWidth;
let savedPanelHeight = layout.panelHeight;

function applyScriptWareLayout() {
  savedSidebarWidth = layout.sidebarWidth;
  savedPanelHeight = layout.panelHeight;
  layout.sidebarWidth = SW_SIDEBAR_WIDTH;
  layout.panelHeight = SW_PANEL_HEIGHT;
  if ((activeTab.value?.kind ?? "start") === "start") {
    const fileTab = tabs.find((tab) => tab.kind === "file");
    if (fileTab) {
      activateTab(fileTab.id);
    } else {
      newUntitled();
    }
  }
}

watch(
  isScriptWare,
  (enabled) => {
    if (enabled) {
      applyScriptWareLayout();
    } else {
      layout.sidebarWidth = savedSidebarWidth;
      layout.panelHeight = savedPanelHeight;
    }
  },
  { immediate: true },
);

watch(activeKind, (kind) => {
  if (isScriptWare.value && kind === "start") {
    const fileTab = tabs.find((tab) => tab.kind === "file");
    if (fileTab) {
      activateTab(fileTab.id);
    } else {
      newUntitled();
    }
  }
});

const showMarkdownPreview = computed(() => {
  const tab = activeTab.value;
  return !!tab && tab.kind === "file" && isMarkdownTab(tab) && !showingMarkdownSource(tab.id);
});

const contentEl = ref();
const isSwitching = ref(false);

async function replaySwitchAnimation() {
  isSwitching.value = false;
  await nextTick();
  contentEl.value?.offsetWidth;
  isSwitching.value = true;
}

watch(activeTabId, () => void replaySwitchAnimation());

watch(
  () => settings.showConsole,
  (show) => {
    layout.panel = show;
  },
);

watch(
  () => layout.panel,
  (show) => {
    settings.showConsole = show;
  },
);

const sidebarResize = useResizeDrag({
  axis: "x",
  min: 160,
  max: () => Math.max(160, window.innerWidth - 360),
  get: () => layout.sidebarWidth,
  set: (width) => {
    layout.sidebarWidth = width;
  },
  invert: () => settings.explorerSide === "right",
});

const panelResize = useResizeDrag({
  axis: "y",
  min: 80,
  max: () => Math.max(80, window.innerHeight - 240),
  get: () => layout.panelHeight,
  set: (height) => {
    layout.panelHeight = snapPanelHeight(height);
  },
  invert: () => true,
});

const consoleHeight = computed(() =>
  layout.panelCollapsed ? "var(--panel-header-height)" : `${layout.panelHeight}px`,
);

const sidebarDockWidth = computed(() =>
  layout.sidebar ? `${layout.sidebarWidth + 1}px` : "0px",
);

const chatPanel = ref();

watch(activeKind, (kind) => {
  if (kind === "chat") {
    nextTick(() => chatPanel.value?.focus());
  }
});

const panelDockHeight = computed(() =>
  !layout.panel || !activeTabRuns.value
    ? "0px"
    : layout.panelCollapsed
      ? "calc(var(--panel-header-height) + 1px)"
      : `${layout.panelHeight + 1}px`,
);

const suppressPanelTransition = ref(false);

watch(activeKind, () => {
  suppressPanelTransition.value = true;
  nextTick(() => {
    suppressPanelTransition.value = false;
  });
});

function handlePanelSplitterDown(event) {
  if (!layout.panelCollapsed) {
    panelResize.onPointerDown(event);
  }
}

function handleKeydown(event) {
  if (event.key === "Escape" && layout.settings && !event.defaultPrevented) {
    layout.settings = false;
    return;
  }
  if (event.defaultPrevented || !(event.ctrlKey || event.metaKey)) {
    return;
  }
  const shortcuts = {
    s: () => saveTab(activeTabId.value),
    n: () => newUntitled(),
    w: () => closeTab(activeTabId.value),
    b: () => {
      layout.sidebar = !layout.sidebar;
    },
    i: () => toggleChat(),
    ",": () => {
      layout.settings = !layout.settings;
    },
    "`": () => {
      layout.panel = !layout.panel;
    },
    enter: () => runActiveTab(),
    "=": () => stepZoom(1),
    "+": () => stepZoom(1),
    "-": () => stepZoom(-1),
    _: () => stepZoom(-1),
    0: () => resetZoom(),
  };
  const handler = shortcuts[event.key === "Enter" ? "enter" : event.key.toLowerCase()];
  if (handler) {
    event.preventDefault();
    handler();
  }
}

function handleWindowFocus() {
  refreshTree();
}

let refreshTimer;

onMounted(() => {
  window.addEventListener("keydown", handleKeydown);
  window.addEventListener("focus", handleWindowFocus);
  importFromPreviousVersion().then(() => refreshTree());
  checkReleaseNotes();
  refreshTimer = window.setInterval(() => void refreshTree(), 2000);
});

onBeforeUnmount(() => {
  window.removeEventListener("keydown", handleKeydown);
  window.removeEventListener("focus", handleWindowFocus);
  window.clearInterval(refreshTimer);
});
</script>

<template>
  <div :class="['shell', { 'is-sw': isScriptWare }]">
    <div class="body">
      <SwRail v-if="isScriptWare" />
      <SwStrip v-if="isScriptWare" />
      <div class="sw-column">
        <div class="sw-row">
          <div
            :class="['dock dock-x', { 'is-static': sidebarResize.dragging.value }]"
            :style="{ width: sidebarDockWidth }"
          >
            <SideBar :style="{ width: `${layout.sidebarWidth}px` }" />
            <div
              :class="['splitter splitter-x', { 'is-dragging': sidebarResize.dragging.value }]"
              role="separator"
              aria-orientation="vertical"
              @pointerdown="sidebarResize.onPointerDown"
            />
          </div>
          <main class="editor-area">
            <TabBar />
            <ThemeRain />
            <div ref="contentEl" :class="['content', { 'is-switching': isSwitching }]">
              <EditorToolbar v-show="activeKind === 'file'" />
              <MarkdownView v-if="showMarkdownPreview || activeKind === 'notes'" />
              <StartView v-show="activeKind === 'start'" :username="props.username" />
              <ChatPanel ref="chatPanel" v-show="activeKind === 'chat'" />
              <ExploreView v-if="activeKind === 'explore'" />
              <CodeEditor v-show="activeKind === 'file' && !showMarkdownPreview" />
            </div>
            <div
              :class="[
                'dock dock-y',
                {
                  'is-static': panelResize.dragging.value || suppressPanelTransition,
                  'is-switching': isSwitching && activeTabRuns,
                },
              ]"
              :style="{ height: panelDockHeight }"
            >
              <div
                :class="[
                  'splitter splitter-y',
                  {
                    'is-dragging': panelResize.dragging.value,
                    'is-locked': layout.panelCollapsed,
                  },
                ]"
                role="separator"
                aria-orientation="horizontal"
                @pointerdown="handlePanelSplitterDown"
              />
              <ConsolePanel
                :dragging="panelResize.dragging.value"
                :style="{ height: consoleHeight }"
              />
              <div
                v-if="isScriptWare"
                class="sw-console-tab"
                @click="layout.panelCollapsed = !layout.panelCollapsed"
              >
                <span>Console</span>
              </div>
            </div>
          </main>
        </div>
        <SwActionBar
          v-if="isScriptWare"
          :style="{ paddingLeft: layout.sidebar ? `${layout.sidebarWidth + 1}px` : '0px' }"
        />
      </div>
    </div>
    <StatusBar v-if="!isScriptWare" />
    <Transition name="settings-pop" :duration="{ enter: 180, leave: 160 }">
      <div v-if="layout.settings" class="settings-overlay" @click.self="layout.settings = false">
        <div class="settings-dialog" role="dialog" aria-modal="true" aria-label="Settings">
          <button
            class="settings-close"
            aria-label="Close settings"
            @click="layout.settings = false"
          >
            <AppIcon name="x" :size="16" />
          </button>
          <SettingsView :username="props.username" @logout="emit('logout')" />
        </div>
      </div>
    </Transition>
    <MismatchDialog />
  </div>
</template>

<style scoped>
.shell {
  position: relative;
  display: flex;
  flex-direction: column;
  flex: 1;
  min-height: 0;
}

.settings-overlay {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  z-index: 40;
  display: flex;
}

.settings-dialog {
  position: relative;
  display: flex;
  width: 100%;
  height: 100%;
  overflow: hidden;
  background-color: var(--bg-editor);
}

.settings-close {
  position: absolute;
  top: 12px;
  right: 14px;
  z-index: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  width: 28px;
  height: 28px;
  border-radius: var(--radius-sm);
  color: var(--text-muted);
}

.settings-close:hover {
  background-color: var(--bg-hover);
  color: var(--text);
}

.settings-pop-enter-active {
  transition: opacity 0.15s ease-out;
}

.settings-pop-leave-active {
  transition: opacity 0.14s ease-in;
}

.settings-pop-enter-active .settings-dialog {
  transition:
    opacity 0.12s ease-out,
    transform 0.18s cubic-bezier(0.4, 0, 0.2, 1),
    filter 0.16s ease-out;
}

.settings-pop-leave-active .settings-dialog {
  transition:
    opacity 0.1s ease-in,
    transform 0.16s cubic-bezier(0.5, 0, 0.75, 0.6),
    filter 0.14s ease-in;
}

.settings-pop-enter-from,
.settings-pop-leave-to {
  opacity: 0;
}

.settings-pop-enter-from .settings-dialog {
  opacity: 0;
  transform: scale(0.94);
  filter: blur(8px);
}

.settings-pop-leave-to .settings-dialog {
  opacity: 0;
  transform: scale(0.96);
  filter: blur(6px);
}

@media (prefers-reduced-motion: reduce) {
  .settings-pop-enter-active,
  .settings-pop-leave-active,
  .settings-pop-enter-active .settings-dialog,
  .settings-pop-leave-active .settings-dialog {
    transition: none;
  }
}

.body {
  display: flex;
  flex: 1;
  min-height: 0;
}

.editor-area {
  position: relative;
  display: flex;
  flex-direction: column;
  flex: 1;
  min-width: 0;
  min-height: 0;
  background-color: var(--bg-editor);
}

.content {
  display: flex;
  flex-direction: column;
  flex: 1;
  min-height: 0;
}

.content.is-switching,
.dock-y.is-switching {
  animation: content-in 0.16s ease;
}

@keyframes content-in {
  0% {
    opacity: 0;
    transform: translateY(5px);
  }
  to {
    opacity: 1;
    transform: translateY(0);
  }
}

@media (prefers-reduced-motion: reduce) {
  .content.is-switching,
  .dock-y.is-switching {
    animation: none;
  }
}

.dock {
  display: flex;
  flex: none;
  overflow: hidden;
}

.dock-x {
  min-width: 0;
  transition: width 0.14s ease;
}

.dock-y {
  position: relative;
  flex-direction: column;
  min-height: 0;
  transition: height 0.14s ease;
}

.dock.is-static {
  transition: none;
}

@media (prefers-reduced-motion: reduce) {
  .dock {
    transition: none;
  }
}

.splitter {
  position: relative;
  flex: none;
  z-index: 5;
  background-color: var(--border);
  transition: background-color 0.12s ease;
}

.splitter:after {
  content: "";
  position: absolute;
}

.splitter:hover,
.splitter.is-dragging {
  background-color: var(--accent);
}

.splitter-x {
  width: 1px;
  cursor: col-resize;
}

.splitter-x:after {
  top: 0;
  right: -3px;
  bottom: 0;
  left: -3px;
}

.splitter-y {
  height: 1px;
  cursor: row-resize;
}

.splitter-y:after {
  top: -3px;
  right: 0;
  bottom: -3px;
  left: 0;
}

.splitter.is-locked {
  cursor: default;
}

.splitter.is-locked:hover {
  background-color: var(--border);
}

.sw-column,
.sw-row {
  display: contents;
}

.shell.is-sw .sw-column {
  display: flex;
  flex-direction: column;
  flex: 1;
  min-width: 0;
  min-height: 0;
}

.shell.is-sw .sw-row {
  display: flex;
  flex: 1;
  min-height: 0;
}

.sw-console-tab {
  position: absolute;
  right: 0;
  bottom: 0;
  width: 24px;
  height: 66px;
  background-color: #0e121a;
  color: var(--text);
  font-size: 14px;
  font-weight: 600;
  cursor: pointer;
}

.sw-console-tab span {
  position: absolute;
  left: 50%;
  top: 50%;
  transform: translate(-50%, -50%) rotate(-90deg);
  white-space: nowrap;
}
</style>
