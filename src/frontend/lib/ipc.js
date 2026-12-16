/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/lib/ipc.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part1:109..161]
// Complete Tauri v2 IPC client (all 37 Potassium commands + Explore APIs)

import { invoke } from "@tauri-apps/api/core";
import { listen } from "@tauri-apps/api/event";

const isTauri = "__TAURI_INTERNALS__" in window;

function apiLogin(username, password) {
  return isTauri
    ? invoke("login", { username, password })
    : Promise.reject(new Error("Login requires the desktop app."));
}

function apiLogout() {
  return isTauri ? invoke("logout") : Promise.resolve();
}

function apiSessionStatus() {
  return isTauri
    ? invoke("session_status")
    : Promise.resolve({
        valid: false,
        username: null,
      });
}

function apiDownloadBinaries() {
  return isTauri ? invoke("download_binaries") : Promise.resolve();
}

function apiCheckForUpdate() {
  return isTauri ? invoke("check_for_update") : Promise.resolve(false);
}

async function closeCurrentWindow() {
  if (!isTauri) {
    return;
  }
  const { getCurrentWindow } = await import("@tauri-apps/api/window");
  await getCurrentWindow().close();
}

function apiSetMultiInstance(enabled) {
  return isTauri ? invoke("set_multi_instance", { enabled }) : Promise.resolve();
}

function apiSetAlwaysOnTop(on) {
  return isTauri ? invoke("set_always_on_top", { on }) : Promise.resolve(true);
}

function apiWsListening() {
  return isTauri ? invoke("ws_listening") : Promise.resolve(true);
}

function apiLegacyImport() {
  return isTauri
    ? invoke("legacy_import")
    : Promise.resolve({
        settings: null,
        scripts: 0,
      });
}

function apiReleaseNotes() {
  return isTauri ? invoke("release_notes") : Promise.resolve(null);
}

function apiWsClients() {
  return isTauri ? invoke("ws_clients") : Promise.resolve([]);
}

function apiRunScript(pid, source) {
  return isTauri
    ? invoke("run_script", { pid, source })
    : Promise.reject(new Error("Running requires the desktop app."));
}

function isAttachError(value) {
  return typeof value === "object" && value !== null && "kind" in value;
}

function apiAttach(auto = false) {
  return isTauri
    ? invoke("attach", { auto })
    : Promise.reject(new Error("Attaching requires the desktop app."));
}

function apiRepairClient(pid, installDir) {
  return isTauri
    ? invoke("repair_client", { pid, installDir })
    : Promise.reject(new Error("Repairing requires the desktop app."));
}

function apiKillClients(pids) {
  return isTauri ? invoke("kill_clients", { pids }) : Promise.resolve();
}

function apiDetach() {
  return isTauri ? invoke("detach") : Promise.resolve();
}

function apiIntegrationsStatus() {
  return isTauri ? invoke("integrations_status") : Promise.resolve([]);
}

function apiIntegrationConnect(client) {
  return isTauri ? invoke("integration_connect", { client }) : Promise.resolve();
}

function apiIntegrationDisconnect(client) {
  return isTauri ? invoke("integration_disconnect", { client }) : Promise.resolve();
}

function apiSetConfig(snapshot) {
  return isTauri ? invoke("set_config", { snapshot }) : Promise.resolve();
}

function apiMcpStatus() {
  return isTauri
    ? invoke("mcp_status")
    : Promise.resolve({
        enabled: false,
        port: 8225,
        url: "http://127.0.0.1:8225/mcp",
        token: "",
      });
}

function apiSetMcpEnabled(enabled, port) {
  return isTauri
    ? invoke("set_mcp_enabled", { enabled, port })
    : Promise.resolve({
        enabled: false,
        port,
        url: `http://127.0.0.1:${port}/mcp`,
        token: "",
      });
}

const EXPLORE_SOURCES = [
  {
    id: "scriptblox",
    label: "ScriptBlox",
    site: "scriptblox.com",
  },
  {
    id: "robloxscripts",
    label: "RobloxScripts",
    site: "robloxscripts.com",
  },
];

const EXPLORE_SORTS = [
  {
    id: "newest",
    label: "Newest",
    sources: ["scriptblox", "robloxscripts"],
  },
  {
    id: "views",
    label: "Most viewed",
    sources: ["scriptblox", "robloxscripts"],
  },
  {
    id: "likes",
    label: "Most liked",
    sources: ["robloxscripts"],
  },
  {
    id: "trending",
    label: "Trending",
    sources: ["robloxscripts"],
  },
];

function buildScriptBloxUrl(query, page, filters) {
  const url = new URL(
    query ? "https://scriptblox.com/api/script/search" : "https://scriptblox.com/api/script/fetch",
  );
  if (query) {
    url.searchParams.set("q", query);
  }
  url.searchParams.set("page", String(page));
  if (filters.access === "free") {
    url.searchParams.set("mode", "free");
  }
  if (filters.access === "paid") {
    url.searchParams.set("mode", "paid");
  }
  if (filters.access === "key") {
    url.searchParams.set("key", "1");
  }
  if (filters.verified) {
    url.searchParams.set("verified", "1");
  }
  if (filters.universal) {
    url.searchParams.set("universal", "1");
  }
  url.searchParams.set("sortBy", filters.sort === "views" ? "views" : "createdAt");
  url.searchParams.set("order", "desc");
  return url.toString();
}

function buildRobloxScriptsUrl(query, page, filters) {
  const url = new URL("https://robloxscripts.com/api/v1/scripts");
  if (query) {
    url.searchParams.set("q", query.slice(0, 100));
  }
  url.searchParams.set("page", String(page));
  url.searchParams.set("limit", "24");
  if (filters.access !== "any") {
    url.searchParams.set("access", filters.access);
  }
  if (filters.verified) {
    url.searchParams.set("verified", "true");
  }
  const sortMap = {
    newest: "newest",
    views: "most-viewed",
    likes: "most-liked",
    trending: "trending",
  };
  url.searchParams.set("sort", sortMap[filters.sort]);
  return url.toString();
}

function asString(value) {
  return typeof value === "string" ? value : "";
}

function asNumber(value) {
  return typeof value === "number" ? value : 0;
}

function normalizeScriptBloxItem(raw) {
  const game = raw.game;
  const image = asString(raw.image) || asString(game?.imageUrl);
  return {
    id: asString(raw._id),
    title: asString(raw.title),
    game: asString(game?.name) || "Universal",
    image: image && !image.startsWith("http") ? `https://scriptblox.com${image}` : image,
    verified: raw.verified === true,
    key: raw.key === true,
    paid: raw.scriptType === "paid",
    universal: raw.isUniversal === true,
    patched: raw.isPatched === true,
    views: asNumber(raw.views),
    script: asString(raw.script),
  };
}

function normalizeRobloxScriptsItem(raw) {
  const game = raw.game;
  const gameNames = Array.isArray(raw.games)
    ? raw.games.filter((entry) => typeof entry === "string")
    : [];
  const author = raw.author;
  return {
    id: asString(raw.id),
    title: asString(raw.title),
    game:
      asString(game?.name) ||
      (gameNames.length > 1 ? `${gameNames.length} games` : asString(gameNames[0])) ||
      "Universal",
    image: asString(raw.image),
    verified: author?.verified === true,
    key: raw.accessType === "key",
    paid: raw.accessType === "paid",
    universal: raw.isUniversal === true,
    patched: false,
    views: asNumber(raw.views),
    script: asString(raw.script),
  };
}

async function fetchExploreScripts(source, query, page, filters) {
  if (!isTauri) {
    return {
      scripts: [],
      totalPages: 0,
    };
  }
  const trimmedQuery = query.trim();
  if (source === "robloxscripts") {
    const response = await invoke("explore_fetch", {
      url: buildRobloxScriptsUrl(trimmedQuery, page, filters),
    });
    const items = Array.isArray(response.data) ? response.data : [];
    const pagination = response.pagination;
    return {
      scripts: items.map(normalizeRobloxScriptsItem),
      totalPages: asNumber(pagination?.pages),
    };
  }
  const response = await invoke("explore_fetch", {
    url: buildScriptBloxUrl(trimmedQuery, page, filters),
  });
  const items = Array.isArray(response.result?.scripts) ? response.result.scripts : [];
  return {
    scripts: items.map(normalizeScriptBloxItem),
    totalPages: asNumber(response.result?.totalPages),
  };
}

function apiLuauComplete(source, line, column) {
  return isTauri ? invoke("luau_complete", { source, line, column }) : Promise.resolve([]);
}

function apiCompileMoonscript(source) {
  return isTauri
    ? invoke("compile_moonscript", { source })
    : Promise.reject(new Error("Compiling requires the desktop app."));
}

function apiScriptsList(section) {
  return isTauri ? invoke("scripts_list", { section }) : Promise.resolve([]);
}

function apiScriptsRead(section, path) {
  return isTauri ? invoke("scripts_read", { section, path }) : Promise.resolve("");
}

function apiScriptsWrite(section, path, content) {
  return isTauri ? invoke("scripts_write", { section, path, content }) : Promise.resolve();
}

function apiScriptsCreateFile(section, path, contents = "") {
  return isTauri ? invoke("scripts_create_file", { section, path, contents }) : Promise.resolve();
}

function apiScriptsCreateFolder(section, path) {
  return isTauri ? invoke("scripts_create_folder", { section, path }) : Promise.resolve();
}

function apiScriptsReveal(section, path) {
  return isTauri ? invoke("scripts_reveal", { section, path }) : Promise.resolve();
}

function apiScriptsDelete(section, path) {
  return isTauri ? invoke("scripts_delete", { section, path }) : Promise.resolve();
}

function apiScriptsRename(section, from, to) {
  return isTauri ? invoke("scripts_rename", { section, from, to }) : Promise.resolve();
}

function apiLuauDiagnostics(source) {
  return isTauri ? invoke("luau_diagnostics", { source }) : Promise.resolve([]);
}

function apiScriptsMove(fromSection, from, toSection, to) {
  return isTauri
    ? invoke("scripts_move", { fromSection, from, toSection, to })
    : Promise.resolve();
}

const CHAT_DELTA_EVENT = "chat-delta";

function apiChatSend(messages) {
  return isTauri
    ? invoke("chat_send", { messages })
    : Promise.reject(new Error("The assistant needs the desktop app."));
}

const MCP_REQUEST_EVENT = "mcp-request";

function apiMcpReply(id, ok, value, error) {
  return isTauri
    ? invoke("mcp_reply", {
        id,
        ok,
        value: value ?? null,
        error: error ?? null,
      })
    : Promise.resolve();
}

function apiChatCancel() {
  return isTauri ? invoke("chat_cancel") : Promise.resolve();
}

function onTauriEvent(eventName, handler) {
  return isTauri
    ? listen(eventName, (event) => handler(event.payload))
    : Promise.resolve(() => {});
}

async function openExternalUrl(url) {
  if (!isTauri) {
    return;
  }
  const { openUrl } = await import("@tauri-apps/plugin-opener");
  await openUrl(url);
}

export {
  isTauri,
  apiLogin,
  apiLogout,
  apiSessionStatus,
  apiDownloadBinaries,
  apiCheckForUpdate,
  closeCurrentWindow,
  apiSetMultiInstance,
  apiSetAlwaysOnTop,
  apiWsListening,
  apiLegacyImport,
  apiReleaseNotes,
  apiWsClients,
  apiRunScript,
  isAttachError,
  apiAttach,
  apiRepairClient,
  apiKillClients,
  apiDetach,
  apiIntegrationsStatus,
  apiIntegrationConnect,
  apiIntegrationDisconnect,
  apiSetConfig,
  apiMcpStatus,
  apiSetMcpEnabled,
  EXPLORE_SOURCES,
  EXPLORE_SORTS,
  fetchExploreScripts,
  apiLuauComplete,
  apiCompileMoonscript,
  apiScriptsList,
  apiScriptsRead,
  apiScriptsWrite,
  apiScriptsCreateFile,
  apiScriptsCreateFolder,
  apiScriptsReveal,
  apiScriptsDelete,
  apiScriptsRename,
  apiLuauDiagnostics,
  apiScriptsMove,
  CHAT_DELTA_EVENT,
  apiChatSend,
  MCP_REQUEST_EVENT,
  apiMcpReply,
  apiChatCancel,
  onTauriEvent,
  openExternalUrl,
};
