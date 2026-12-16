<script setup>
import { computed, inject } from "vue";
import AppIcon from "./AppIcon.vue";
import { TREE_CONTEXT_KEY, TREE_UI_KEY, startRenamingNode } from "../lib/treeKeys.js";
import {
  activeTab,
  createFile,
  createFolder,
  findNode,
  moveNode,
  openNode,
  renameNode,
} from "../state/workspace.js";

const DRAG_THRESHOLD_PX = 4;
const HOVER_EXPAND_DELAY_MS = 550;
const EDGE_SCROLL_ZONE_PX = 28;
const EDGE_SCROLL_MAX_SPEED = 9;

const props = defineProps({
  nodes: {},
  depth: {
    default: 0,
  },
});

const treeUi = inject(TREE_UI_KEY);
const openContextMenu = inject(TREE_CONTEXT_KEY, () => {});

const normalizedQuery = computed(() => treeUi.query.trim().toLowerCase());

function matchesFilter(node) {
  if (!normalizedQuery.value || node.name.toLowerCase().includes(normalizedQuery.value)) {
    return true;
  }
  return node.kind === "folder" && node.children.some(matchesFilter);
}

const visibleNodes = computed(() => props.nodes.filter(matchesFilter));

const isFolderOpen = (node) => node.expanded || !!normalizedQuery.value;

const isActiveNode = (node) =>
  activeTab.value?.section === node.section && activeTab.value?.path === node.path;

let suppressNextClick = false;

function activateNode(node) {
  if (suppressNextClick) {
    return;
  }
  if (node.kind === "folder") {
    node.expanded = !node.expanded;
  } else {
    openNode(node);
  }
}

async function createInFolder(folderNode, kind) {
  folderNode.expanded = true;
  const created =
    kind === "file"
      ? await createFile(folderNode.section, folderNode.path)
      : await createFolder(folderNode.section, folderNode.path);
  if (created) {
    startRenamingNode(treeUi, created);
  }
}

let focusedRenameId = null;

function bindRenameInput(el) {
  if (el === null) {
    focusedRenameId = null;
    return;
  }
  if (!(el instanceof HTMLInputElement) || focusedRenameId === treeUi.renamingId) {
    return;
  }
  focusedRenameId = treeUi.renamingId;
  el.value = treeUi.draft;
  el.focus();
  const dotIndex = el.value.lastIndexOf(".");
  el.setSelectionRange(0, dotIndex > 0 ? dotIndex : el.value.length);
}

function commitRename(node) {
  if (treeUi.renamingId !== node.id) {
    return;
  }
  const draft = treeUi.draft;
  treeUi.renamingId = null;
  if (draft.trim() && draft !== node.name) {
    renameNode(node.id, draft);
  }
}

let dragStartX = 0;
let dragStartY = 0;
let pendingDragId = "";
let scrollContainer = null;
let scrollRafId = 0;
let scrollDelta = 0;
let hoveredDropId = "";
let expandTimer;

const parentPath = (path) => (path.includes("/") ? path.slice(0, path.lastIndexOf("/")) : "");

function dropTargetFor(node) {
  return node.kind === "folder"
    ? `${node.section}:${node.path}`
    : `${node.section}:${parentPath(node.path)}`;
}

function handlePointerDown(node, event) {
  if (event.button !== 0 || treeUi.renamingId === node.id) {
    return;
  }
  suppressNextClick = false;
  pendingDragId = node.id;
  dragStartX = event.clientX;
  dragStartY = event.clientY;
  scrollContainer = event.currentTarget.closest(".sections");
  treeUi.dragX = event.clientX;
  treeUi.dragY = event.clientY;
  window.addEventListener("pointermove", handlePointerMove);
  window.addEventListener("pointerup", handlePointerUp);
}

function handlePointerMove(event) {
  if (!pendingDragId) {
    return;
  }
  if (!treeUi.dragId) {
    if (
      Math.abs(event.clientX - dragStartX) < DRAG_THRESHOLD_PX &&
      Math.abs(event.clientY - dragStartY) < DRAG_THRESHOLD_PX
    ) {
      return;
    }
    treeUi.dragId = pendingDragId;
  }
  treeUi.dragX = event.clientX;
  treeUi.dragY = event.clientY;
  const hitEl = document.elementFromPoint(event.clientX, event.clientY);
  treeUi.dropId = hitEl?.closest("[data-drop]")?.dataset.drop ?? "";
  scheduleHoverExpand();
  updateAutoScroll(event.clientY);
}

function scheduleHoverExpand() {
  if (treeUi.dropId === hoveredDropId) {
    return;
  }
  hoveredDropId = treeUi.dropId;
  window.clearTimeout(expandTimer);
  const target = findNode(treeUi.dropId);
  if (!target || target.kind !== "folder" || target.expanded) {
    return;
  }
  expandTimer = window.setTimeout(() => {
    if (treeUi.dragId && treeUi.dropId === hoveredDropId) {
      target.expanded = true;
    }
  }, HOVER_EXPAND_DELAY_MS);
}

function updateAutoScroll(pointerY) {
  if (!scrollContainer) {
    return;
  }
  const rect = scrollContainer.getBoundingClientRect();
  if (pointerY < rect.top + EDGE_SCROLL_ZONE_PX) {
    scrollDelta =
      -EDGE_SCROLL_MAX_SPEED *
      Math.min(1, (rect.top + EDGE_SCROLL_ZONE_PX - pointerY) / EDGE_SCROLL_ZONE_PX);
  } else if (pointerY > rect.bottom - EDGE_SCROLL_ZONE_PX) {
    scrollDelta =
      EDGE_SCROLL_MAX_SPEED *
      Math.min(1, (pointerY - (rect.bottom - EDGE_SCROLL_ZONE_PX)) / EDGE_SCROLL_ZONE_PX);
  } else {
    scrollDelta = 0;
  }
  if (scrollDelta && !scrollRafId) {
    scrollRafId = requestAnimationFrame(stepAutoScroll);
  }
}

function stepAutoScroll() {
  scrollRafId = 0;
  if (!scrollContainer || !scrollDelta || !treeUi.dragId) {
    return;
  }
  scrollContainer.scrollTop += scrollDelta;
  scrollRafId = requestAnimationFrame(stepAutoScroll);
}

function cleanupDrag() {
  window.removeEventListener("pointermove", handlePointerMove);
  window.removeEventListener("pointerup", handlePointerUp);
  window.clearTimeout(expandTimer);
  cancelAnimationFrame(scrollRafId);
  scrollRafId = 0;
  scrollDelta = 0;
  hoveredDropId = "";
  scrollContainer = null;
  pendingDragId = "";
}

function handlePointerUp() {
  const dragId = treeUi.dragId;
  const dropId = treeUi.dropId;
  cleanupDrag();
  treeUi.dragId = "";
  treeUi.dropId = "";
  if (!dragId) {
    return;
  }
  suppressNextClick = true;
  if (!dropId) {
    return;
  }
  const colonIndex = dropId.indexOf(":");
  moveNode(dragId, dropId.slice(0, colonIndex), dropId.slice(colonIndex + 1));
}
</script>

<template>
  <ul :class="['tree', { 'is-dragging': !!treeUi.dragId }]" role="group">
    <li v-for="node in visibleNodes" :key="node.id">
      <div
        :class="['row', { 'is-active': isActiveNode(node), 'is-dragging': treeUi.dragId === node.id }]"
        :style="{ paddingLeft: `${4 + props.depth * 14}px` }"
        role="treeitem"
        :aria-expanded="node.kind === 'folder' ? isFolderOpen(node) : undefined"
        tabindex="0"
        :data-drop="dropTargetFor(node)"
        @click="activateNode(node)"
        @keydown.enter="activateNode(node)"
        @keydown.f2="startRenamingNode(treeUi, node)"
        @contextmenu.prevent="openContextMenu(node, $event)"
        @pointerdown="handlePointerDown(node, $event)"
      >
        <AppIcon
          v-if="node.kind === 'folder'"
          :class="['twisty', { 'is-open': isFolderOpen(node) }]"
          name="chevron-right"
          :size="14"
        />
        <span v-else class="twisty-spacer" />
        <AppIcon class="glyph" :name="node.kind === 'folder' ? 'folder' : 'file-code'" :size="16" />
        <input
          v-if="treeUi.renamingId === node.id"
          :ref="bindRenameInput"
          v-model="treeUi.draft"
          class="rename"
          @click.stop
          @blur="commitRename(node)"
          @keydown.enter.stop.prevent="commitRename(node)"
          @keydown.esc.stop.prevent="treeUi.renamingId = null"
        />
        <span v-else class="label">{{ node.name }}</span>
        <span v-if="node.kind === 'folder' && treeUi.renamingId !== node.id" class="row-actions">
          <button
            v-tooltip="'New script in this folder'"
            class="icon-button small"
            @click.stop="createInFolder(node, 'file')"
          >
            <AppIcon name="plus" :size="14" />
          </button>
          <button
            v-tooltip="'New folder in this folder'"
            class="icon-button small"
            @click.stop="createInFolder(node, 'folder')"
          >
            <AppIcon name="folder-plus" :size="14" />
          </button>
        </span>
      </div>
      <div
        v-if="node.kind === 'folder' && node.children.length"
        :class="['branch', { 'is-open': isFolderOpen(node) }]"
      >
        <div class="branch-clip">
          <FileTree :nodes="node.children" :depth="props.depth + 1" />
        </div>
      </div>
    </li>
  </ul>
</template>

<style scoped>
.tree {
  margin: 0;
  padding: 0;
  list-style: none;
}

.row {
  display: flex;
  align-items: center;
  gap: 6px;
  height: 30px;
  margin: 2px 6px;
  padding-right: 10px;
  border-radius: 6px;
  color: var(--text-muted);
  font-size: 14px;
  cursor: pointer;
  outline: none;
  -webkit-user-select: none;
  user-select: none;
  transition:
    background-color 0.13s ease,
    color 0.13s ease;
}

.row:hover {
  background-color: var(--bg-hover);
  color: var(--text);
}

.row:focus-visible {
  box-shadow: inset 0 0 0 1px var(--accent);
}

.row.is-active {
  background-color: var(--bg-active);
  color: var(--text);
}

.tree.is-dragging {
  cursor: grabbing;
}

.row.is-dragging,
.row.is-dragging:hover {
  opacity: 0.55;
  background-color: transparent;
  color: var(--text-muted);
}

.twisty {
  color: var(--text-faint);
  transition: transform 0.14s ease;
}

.twisty.is-open {
  transform: rotate(90deg);
}

.twisty-spacer {
  width: 14px;
  flex: none;
}

.glyph {
  color: var(--text-faint);
  transition: color 0.13s ease;
}

.row:hover .glyph,
.row.is-active .glyph {
  color: var(--text);
}

.branch {
  display: grid;
  grid-template-rows: 0fr;
  transition: grid-template-rows 0.14s ease;
}

.branch.is-open {
  grid-template-rows: 1fr;
}

.branch-clip {
  min-height: 0;
  overflow: hidden;
  opacity: 0;
  transition: opacity 0.1s ease;
}

.branch.is-open > .branch-clip {
  opacity: 1;
}

@media (prefers-reduced-motion: reduce) {
  .twisty,
  .branch,
  .branch-clip {
    transition: none;
  }
}

.label {
  overflow: hidden;
  white-space: nowrap;
  text-overflow: ellipsis;
}

.row-actions {
  display: flex;
  align-items: center;
  gap: 1px;
  flex: none;
  margin-left: auto;
  opacity: 0;
  transition: opacity 0.12s ease;
}

.row:hover .row-actions,
.row:focus-within .row-actions {
  opacity: 1;
}

.icon-button.small {
  width: 22px;
  height: 22px;
}

@media (prefers-reduced-motion: reduce) {
  .row-actions {
    transition: none;
  }
}

.rename {
  width: 100%;
  min-width: 0;
  height: 24px;
  padding: 0 5px;
  border: 1px solid var(--accent);
  border-radius: 3px;
  background-color: var(--bg-input);
  font-size: 14px;
  outline: none;
}
</style>
