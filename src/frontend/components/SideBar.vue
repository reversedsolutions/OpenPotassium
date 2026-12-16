<script setup>
import { computed, nextTick, provide, reactive, ref } from "vue";
import AppIcon from "./AppIcon.vue";
import FileTree from "./FileTree.vue";
import { useDismiss } from "../composables/useDismiss.js";
import { TREE_CONTEXT_KEY, TREE_UI_KEY, startRenamingNode } from "../lib/treeKeys.js";
import { resolvedTheme, settings } from "../state/settings.js";
import {
  SECTION_LABELS,
  createFile,
  createFolder,
  deleteNode,
  duplicateNode,
  findNode,
  layout,
  openNode,
  revealNode,
  runNode,
  tree,
} from "../state/workspace.js";

const treeUi = reactive({
  query: "",
  renamingId: null,
  draft: "",
  dragId: "",
  dropId: "",
  dragX: 0,
  dragY: 0,
});

provide(TREE_UI_KEY, treeUi);

const draggedNode = computed(() => (treeUi.dragId ? findNode(treeUi.dragId) : undefined));

const sections = [
  { key: "scripts", hint: "No scripts yet." },
  { key: "autoexec", hint: "Nothing runs on attach." },
];

const isScriptWare = resolvedTheme.value === "script-ware";

const openSections = reactive({
  scripts: !isScriptWare,
  autoexec: !isScriptWare,
});

const sectionGlyphs = {
  scripts: "lua",
  autoexec: "fast-forward",
};

const isSectionEmpty = (sectionKey) => tree[sectionKey].length === 0;

const contextMenu = reactive({
  open: false,
  x: 0,
  y: 0,
  node: null,
});

const menuEl = ref();

useDismiss(menuEl, () => {
  contextMenu.open = false;
});

async function openContextMenu(node, event) {
  contextMenu.node = node;
  contextMenu.x = event.clientX;
  contextMenu.y = event.clientY;
  contextMenu.open = true;
  await nextTick();
  const rect = menuEl.value?.getBoundingClientRect();
  if (!rect) {
    return;
  }
  const margin = 6;
  contextMenu.x = Math.min(contextMenu.x, window.innerWidth - rect.width - margin);
  contextMenu.y = Math.min(contextMenu.y, window.innerHeight - rect.height - margin);
}

provide(TREE_CONTEXT_KEY, openContextMenu);

async function createInSection(sectionKey, kind) {
  const created = kind === "file" ? await createFile(sectionKey) : await createFolder(sectionKey);
  if (created) {
    startRenamingNode(treeUi, created);
  }
}

async function handleContextAction(action) {
  const node = contextMenu.node;
  contextMenu.open = false;
  if (!node) {
    return;
  }
  if (action === "open") {
    openNode(node);
  } else if (action === "execute") {
    runNode(node);
  } else if (action === "rename") {
    startRenamingNode(treeUi, node);
  } else if (action === "reveal") {
    revealNode(node);
  } else if (action === "delete") {
    deleteNode(node.id);
  } else {
    const duplicated = await duplicateNode(node);
    if (duplicated) {
      startRenamingNode(treeUi, duplicated);
    }
  }
}
</script>

<template>
  <aside class="sidebar">
    <header class="head">
      <h2 class="head-title">Explorer</h2>
      <button
        v-tooltip="'Hide explorer (Ctrl+B)'"
        class="icon-button"
        @click="layout.sidebar = false"
      >
        <AppIcon :name="settings.explorerSide === 'right' ? 'chevron-right' : 'chevron-left'" />
      </button>
    </header>
    <div class="search">
      <AppIcon class="search-glyph" name="search" :size="16" />
      <input
        v-model="treeUi.query"
        class="search-input"
        placeholder="Filter scripts"
        spellcheck="false"
      />
      <button
        v-if="treeUi.query"
        v-tooltip="'Clear'"
        class="icon-button search-clear"
        @click="treeUi.query = ''"
      >
        <AppIcon name="x" :size="14" />
      </button>
    </div>
    <div class="sections">
      <section v-for="section in sections" :key="section.key" class="section">
        <div
          class="section-head"
          :data-drop="`${section.key}:`"
          @click="openSections[section.key] = !openSections[section.key]"
        >
          <AppIcon
            :class="['twisty', { 'is-open': openSections[section.key] }]"
            name="chevron-right"
            :size="14"
          />
          <AppIcon
            class="section-glyph"
            :name="sectionGlyphs[section.key]"
            :size="16"
            filled
          />
          <span class="section-title">{{ SECTION_LABELS[section.key] }}</span>
          <span class="section-actions" @click.stop>
            <button
              v-tooltip="'New script'"
              class="icon-button small"
              @click="createInSection(section.key, 'file')"
            >
              <AppIcon name="plus" :size="16" />
            </button>
            <button
              v-tooltip="'New folder'"
              class="icon-button small"
              @click="createInSection(section.key, 'folder')"
            >
              <AppIcon name="folder-plus" :size="16" />
            </button>
          </span>
        </div>
        <div :class="['section-body', { 'is-open': openSections[section.key] }]">
          <div class="section-body-clip" :data-drop="`${section.key}:`">
            <p v-if="isSectionEmpty(section.key)" class="empty">{{ section.hint }}</p>
            <FileTree v-else :nodes="tree[section.key]" />
          </div>
        </div>
      </section>
    </div>
    <Teleport to="body">
      <div
        v-if="draggedNode"
        class="drag-ghost"
        :style="{ transform: `translate3d(${treeUi.dragX + 14}px, ${treeUi.dragY + 16}px, 0)` }"
      >
        <div class="drag-ghost-body">
          <AppIcon :name="draggedNode.kind === 'folder' ? 'folder' : 'file-code'" :size="16" />
          <span>{{ draggedNode.name }}</span>
        </div>
      </div>
    </Teleport>
    <Transition name="drop">
      <div
        v-if="contextMenu.open"
        ref="menuEl"
        class="menu context-menu"
        :style="{ left: `${contextMenu.x}px`, top: `${contextMenu.y}px` }"
      >
        <template v-if="contextMenu.node?.kind === 'file'">
          <button class="menu-item" @click="handleContextAction('open')">
            <AppIcon name="file-code" :size="16" />
            Open
          </button>
          <button class="menu-item" @click="handleContextAction('execute')">
            <AppIcon name="play" :size="16" filled />
            Execute
          </button>
          <button class="menu-item" @click="handleContextAction('duplicate')">
            <AppIcon name="copy" :size="16" />
            Duplicate
          </button>
        </template>
        <button class="menu-item" @click="handleContextAction('rename')">
          <AppIcon name="pencil" :size="16" />
          Rename
        </button>
        <button class="menu-item" @click="handleContextAction('reveal')">
          <AppIcon name="folder" :size="16" />
          Show in Explorer
        </button>
        <div class="menu-separator" />
        <button class="menu-item is-danger" @click="handleContextAction('delete')">
          <AppIcon name="trash" :size="16" />
          Delete
        </button>
      </div>
    </Transition>
  </aside>
</template>

<style scoped>
.sidebar {
  display: flex;
  flex-direction: column;
  flex: none;
  min-width: 0;
  height: 100%;
  background-color: var(--bg-sidebar);
}

.head {
  display: flex;
  align-items: center;
  gap: 8px;
  flex: none;
  height: 44px;
  padding: 0 6px 0 13px;
}

.head-title {
  flex: 1;
  margin: 0;
  overflow: hidden;
  font-size: 14px;
  font-weight: 600;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.search {
  position: relative;
  display: flex;
  align-items: center;
  flex: none;
  padding: 2px 10px 10px;
}

.search-glyph {
  position: absolute;
  left: 20px;
  color: var(--text-faint);
  pointer-events: none;
}

.search-input {
  width: 100%;
  height: 34px;
  padding: 0 30px 0 33px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background-color: var(--bg-input);
  font-size: 14px;
  outline: none;
}

.search-input::placeholder {
  color: var(--text-faint);
}

.search-input:focus {
  border-color: var(--accent);
}

.search-clear {
  position: absolute;
  right: 13px;
  width: 24px;
  height: 24px;
}

.sections {
  flex: 1;
  overflow-y: auto;
  padding-bottom: 8px;
}

.section + .section {
  margin-top: 4px;
}

.section-head {
  display: flex;
  align-items: center;
  gap: 5px;
  height: 32px;
  padding: 0 8px;
  color: var(--text-muted);
  cursor: pointer;
  -webkit-user-select: none;
  user-select: none;
}

.section-head:hover {
  color: var(--text);
}

.twisty {
  transition: transform 0.14s ease;
}

.twisty.is-open {
  transform: rotate(90deg);
}

.section-glyph {
  display: none;
  flex: none;
}

.section-title {
  flex: 1;
  overflow: hidden;
  font-size: 12px;
  font-weight: 600;
  letter-spacing: 0.06em;
  text-transform: uppercase;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.section-actions {
  display: flex;
  gap: 1px;
  opacity: 0;
  transition: opacity 0.12s ease;
}

.section-head:hover .section-actions,
.section-actions:focus-within {
  opacity: 1;
}

.icon-button.small {
  width: 24px;
  height: 24px;
}

.empty {
  margin: 0;
  padding: 2px 12px 10px 27px;
  color: var(--text-faint);
  font-size: 13px;
}

.section-body {
  display: grid;
  grid-template-rows: 0fr;
  transition: grid-template-rows 0.14s ease;
}

.section-body.is-open {
  grid-template-rows: 1fr;
}

.section-body-clip {
  min-height: 0;
  overflow: hidden;
  opacity: 0;
  transition: opacity 0.1s ease;
}

.drag-ghost {
  position: fixed;
  top: 0;
  left: 0;
  z-index: 300;
  pointer-events: none;
  will-change: transform;
}

.drag-ghost-body {
  display: flex;
  align-items: center;
  gap: 6px;
  height: 30px;
  padding: 0 14px 0 9px;
  border-radius: 6px;
  background-color: var(--bg-elevated);
  color: var(--text);
  font-size: 14px;
  white-space: nowrap;
  box-shadow:
    0 1px 2px #00000047,
    0 8px 20px #00000052,
    0 0 0 1px var(--border);
  transform: scale(1.03);
  animation: ghost-lift 0.14s cubic-bezier(0.33, 1, 0.68, 1);
}

@keyframes ghost-lift {
  0% {
    opacity: 0.5;
    box-shadow: none;
    transform: scale(1);
  }
}

.drag-ghost-body svg {
  color: var(--text-muted);
  flex: none;
}

@media (prefers-reduced-motion: reduce) {
  .drag-ghost-body {
    animation: none;
  }
}

.section-body.is-open .section-body-clip {
  opacity: 1;
}

@media (prefers-reduced-motion: reduce) {
  .twisty,
  .section-body,
  .section-body-clip {
    transition: none;
  }
}

.context-menu {
  position: fixed;
  min-width: 170px;
}

.menu-item.is-danger {
  color: var(--danger);
}
</style>
