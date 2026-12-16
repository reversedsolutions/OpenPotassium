/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/lib/bootstrap.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:381..392]
// Tauri event listeners, MCP tabs bridge, MCP lifecycle watcher, window watcher, auto-attach

import { watch } from "vue";
import {
  MCP_REQUEST_EVENT,
  apiAttach,
  apiMcpReply,
  apiMcpStatus,
  apiSetAlwaysOnTop,
  apiSetMcpEnabled,
  apiSetMultiInstance,
  apiWsClients,
  apiWsListening,
  isTauri,
  onTauriEvent,
} from "./ipc.js";
import { mcpState, settings } from "../state/settings.js";
import {
  activateTab,
  activeTabId,
  clearLog,
  closeTab,
  log,
  newUntitled,
  setClientName,
  setClients,
  syncConfig,
  tabs,
} from "../state/workspace.js";

function serializeTabInfo(tab) {
  return {
    id: tab.id,
    title: tab.title,
    kind: tab.kind,
    path: tab.path ?? undefined,
    dirty: tab.dirty,
    active: tab.id === activeTabId.value,
    pinned: tab.pinned,
  };
}

function requireTab(tabId) {
  const tab = tabs.find((entry) => entry.id === tabId);
  if (!tab) {
    throw new Error(
      `No open tab has the id ${tabId}. Call tabs with action list for the current ids.`,
    );
  }
  return tab;
}

function requireScriptTab(tabId) {
  const tab = requireTab(tabId);
  if (tab.kind !== "file") {
    throw new Error(`${tab.title} is not a script tab, so it has no text.`);
  }
  return tab;
}

async function replaceTabContent(tab, content) {
  const { monaco } = await import("../editor/monacoSetup.js");
  const model = monaco.editor.getModel(monaco.Uri.parse(`inmemory://potassium/${tab.id}.luau`));
  if (!model) {
    tab.content = content;
    tab.dirty = true;
    return;
  }
  model.pushStackElement();
  model.pushEditOperations(
    [],
    [
      {
        range: model.getFullModelRange(),
        text: content,
      },
    ],
    () => null,
  );
  model.pushStackElement();
}

async function handleMcpTabsAction(args) {
  switch (args.action) {
    case "list": {
      const serialized = tabs.map(serializeTabInfo);
      return {
        tabs: serialized,
        message: `${serialized.length} tab${serialized.length === 1 ? "" : "s"} open.`,
      };
    }
    case "read": {
      const tab = requireScriptTab(args.id);
      return {
        tab: serializeTabInfo(tab),
        content: tab.content,
        message: `Read ${tab.title}.`,
      };
    }
    case "open": {
      const created = newUntitled();
      const tab = requireTab(created.id);
      const customTitle = args.title?.trim();
      if (customTitle) {
        tab.title = customTitle;
      }
      if (typeof args.content === "string") {
        tab.content = args.content;
        tab.dirty = true;
      }
      return {
        tab: serializeTabInfo(tab),
        message: `Opened ${tab.title}.`,
      };
    }
    case "write": {
      const tab = requireScriptTab(args.id);
      await replaceTabContent(tab, args.content ?? "");
      return {
        tab: serializeTabInfo(tab),
        message: `Replaced the text of ${tab.title}.`,
      };
    }
    case "activate": {
      const tab = requireTab(args.id);
      activateTab(tab.id);
      return {
        tab: serializeTabInfo(tab),
        message: `Switched to ${tab.title}.`,
      };
    }
    case "close": {
      const tab = requireTab(args.id);
      if (!tab.closable) {
        throw new Error(`${tab.title} cannot be closed.`);
      }
      if (tab.dirty) {
        throw new Error(`${tab.title} has unsaved changes, so it was left open.`);
      }
      const title = tab.title;
      closeTab(tab.id);
      return {
        message: `Closed ${title}.`,
      };
    }
    default:
      throw new Error(`Unknown tab action: ${String(args.action)}.`);
  }
}

async function handleMcpRequest(request) {
  try {
    if (request.kind !== "tabs") {
      throw new Error(`Unknown request: ${request.kind}.`);
    }
    const result = await handleMcpTabsAction(request.args);
    await apiMcpReply(request.id, true, result);
  } catch (err) {
    await apiMcpReply(request.id, false, null, err instanceof Error ? err.message : String(err));
  }
}

let eventsBound = false;

async function bindBackendEvents() {
  if (eventsBound || !isTauri) {
    return;
  }
  eventsBound = true;

  await onTauriEvent("clients-changed", (clientPids) => {
    setClients(clientPids);
  });
  await onTauriEvent("client-authed", (pid) => {
    log("system", `Client ${pid} attached.`);
  });
  await onTauriEvent("client-named", ({ pid, name }) => {
    setClientName(pid, name);
  });
  await onTauriEvent("console", ({ level, text }) => {
    log(normalizeLogLevel(level), text);
  });
  await onTauriEvent("console-clear", () => {
    clearLog();
  });
  await onTauriEvent(MCP_REQUEST_EVENT, (request) => {
    handleMcpRequest(request);
  });

  if (!(await apiWsListening())) {
    log(
      "error",
      "Can't listen for game clients. Another copy of Potassium is probably still running; close it and clients will attach again.",
    );
  }
  setClients(await apiWsClients());
  syncConfig();
  watch(settings, syncConfig, { deep: true });
  watchWindowState();
  startAutoAttachLoop();
  watchMcpConfig();
}

function watchMcpConfig() {
  let requestSeq = 0;
  watch(
    () => [settings.mcpEnabled, settings.mcpPort],
    async ([enabled, port]) => {
      const seq = ++requestSeq;
      mcpState.pending = true;
      mcpState.error = "";
      try {
        const status = await apiSetMcpEnabled(enabled, port);
        if (seq !== requestSeq) {
          return;
        }
        Object.assign(mcpState, status, {
          pending: false,
          error: "",
        });
      } catch (err) {
        if (seq !== requestSeq) {
          return;
        }
        const message = err instanceof Error ? err.message : String(err);
        mcpState.enabled = false;
        mcpState.port = port;
        mcpState.url = `http://127.0.0.1:${port}/mcp`;
        mcpState.pending = false;
        mcpState.error = message;
        log("error", `MCP server: ${message}`);
        try {
          const status = await apiMcpStatus();
          if (seq === requestSeq) {
            mcpState.token = status.token;
          }
        } catch {}
      }
    },
    { immediate: true },
  );
}

function watchWindowState() {
  let requestSeq = 0;

  async function applyAlwaysOnTop(enabled, { tries = 8 } = {}) {
    const seq = ++requestSeq;
    for (let attempt = 0; attempt < tries; attempt += 1) {
      try {
        if (await apiSetAlwaysOnTop(enabled)) {
          reassertAlwaysOnTop(enabled, seq);
          return;
        }
      } catch {}
      if (seq !== requestSeq) {
        return;
      }
      await new Promise((resolve) => window.setTimeout(resolve, 100 * (attempt + 1)));
      if (seq !== requestSeq) {
        return;
      }
    }
  }

  async function reassertAlwaysOnTop(enabled, seq) {
    for (const delayMs of [250, 1000, 3000]) {
      await new Promise((resolve) => window.setTimeout(resolve, delayMs));
      if (seq !== requestSeq) {
        return;
      }
      try {
        await apiSetAlwaysOnTop(enabled);
      } catch {}
    }
  }

  watch(
    () => settings.alwaysOnTop,
    (enabled) => void applyAlwaysOnTop(enabled),
    { immediate: true },
  );
  window.addEventListener("focus", () => {
    if (settings.alwaysOnTop) {
      applyAlwaysOnTop(true, { tries: 1 });
    }
  });
  watch(
    () => settings.multiInstance,
    (enabled) => {
      apiSetMultiInstance(enabled).catch(() => {});
    },
    { immediate: true },
  );
}

function startAutoAttachLoop() {
  let intervalId;
  let attachInFlight = false;

  const tryAttach = async () => {
    if (attachInFlight) {
      return;
    }
    attachInFlight = true;
    try {
      await apiAttach(true);
    } catch {
    } finally {
      attachInFlight = false;
    }
  };

  watch(
    () => settings.autoAttach,
    (enabled) => {
      window.clearInterval(intervalId);
      if (enabled) {
        tryAttach();
        intervalId = window.setInterval(tryAttach, 3000);
      }
    },
    { immediate: true },
  );
}

function normalizeLogLevel(level) {
  switch (level) {
    case "error":
      return "error";
    case "warn":
    case "warning":
      return "warn";
    case "system":
      return "system";
    default:
      return "info";
  }
}

export { bindBackendEvents, watchMcpConfig, watchWindowState, startAutoAttachLoop };
