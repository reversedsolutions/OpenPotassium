/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/state/workspace.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part1:167..277]
// Export names recovered 1:1 from Vite Module Namespace object (zP)

import { computed, reactive, ref, watch } from "vue";
import { isMarkdownTab, isMoonscriptTab } from "../editor/languages.js";
import {
  apiAttach,
  apiCompileMoonscript,
  apiDetach,
  apiKillClients,
  apiLegacyImport,
  apiReleaseNotes,
  apiRepairClient,
  apiRunScript,
  apiScriptsCreateFile,
  apiScriptsCreateFolder,
  apiScriptsDelete,
  apiScriptsList,
  apiScriptsMove,
  apiScriptsRead,
  apiScriptsRename,
  apiScriptsReveal,
  apiScriptsWrite,
  apiSetConfig,
  isAttachError,
  onTauriEvent,
} from "../lib/ipc.js";
import { markOnboardingStep } from "./onboarding.js";
import {
  applyLegacySettings,
  hasMigrated,
  markMigrated,
  resolvedTheme,
  settings,
} from "./settings.js";

let nextIdCounter = 0;
const makeId = (prefix) => `${prefix}_${++nextIdCounter}`;

const SECTION_LABELS = {
  scripts: "Scripts",
  autoexec: "Auto Execute",
};

const tree = reactive({
  scripts: [],
  autoexec: [],
});

function makeStartTab() {
  return {
    id: makeId("tab"),
    title: "Start",
    kind: "start",
    section: null,
    path: null,
    content: "",
    dirty: false,
    closable: false,
    pinned: false,
  };
}

const TABS_STORAGE_KEY = "potassium.tabs";
const RECENT_LIMIT = 4;
const recentFiles = reactive([]);

function recordRecentFile(section, path) {
  const existingIndex = recentFiles.findIndex(
    (entry) => entry.section === section && entry.path === path,
  );
  if (existingIndex !== -1) {
    recentFiles.splice(existingIndex, 1);
  }
  recentFiles.unshift({ section, path });
  if (recentFiles.length > RECENT_LIMIT) {
    recentFiles.length = RECENT_LIMIT;
  }
}

function loadSavedTabs() {
  try {
    const raw = localStorage.getItem(TABS_STORAGE_KEY);
    if (!raw) {
      return null;
    }
    const parsed = JSON.parse(raw);
    for (const item of Array.isArray(parsed.recent) ? parsed.recent : []) {
      if (
        (item?.section === "scripts" || item?.section === "autoexec") &&
        typeof item.path === "string"
      ) {
        recentFiles.push({
          section: item.section,
          path: item.path,
        });
      }
    }
    recentFiles.length = Math.min(recentFiles.length, RECENT_LIMIT);
    if (!Array.isArray(parsed.tabs) || parsed.tabs.length === 0) {
      return null;
    }

    const idMap = new Map();
    const restoredTabs = [];
    for (const rawTab of parsed.tabs) {
      if (rawTab?.kind !== "start" && rawTab?.kind !== "file") {
        continue;
      }
      const newId = makeId("tab");
      idMap.set(String(rawTab.id), newId);
      restoredTabs.push({
        id: newId,
        title: typeof rawTab.title === "string" ? rawTab.title : "Untitled",
        kind: rawTab.kind,
        section:
          rawTab.section === "scripts" || rawTab.section === "autoexec" ? rawTab.section : null,
        path: typeof rawTab.path === "string" ? rawTab.path : null,
        content: typeof rawTab.content === "string" ? rawTab.content : "",
        dirty: !!rawTab.dirty,
        closable: rawTab.kind !== "start",
        pinned: !!rawTab.pinned,
      });
    }
    if (!restoredTabs.some((tab) => tab.kind === "start")) {
      restoredTabs.unshift(makeStartTab());
    }
    if (restoredTabs.length === 0) {
      return null;
    }

    const mappedActiveId =
      typeof parsed.activeTabId === "string" ? idMap.get(parsed.activeTabId) : undefined;
    return {
      tabs: restoredTabs,
      activeTabId: mappedActiveId ?? restoredTabs[0].id,
    };
  } catch {
    return null;
  }
}

const savedTabsState = loadSavedTabs();
const tabs = reactive(savedTabsState ? savedTabsState.tabs : [makeStartTab()]);

const PANEL_ROW_HEIGHT = 24;
const PANEL_BASE_HEIGHT = 43;

function snapPanelHeight(height) {
  return (
    PANEL_BASE_HEIGHT +
    Math.max(1, Math.round((height - PANEL_BASE_HEIGHT) / PANEL_ROW_HEIGHT)) * PANEL_ROW_HEIGHT
  );
}

const layout = reactive({
  sidebar: true,
  sidebarWidth: 250,
  panel: settings.showConsole,
  panelCollapsed: false,
  panelHeight: 187,
  panelAnimate: true,
  settings: false,
});

const markdownSourceTabs = reactive(new Set());
const showingMarkdownSource = (tabId) => markdownSourceTabs.has(tabId);

function toggleMarkdownSource(tabId) {
  if (!markdownSourceTabs.delete(tabId)) {
    markdownSourceTabs.add(tabId);
  }
}

const session = reactive({
  client: null,
  encoding: "UTF-8",
  language: "",
});

const cursor = reactive({
  line: 1,
  column: 1,
  selected: 0,
});

const logLines = reactive([]);

const tabState = reactive({
  activeTabId: savedTabsState ? savedTabsState.activeTabId : tabs[0].id,
});

function persistTabs() {
  try {
    const payload = {
      activeTabId: tabState.activeTabId,
      recent: recentFiles.map((entry) => ({
        section: entry.section,
        path: entry.path,
      })),
      tabs: tabs
        .filter((tab) => tab.kind === "start" || tab.kind === "file")
        .map((tab) => ({
          id: tab.id,
          title: tab.title,
          kind: tab.kind,
          section: tab.section,
          path: tab.path,
          content: tab.content,
          dirty: tab.dirty,
          closable: tab.closable,
          pinned: tab.pinned,
        })),
    };
    localStorage.setItem(TABS_STORAGE_KEY, JSON.stringify(payload));
  } catch {}
}

let persistTabsTimer;

function schedulePersistTabs() {
  clearTimeout(persistTabsTimer);
  persistTabsTimer = setTimeout(persistTabs, 400);
}

watch(tabs, schedulePersistTabs, { deep: true });
watch(() => tabState.activeTabId, schedulePersistTabs);
window.addEventListener("beforeunload", persistTabs);
document.addEventListener("visibilitychange", () => {
  if (document.visibilityState === "hidden") {
    persistTabs();
  }
});

const activeTabId = computed(() => tabState.activeTabId);
const activeTab = computed(() => tabs.find((tab) => tab.id === tabState.activeTabId));
const activeTabRuns = computed(() => {
  const tab = activeTab.value;
  return !!tab && tab.kind === "file" && !isMarkdownTab(tab);
});

function activateTab(tabId) {
  if (tabs.some((tab) => tab.id === tabId)) {
    tabState.activeTabId = tabId;
  }
}

async function openNode(node) {
  if (node.kind !== "file") {
    return;
  }
  const existing = tabs.find((tab) => tab.section === node.section && tab.path === node.path);
  if (existing) {
    recordRecentFile(node.section, node.path);
    tabState.activeTabId = existing.id;
    return;
  }

  let content = "";
  try {
    content = await apiScriptsRead(node.section, node.path);
  } catch (err) {
    log("error", `Couldn't open ${node.name}: ${errorMessage(err)}`);
    return;
  }
  recordRecentFile(node.section, node.path);
  const newTab = {
    id: makeId("tab"),
    title: node.name,
    kind: "file",
    section: node.section,
    path: node.path,
    content,
    dirty: false,
    closable: true,
    pinned: false,
  };
  tabs.push(newTab);
  tabState.activeTabId = newTab.id;
}

const NOTES_VERSION_KEY = "potassium.notesVersion";
const BUNDLED_RELEASE_NOTES = {};

function getBundledReleaseNotes() {
  const entries = Object.entries(BUNDLED_RELEASE_NOTES);
  if (!entries.length) {
    return null;
  }
  entries.sort(([pathA], [pathB]) =>
    pathA.localeCompare(pathB, undefined, { numeric: true }),
  );
  const [filePath, markdown] = entries[entries.length - 1];
  return {
    version: filePath.replace(/^.*\//, "").replace(/\.md$/, ""),
    markdown,
  };
}

function openReleaseNotes(version, markdown) {
  const existing = tabs.find((tab) => tab.kind === "notes");
  if (existing) {
    existing.title = `Release Notes ${version}`;
    existing.content = markdown;
    tabState.activeTabId = existing.id;
    return;
  }
  const notesTab = {
    id: makeId("tab"),
    title: `Release Notes ${version}`,
    kind: "notes",
    section: null,
    path: null,
    content: markdown,
    dirty: false,
    closable: true,
    pinned: false,
  };
  tabs.push(notesTab);
  tabState.activeTabId = notesTab.id;
}

const shouldShowNotes = (seenVersion, currentVersion) => seenVersion !== currentVersion;

async function importFromPreviousVersion() {
  if (hasMigrated()) {
    return;
  }
  let imported;
  try {
    imported = await apiLegacyImport();
  } catch {
    return;
  }
  const settingsCount = imported.settings ? applyLegacySettings(imported.settings) : 0;
  markMigrated();
  const summaryParts = [];
  if (settingsCount) {
    summaryParts.push(`${settingsCount} settings`);
  }
  if (imported.scripts) {
    summaryParts.push(`${imported.scripts} scripts`);
  }
  if (summaryParts.length) {
    log("system", `Imported ${summaryParts.join(" and ")} from your previous version.`);
  }
}

async function checkReleaseNotes() {
  let notes = getBundledReleaseNotes();
  if (!notes) {
    try {
      notes = await apiReleaseNotes();
    } catch {
      return;
    }
  }
  if (!notes?.version || !notes.markdown.trim()) {
    return;
  }
  const seenVersion = localStorage.getItem(NOTES_VERSION_KEY);
  try {
    localStorage.setItem(NOTES_VERSION_KEY, notes.version);
  } catch {
    return;
  }
  if (shouldShowNotes(seenVersion, notes.version)) {
    openReleaseNotes(notes.version, notes.markdown);
  }
}

function openSettings() {
  layout.settings = true;
}

function untitledPrefix() {
  return resolvedTheme.value === "script-ware" ? "New Tab" : "Untitled";
}

function nextUntitledNumber() {
  const pattern = new RegExp(`^${untitledPrefix()} (\\d+)$`);
  const usedNumbers = new Set();
  for (const tab of tabs) {
    const match = pattern.exec(tab.title);
    if (match) {
      usedNumbers.add(Number(match[1]));
    }
  }
  let number = 1;
  while (usedNumbers.has(number)) {
    number++;
  }
  return number;
}

const NEW_SCRIPT = 'print("Hello, world!");';

function newUntitled() {
  const tab = {
    id: makeId("tab"),
    title: `${untitledPrefix()} ${nextUntitledNumber()}`,
    kind: "file",
    section: null,
    path: null,
    content: NEW_SCRIPT,
    dirty: false,
    closable: true,
    pinned: false,
  };
  tabs.push(tab);
  tabState.activeTabId = tab.id;
  return tab;
}

function openExplore() {
  const existing = tabs.find((tab) => tab.kind === "explore");
  if (existing) {
    tabState.activeTabId = existing.id;
    return;
  }
  const exploreTab = {
    id: makeId("tab"),
    title: "Explore",
    kind: "explore",
    section: null,
    path: null,
    content: "",
    dirty: false,
    closable: true,
    pinned: false,
  };
  tabs.push(exploreTab);
  tabState.activeTabId = exploreTab.id;
}

function openChat() {
  const existing = tabs.find((tab) => tab.kind === "chat");
  if (existing) {
    tabState.activeTabId = existing.id;
    return;
  }
  const chatTab = {
    id: makeId("tab"),
    title: "Assistant",
    kind: "chat",
    section: null,
    path: null,
    content: "",
    dirty: false,
    closable: true,
    pinned: false,
  };
  tabs.push(chatTab);
  tabState.activeTabId = chatTab.id;
}

function toggleChat() {
  const existing = tabs.find((tab) => tab.kind === "chat");
  if (existing && tabState.activeTabId === existing.id) {
    closeTab(existing.id);
    return;
  }
  openChat();
}

function openScratch(title, content) {
  const tab = {
    id: makeId("tab"),
    title,
    kind: "file",
    section: null,
    path: null,
    content,
    dirty: true,
    closable: true,
    pinned: false,
  };
  tabs.push(tab);
  tabState.activeTabId = tab.id;
  return tab;
}

function sortPinnedTabs() {
  const startTabs = tabs.filter((tab) => tab.kind === "start");
  const pinnedTabs = tabs.filter((tab) => tab.kind !== "start" && tab.pinned);
  const regularTabs = tabs.filter((tab) => tab.kind !== "start" && !tab.pinned);
  tabs.splice(0, tabs.length, ...startTabs, ...pinnedTabs, ...regularTabs);
}

function togglePin(tabId) {
  const tab = tabs.find((entry) => entry.id === tabId);
  if (!tab || tab.kind === "start") {
    return;
  }
  tab.pinned = !tab.pinned;
  sortPinnedTabs();
}

function moveTabBefore(draggedId, targetId) {
  const fromIndex = tabs.findIndex((tab) => tab.id === draggedId);
  const toIndex = tabs.findIndex((tab) => tab.id === targetId);
  if (fromIndex === -1 || toIndex === -1 || fromIndex === toIndex) {
    return;
  }
  const draggedTab = tabs[fromIndex];
  const targetTab = tabs[toIndex];
  if (
    draggedTab.kind === "start" ||
    targetTab.kind === "start" ||
    draggedTab.pinned !== targetTab.pinned
  ) {
    return;
  }
  tabs.splice(fromIndex, 1);
  tabs.splice(toIndex, 0, draggedTab);
}

const canCloseTab = (tab) => tab.closable && !tab.pinned;

function closeOtherTabs(keepTabId) {
  for (const tab of [...tabs]) {
    if (tab.id !== keepTabId && canCloseTab(tab)) {
      closeTab(tab.id);
    }
  }
}

function closeAllTabs() {
  for (const tab of [...tabs]) {
    if (canCloseTab(tab)) {
      closeTab(tab.id);
    }
  }
}

function closeTab(tabId) {
  const index = tabs.findIndex((tab) => tab.id === tabId);
  if (index === -1 || !tabs[index].closable) {
    return;
  }
  tabs.splice(index, 1);
  if (tabState.activeTabId !== tabId) {
    return;
  }
  const fallbackTab = tabs[index] ?? tabs[index - 1];
  tabState.activeTabId = fallbackTab ? fallbackTab.id : "";
}

async function saveTab(tabId) {
  const tab = tabs.find((entry) => entry.id === tabId);
  if (!tab || tab.kind !== "file") {
    return;
  }
  try {
    if (tab.section && tab.path) {
      await apiScriptsWrite(tab.section, tab.path, tab.content);
    } else {
      const fileName = uniqueFileName(tree.scripts, ensureScriptExtension(tab.title));
      await apiScriptsCreateFile("scripts", fileName);
      await apiScriptsWrite("scripts", fileName, tab.content);
      tab.section = "scripts";
      tab.path = fileName;
      tab.title = fileName;
      await refreshSection("scripts");
    }
  } catch (err) {
    log("error", `Couldn't save ${tab.title}: ${errorMessage(err)}`);
    return;
  }
  tab.dirty = false;
  markOnboardingStep("saved");
  log("system", `Saved ${tab.title}`);
}

const errorMessage = (err) => String(err instanceof Error ? err.message : err);

function ensureScriptExtension(name) {
  return /\.(luau?|moon|txt)$/i.test(name) ? name : `${name.trim().replace(/\s+/g, "_")}.luau`;
}

const FOLDERS_STORAGE_KEY = "potassium.folders";

function loadCollapsedFolders() {
  try {
    const parsed = JSON.parse(localStorage.getItem(FOLDERS_STORAGE_KEY) ?? "[]");
    return new Set(Array.isArray(parsed) ? parsed.filter((entry) => typeof entry === "string") : []);
  } catch {
    return new Set();
  }
}

const collapsedFolders = loadCollapsedFolders();

function syncCollapsedFolders(nodes) {
  for (const node of nodes) {
    if (node.kind !== "folder") {
      continue;
    }
    if (node.expanded) {
      collapsedFolders.delete(node.id);
    } else {
      collapsedFolders.add(node.id);
    }
    syncCollapsedFolders(node.children);
  }
}

function mergeTreeNodes(section, incomingNodes, previousNodes) {
  return incomingNodes.map((node) => {
    const id = `${section}:${node.path}`;
    const existing = previousNodes.find((candidate) => candidate.id === id);
    return {
      id,
      section,
      path: node.path,
      name: node.name,
      kind: node.kind,
      expanded: existing?.expanded ?? !collapsedFolders.has(id),
      children:
        node.kind === "folder"
          ? mergeTreeNodes(section, node.children, existing?.children ?? [])
          : [],
    };
  });
}

function treeSignature(nodes) {
  return nodes
    .map(
      (node) =>
        `${node.kind}:${node.path}${node.children.length ? `[${treeSignature(node.children)}]` : ""}`,
    )
    .join(",");
}

const lastTreeSignature = {
  scripts: null,
  autoexec: null,
};

async function refreshSection(section) {
  try {
    const entries = await apiScriptsList(section);
    const signature = treeSignature(entries);
    if (signature === lastTreeSignature[section]) {
      return;
    }
    lastTreeSignature[section] = signature;
    tree[section] = mergeTreeNodes(section, entries, tree[section]);
  } catch (err) {
    log("error", `Couldn't read ${SECTION_LABELS[section]}: ${errorMessage(err)}`);
  }
}

async function refreshTree() {
  await Promise.all([refreshSection("scripts"), refreshSection("autoexec")]);
}

function findInTree(nodes, predicate) {
  for (const node of nodes) {
    if (predicate(node)) {
      return node;
    }
    const found = findInTree(node.children, predicate);
    if (found) {
      return found;
    }
  }
}

function findNode(nodeId) {
  return (
    findInTree(tree.scripts, (node) => node.id === nodeId) ??
    findInTree(tree.autoexec, (node) => node.id === nodeId)
  );
}

watch(
  tree,
  () => {
    syncCollapsedFolders(tree.scripts);
    syncCollapsedFolders(tree.autoexec);
    for (const folderId of collapsedFolders) {
      const section = folderId.slice(0, folderId.indexOf(":"));
      if (lastTreeSignature[section] !== null && !findNode(folderId)) {
        collapsedFolders.delete(folderId);
      }
    }
    try {
      localStorage.setItem(FOLDERS_STORAGE_KEY, JSON.stringify([...collapsedFolders]));
    } catch {}
  },
  { deep: true },
);

function tabCrumbs(tab) {
  return tab.section && tab.path ? [SECTION_LABELS[tab.section], ...tab.path.split("/")] : [tab.title];
}

function uniqueFileName(siblings, baseName) {
  if (!siblings.some((sibling) => sibling.name === baseName)) {
    return baseName;
  }
  const dotIndex = baseName.lastIndexOf(".");
  const stem = dotIndex > 0 ? baseName.slice(0, dotIndex) : baseName;
  const extension = dotIndex > 0 ? baseName.slice(dotIndex) : "";
  let suffix = 2;
  while (siblings.some((sibling) => sibling.name === `${stem} ${suffix}${extension}`)) {
    suffix++;
  }
  return `${stem} ${suffix}${extension}`;
}

const parentDir = (path) => (path.includes("/") ? path.slice(0, path.lastIndexOf("/")) : "");

function resolveSectionFolder(section, folderPath) {
  if (!folderPath) {
    return {
      siblings: tree[section],
      prefix: "",
    };
  }
  const folderNode = findNode(`${section}:${folderPath}`);
  return {
    siblings: folderNode?.children ?? [],
    prefix: `${folderPath}/`,
  };
}

function expandFolder(section, folderPath) {
  if (!folderPath) {
    return;
  }
  const folderNode = findNode(`${section}:${folderPath}`);
  if (folderNode?.kind === "folder") {
    folderNode.expanded = true;
  }
}

async function createFile(section, folderPath = "", defaultName = "new script.luau") {
  const { siblings, prefix } = resolveSectionFolder(section, folderPath);
  const fullPath = prefix + uniqueFileName(siblings, ensureScriptExtension(defaultName));
  try {
    await apiScriptsCreateFile(section, fullPath, NEW_SCRIPT);
    await refreshSection(section);
  } catch (err) {
    log("error", `Couldn't create the script: ${errorMessage(err)}`);
    return;
  }
  expandFolder(section, folderPath);
  return findNode(`${section}:${fullPath}`);
}

async function createFolder(section, folderPath = "", defaultName = "new folder") {
  const { siblings, prefix } = resolveSectionFolder(section, folderPath);
  const fullPath = prefix + uniqueFileName(siblings, defaultName.trim() || "new folder");
  try {
    await apiScriptsCreateFolder(section, fullPath);
    await refreshSection(section);
  } catch (err) {
    log("error", `Couldn't create the folder: ${errorMessage(err)}`);
    return;
  }
  expandFolder(section, folderPath);
  return findNode(`${section}:${fullPath}`);
}

async function duplicateNode(node) {
  if (node.kind !== "file") {
    return;
  }
  let contents;
  try {
    contents = await apiScriptsRead(node.section, node.path);
  } catch (err) {
    log("error", `Couldn't read ${node.name}: ${errorMessage(err)}`);
    return;
  }
  const folderPath = parentDir(node.path);
  const { siblings, prefix } = resolveSectionFolder(node.section, folderPath);
  const targetPath = prefix + uniqueFileName(siblings, node.name);
  try {
    await apiScriptsCreateFile(node.section, targetPath, contents);
    await refreshSection(node.section);
  } catch (err) {
    log("error", `Couldn't duplicate ${node.name}: ${errorMessage(err)}`);
    return;
  }
  expandFolder(node.section, folderPath);
  return findNode(`${node.section}:${targetPath}`);
}

async function revealNode(node) {
  try {
    await apiScriptsReveal(node.section, node.path);
  } catch (err) {
    log("error", `Couldn't show ${node.name}: ${errorMessage(err)}`);
  }
}

async function deleteNode(nodeId) {
  const node = findNode(nodeId);
  if (!node) {
    return;
  }
  try {
    await apiScriptsDelete(node.section, node.path);
  } catch (err) {
    log("error", `Couldn't delete ${node.name}: ${errorMessage(err)}`);
    return;
  }
  const folderPrefix = `${node.path}/`;
  for (const tab of tabs) {
    if (
      tab.section === node.section &&
      tab.path &&
      (tab.path === node.path || tab.path.startsWith(folderPrefix))
    ) {
      tab.section = null;
      tab.path = null;
      tab.dirty = true;
    }
  }
  await refreshSection(node.section);
}

async function renameNode(nodeId, newName) {
  const node = findNode(nodeId);
  if (!node || !newName.trim()) {
    return;
  }
  const trimmedName = newName.trim();
  const folderPath = parentDir(node.path);
  const targetPath = folderPath ? `${folderPath}/${trimmedName}` : trimmedName;
  if (targetPath === node.path) {
    return;
  }
  try {
    await apiScriptsRename(node.section, node.path, targetPath);
  } catch (err) {
    log("error", `Couldn't rename ${node.name}: ${errorMessage(err)}`);
    return;
  }
  const oldPrefix = `${node.path}/`;
  for (const tab of tabs) {
    if (tab.section !== node.section || !tab.path) {
      continue;
    }
    if (tab.path === node.path) {
      tab.path = targetPath;
      tab.title = trimmedName;
    } else if (tab.path.startsWith(oldPrefix)) {
      tab.path = targetPath + tab.path.slice(node.path.length);
    }
  }
  await refreshSection(node.section);
}

async function moveNode(nodeId, targetSection, targetFolderPath) {
  const node = findNode(nodeId);
  if (!node) {
    return;
  }
  const targetPath = targetFolderPath ? `${targetFolderPath}/${node.name}` : node.name;
  if (
    (targetSection === node.section && targetPath === node.path) ||
    (node.kind === "folder" &&
      targetSection === node.section &&
      (targetFolderPath === node.path || targetFolderPath.startsWith(`${node.path}/`)))
  ) {
    return;
  }
  try {
    await apiScriptsMove(node.section, node.path, targetSection, targetPath);
  } catch (err) {
    log("error", `Couldn't move ${node.name}: ${errorMessage(err)}`);
    return;
  }
  const oldPrefix = `${node.path}/`;
  for (const tab of tabs) {
    if (tab.section !== node.section || !tab.path) {
      continue;
    }
    if (tab.path === node.path) {
      tab.section = targetSection;
      tab.path = targetPath;
    } else if (tab.path.startsWith(oldPrefix)) {
      tab.section = targetSection;
      tab.path = targetPath + tab.path.slice(node.path.length);
    }
  }
  await refreshSection(node.section);
  if (targetSection !== node.section) {
    await refreshSection(targetSection);
  }
}

function log(level, text) {
  logLines.push({
    id: makeId("log"),
    time: new Date().toLocaleTimeString([], { hour12: false }),
    level,
    text,
  });
  const overflow = logLines.length - settings.consoleLimit;
  if (overflow > 0) {
    logLines.splice(0, overflow);
  }
}

function clearLog() {
  logLines.splice(0, logLines.length);
}

const editorActions = {};
const ALL_CLIENTS = "all";
const clients = reactive([]);
const clientNames = reactive({});

function setClientName(pid, name) {
  clientNames[pid] = name;
}

function clientLabel(pid, includePidPrefix = false) {
  const username = clientNames[pid];
  if (settings.showUsernames && username) {
    return username;
  }
  return includePidPrefix ? `PID ${pid}` : pid;
}

function setClients(nextClients) {
  clients.splice(0, clients.length, ...nextClients);
  for (const pid of Object.keys(clientNames)) {
    if (!nextClients.includes(pid)) {
      delete clientNames[pid];
    }
  }
  if (nextClients.length) {
    markOnboardingStep("attached");
    if (
      session.client !== ALL_CLIENTS &&
      (session.client === null || !nextClients.includes(session.client))
    ) {
      session.client = nextClients[0];
    }
  } else {
    session.client = null;
  }
}

function selectClient(clientId) {
  session.client = clientId;
}

const attaching = ref(false);
const mismatch = ref(null);
const repair = reactive({
  running: false,
  label: "",
  percent: 0,
  error: "",
  done: false,
});

async function attach() {
  if (attaching.value) {
    return;
  }
  attaching.value = true;
  try {
    await apiAttach();
  } catch (err) {
    if (isAttachError(err) && err.kind === "channelMismatch") {
      mismatch.value = {
        pid: err.pid,
        installDir: err.installDir,
      };
      Object.assign(repair, {
        running: false,
        label: "",
        percent: 0,
        error: "",
        done: false,
      });
    } else {
      const message =
        isAttachError(err) && err.kind === "message"
          ? err.message
          : String(err instanceof Error ? err.message : err);
      log("error", message);
    }
  } finally {
    attaching.value = false;
  }
}

function dismissMismatch() {
  if (!repair.running) {
    mismatch.value = null;
  }
}

async function resolveMismatch() {
  const currentMismatch = mismatch.value;
  if (!currentMismatch || !currentMismatch.installDir || repair.running) {
    return;
  }
  Object.assign(repair, {
    running: true,
    label: "Starting up",
    percent: 0,
    error: "",
    done: false,
  });
  const unlistenProgress = await onTauriEvent("repair-progress", (progress) => {
    repair.label = progress.label;
    repair.percent = progress.percent;
  });
  try {
    const installedVersion = await apiRepairClient(currentMismatch.pid, currentMismatch.installDir);
    repair.done = true;
    repair.percent = 100;
    repair.label = `Now on ${installedVersion}. Start Roblox and attach again.`;
    log("system", `Client updated to ${installedVersion}. Start Roblox and attach again.`);
  } catch (err) {
    repair.error = String(err instanceof Error ? err.message : err);
    log("error", `Couldn't fix the client: ${repair.error}`);
  } finally {
    unlistenProgress();
    repair.running = false;
  }
}

async function killSelected() {
  const targetPids = (session.client === ALL_CLIENTS ? [...clients] : [session.client ?? ""])
    .map(Number)
    .filter((pid) => Number.isFinite(pid) && pid > 0);
  if (!targetPids.length) {
    return;
  }
  try {
    await apiKillClients(targetPids);
    log(
      "system",
      targetPids.length === 1
        ? `Closed client ${targetPids[0]}.`
        : `Closed ${targetPids.length} clients.`,
    );
  } catch (err) {
    log("error", String(err instanceof Error ? err.message : err));
  }
}

async function detach() {
  try {
    await apiDetach();
    log("system", "Detached.");
  } catch (err) {
    log("error", String(err instanceof Error ? err.message : err));
  }
}

function configSnapshot() {
  return {
    MiniMap: settings.minimap,
    SmoothCursor: settings.smoothCursor,
    SmoothScrolling: settings.smoothScrolling,
    EditorFolding: settings.folding,
    FontLigatures: settings.fontLigatures,
    Wordwrap: settings.wordWrap,
    AlwaysOnTop: settings.alwaysOnTop,
    AutoAttach: settings.autoAttach,
    RakNet: settings.rakNet,
    BlockPurchases: settings.purchases === "prompt",
    Console: settings.showConsole,
    RedirectOutput: settings.redirectOutput,
    RedirectErrors: settings.redirectErrors,
    ClearOnTp: settings.clearOnTeleport,
  };
}

function syncConfig() {
  apiSetConfig(configSnapshot());
}

async function runSource(source, targetPid) {
  if (!source.trim()) {
    log("warn", "Nothing to run, the script is empty.");
    return;
  }
  if (!clients.length) {
    log("error", "No client attached, attach before running a script.");
    return;
  }
  try {
    await apiRunScript(targetPid ?? session.client, source);
    markOnboardingStep("ran");
  } catch (err) {
    log("error", String(err instanceof Error ? err.message : err));
  }
}

async function runMaybeMoonscript(tabMeta, source, targetPid) {
  if (!isMoonscriptTab(tabMeta)) {
    await runSource(source, targetPid);
    return;
  }
  let compiledLua;
  try {
    compiledLua = await apiCompileMoonscript(source);
  } catch (err) {
    log("error", `MoonScript compile error: ${errorMessage(err)}`);
    return;
  }
  await runSource(compiledLua, targetPid);
}

async function runTab(tabId, targetPid) {
  const tab = tabs.find((entry) => entry.id === tabId);
  if (!tab || tab.kind !== "file" || isMarkdownTab(tab)) {
    log("warn", "Nothing to run, open a script first.");
    return;
  }
  await runMaybeMoonscript(tab, tab.content, targetPid);
}

async function runActiveTab() {
  const tab = activeTab.value;
  if (!activeTabRuns.value || !tab) {
    log("warn", "Nothing to run, open a script first.");
    return;
  }
  await runMaybeMoonscript(tab, tab.content);
}

async function runActiveSelection(selectedSource) {
  const tab = activeTab.value;
  if (!activeTabRuns.value || !tab) {
    log("warn", "Nothing to run, open a script first.");
    return;
  }
  await runMaybeMoonscript(tab, selectedSource);
}

async function runNode(node) {
  if (node.kind !== "file") {
    return;
  }
  const openTab = tabs.find((tab) => tab.section === node.section && tab.path === node.path);
  let source = openTab?.content;
  if (source === undefined) {
    try {
      source = await apiScriptsRead(node.section, node.path);
    } catch (err) {
      log("error", `Couldn't read ${node.name}: ${errorMessage(err)}`);
      return;
    }
  }
  await runMaybeMoonscript({ path: node.path, title: node.name }, source);
}

export {
  ALL_CLIENTS,
  NEW_SCRIPT,
  RECENT_LIMIT,
  SECTION_LABELS,
  activateTab,
  activeTab,
  activeTabId,
  activeTabRuns,
  attach,
  attaching,
  checkReleaseNotes,
  clearLog,
  clientLabel,
  clientNames,
  clients,
  closeAllTabs,
  closeOtherTabs,
  closeTab,
  configSnapshot,
  createFile,
  createFolder,
  cursor,
  deleteNode,
  detach,
  dismissMismatch,
  duplicateNode,
  editorActions,
  findNode,
  importFromPreviousVersion,
  killSelected,
  layout,
  log,
  logLines,
  mismatch,
  moveNode,
  moveTabBefore,
  newUntitled,
  openChat,
  openExplore,
  openNode,
  openReleaseNotes,
  openScratch,
  openSettings,
  recentFiles,
  refreshSection,
  refreshTree,
  renameNode,
  repair,
  resolveMismatch,
  revealNode,
  runActiveSelection,
  runActiveTab,
  runNode,
  runSource,
  runTab,
  saveTab,
  selectClient,
  session,
  setClientName,
  setClients,
  shouldShowNotes,
  showingMarkdownSource,
  snapPanelHeight,
  syncConfig,
  tabCrumbs,
  tabs,
  toggleChat,
  toggleMarkdownSource,
  togglePin,
  tree,
};
