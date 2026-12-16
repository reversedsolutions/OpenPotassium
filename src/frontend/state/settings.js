/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/state/settings.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part1:47..88]
// Original module: settings & theme reactive state

import { computed, reactive, ref, watch } from "vue";

const THEMES = [
  { id: "dark", label: "Dark", dark: true },
  { id: "light", label: "Light", dark: false },
  { id: "dracula", label: "Dracula", dark: true },
  { id: "nord", label: "Nord", dark: true },
  { id: "gruvbox", label: "Gruvbox Dark", dark: true },
  { id: "catppuccin", label: "Catppuccin Mocha", dark: true },
  { id: "tokyo-night", label: "Tokyo Night", dark: true },
  { id: "one-dark", label: "One Dark", dark: true },
  { id: "monokai", label: "Monokai", dark: true },
  { id: "github-dark", label: "GitHub Dark", dark: true },
  { id: "rose-pine", label: "Rosé Pine", dark: true },
  { id: "halloween", label: "Halloween", dark: true },
  { id: "winter", label: "Winter", dark: true },
  { id: "solarized-light", label: "Solarized Light", dark: false },
  { id: "sirmeme", label: "SirMeme", dark: true },
  { id: "hollywood-novo", label: "Hollywood Novo", dark: true },
  { id: "potassium-classic", label: "Potassium Classic", dark: true },
  { id: "windows-xp", label: "Windows XP", dark: false },
  { id: "windows-vista", label: "Windows Vista", dark: false },
  { id: "script-ware", label: "Script-Ware", dark: true, hidden: true },
];

const THEME_IDS = THEMES.map((theme) => theme.id);

const DEFAULT_SETTINGS = Object.freeze({
  theme: "system",
  zoom: 1,
  streamerMode: false,
  tooltips: false,
  customBase: "dark",
  customColors: {},
  customCss: "",
  customName: "",
  savedThemes: [],
  fontSize: 15,
  indentWidth: 4,
  insertSpaces: true,
  wordWrap: false,
  minimap: false,
  lineNumbers: true,
  bracketColors: true,
  smoothCursor: true,
  smoothScrolling: true,
  folding: true,
  stickyScroll: false,
  fontLigatures: false,
  autocomplete: true,
  diagnostics: true,
  explorerSide: "left",
  alwaysOnTop: false,
  autoAttach: false,
  multiInstance: true,
  rakNet: false,
  showUsernames: true,
  purchases: "prompt",
  mcpEnabled: false,
  mcpPort: 8225,
  exploreSource: "scriptblox",
  showConsole: true,
  consoleTimestamps: true,
  consoleLimit: 500,
  redirectOutput: true,
  redirectErrors: true,
  clearOnTeleport: false,
});

const ZOOM_LEVELS = [0.7, 0.8, 0.9, 1, 1.1, 1.25, 1.5, 1.75, 2];
const INDENT_WIDTHS = [2, 4, 8];
const FONT_SIZE_RANGE = { min: 10, max: 24 };
const CONSOLE_LIMIT_RANGE = { min: 50, max: 5000 };
const MCP_PORT_RANGE = { min: 1024, max: 65535 };

const SETTINGS_STORAGE_KEY = "potassium.settings";

const clampInt = (value, min, max) => Math.min(max, Math.max(min, Math.round(value)));

function sanitizeSettings(draft) {
  draft.fontSize = clampInt(draft.fontSize, FONT_SIZE_RANGE.min, FONT_SIZE_RANGE.max);
  draft.consoleLimit = clampInt(
    draft.consoleLimit,
    CONSOLE_LIMIT_RANGE.min,
    CONSOLE_LIMIT_RANGE.max,
  );
  draft.mcpPort = clampInt(draft.mcpPort, MCP_PORT_RANGE.min, MCP_PORT_RANGE.max);

  if (!INDENT_WIDTHS.includes(draft.indentWidth)) {
    draft.indentWidth = DEFAULT_SETTINGS.indentWidth;
  }
  if (!ZOOM_LEVELS.includes(draft.zoom)) {
    draft.zoom = DEFAULT_SETTINGS.zoom;
  }
  if (
    draft.theme !== "system" &&
    draft.theme !== "custom" &&
    !draft.theme.startsWith("saved:") &&
    !THEME_IDS.includes(draft.theme)
  ) {
    draft.theme = DEFAULT_SETTINGS.theme;
  }
  if (!THEME_IDS.includes(draft.customBase)) {
    draft.customBase = DEFAULT_SETTINGS.customBase;
  }

  if (
    typeof draft.customColors !== "object" ||
    draft.customColors === null ||
    Array.isArray(draft.customColors)
  ) {
    draft.customColors = {};
  } else {
    draft.customColors = Object.fromEntries(
      Object.entries(draft.customColors)
        .filter(([token, value]) => token.startsWith("--") && typeof value === "string" && value.length <= 200)
        .slice(0, 64),
    );
  }

  if (typeof draft.customCss !== "string") {
    draft.customCss = "";
  }
  if (draft.customCss.length > 50000) {
    draft.customCss = draft.customCss.slice(0, 50000);
  }

  if (typeof draft.customName !== "string") {
    draft.customName = "";
  }
  draft.customName = draft.customName.slice(0, 48);

  if (!Array.isArray(draft.savedThemes)) {
    draft.savedThemes = [];
  }
  draft.savedThemes = draft.savedThemes
    .filter(
      (entry) =>
        !!entry &&
        typeof entry === "object" &&
        typeof entry.id === "string" &&
        typeof entry.name === "string" &&
        THEME_IDS.includes(entry.base) &&
        typeof entry.css === "string" &&
        !!entry.colors &&
        typeof entry.colors === "object" &&
        !Array.isArray(entry.colors),
    )
    .slice(0, 32)
    .map((entry) => ({
      id: entry.id.slice(0, 32),
      name: entry.name.slice(0, 48),
      base: entry.base,
      colors: Object.fromEntries(
        Object.entries(entry.colors)
          .filter(
            ([token, value]) => token.startsWith("--") && typeof value === "string" && value.length <= 200,
          )
          .slice(0, 64),
      ),
      css: entry.css.slice(0, 50000),
    }));

  if (
    draft.theme.startsWith("saved:") &&
    !draft.savedThemes.some((entry) => `saved:${entry.id}` === draft.theme)
  ) {
    draft.theme = DEFAULT_SETTINGS.theme;
  }
  if (draft.explorerSide !== "left" && draft.explorerSide !== "right") {
    draft.explorerSide = DEFAULT_SETTINGS.explorerSide;
  }
  if (draft.purchases !== "prompt" && draft.purchases !== "allow") {
    draft.purchases = DEFAULT_SETTINGS.purchases;
  }
  if (draft.exploreSource !== "scriptblox" && draft.exploreSource !== "robloxscripts") {
    draft.exploreSource = DEFAULT_SETTINGS.exploreSource;
  }

  return draft;
}

function loadSettings() {
  const loaded = { ...DEFAULT_SETTINGS };
  try {
    const parsed = JSON.parse(localStorage.getItem(SETTINGS_STORAGE_KEY) ?? "{}");
    for (const key of Object.keys(DEFAULT_SETTINGS)) {
      const candidate = parsed[key];
      if (candidate !== undefined && typeof candidate === typeof DEFAULT_SETTINGS[key]) {
        Object.assign(loaded, { [key]: candidate });
      }
    }
  } catch {}
  return sanitizeSettings(loaded);
}

const settings = reactive(loadSettings());

const SEASON_STORAGE_KEY = "potassium.season";

function currentSeason(now) {
  const month = now.getMonth();
  const year = now.getFullYear();
  if (month === 9) {
    return { theme: "halloween", stamp: `${year}-10` };
  }
  if (month >= 10) {
    return { theme: "winter", stamp: `${year}-11` };
  }
  if (month === 0) {
    return { theme: "winter", stamp: `${year - 1}-11` };
  }
  return null;
}

function loadSeasonState() {
  try {
    const raw = localStorage.getItem(SEASON_STORAGE_KEY);
    return raw ? JSON.parse(raw) : null;
  } catch {
    return null;
  }
}

function applySeasonalTheme() {
  const season = currentSeason(new Date());
  const storedSeason = loadSeasonState();
  const isUsingStoredSeasonTheme = storedSeason
    ? settings.theme === (storedSeason.theme ?? "halloween")
    : false;

  try {
    if (season && storedSeason?.applied !== season.stamp) {
      const previousTheme =
        storedSeason && isUsingStoredSeasonTheme ? storedSeason.previous : settings.theme;
      localStorage.setItem(
        SEASON_STORAGE_KEY,
        JSON.stringify({
          applied: season.stamp,
          previous: previousTheme,
          theme: season.theme,
        }),
      );
      settings.theme = season.theme;
    } else if (!season && storedSeason) {
      localStorage.removeItem(SEASON_STORAGE_KEY);
      if (isUsingStoredSeasonTheme) {
        settings.theme = storedSeason.previous;
      }
    }
  } catch {}
}

const mcpState = reactive({
  enabled: false,
  port: DEFAULT_SETTINGS.mcpPort,
  url: `http://127.0.0.1:${DEFAULT_SETTINGS.mcpPort}/mcp`,
  token: "",
  pending: false,
  error: "",
});

const LEGACY_SETTING_MAP = {
  MiniMap: "minimap",
  SmoothCursor: "smoothCursor",
  SmoothScrolling: "smoothScrolling",
  EditorFolding: "folding",
  FontLigatures: "fontLigatures",
  Wordwrap: "wordWrap",
  AlwaysOnTop: "alwaysOnTop",
  AutoAttach: "autoAttach",
  RakNet: "rakNet",
  Console: "showConsole",
  RedirectOutput: "redirectOutput",
  RedirectErrors: "redirectErrors",
  ClearOnTp: "clearOnTeleport",
};

const MIGRATED_STORAGE_KEY = "potassium.migrated";
const hasMigrated = () => localStorage.getItem(MIGRATED_STORAGE_KEY) === "1";

function applyLegacySettings(legacyConfig) {
  let importedCount = 0;
  for (const [legacyKey, settingKey] of Object.entries(LEGACY_SETTING_MAP)) {
    const value = legacyConfig[legacyKey];
    if (typeof value === "boolean") {
      Object.assign(settings, { [settingKey]: value });
      importedCount += 1;
    }
  }
  if (importedCount) {
    localStorage.setItem(MIGRATED_STORAGE_KEY, "1");
  }
  return importedCount;
}

function markMigrated() {
  localStorage.setItem(MIGRATED_STORAGE_KEY, "1");
}

async function applyWebviewZoom(zoom) {
  if (!("__TAURI_INTERNALS__" in window)) {
    return;
  }
  try {
    const { getCurrentWebview } = await import("@tauri-apps/api/webview");
    await getCurrentWebview().setZoom(zoom);
  } catch {}
}

function stepZoom(delta) {
  const currentIndex = ZOOM_LEVELS.indexOf(settings.zoom);
  const nextIndex =
    (currentIndex === -1 ? ZOOM_LEVELS.indexOf(DEFAULT_SETTINGS.zoom) : currentIndex) + delta;
  settings.zoom = ZOOM_LEVELS[Math.min(ZOOM_LEVELS.length - 1, Math.max(0, nextIndex))];
}

function resetZoom() {
  settings.zoom = DEFAULT_SETTINGS.zoom;
}

watch(
  () => settings.zoom,
  (zoom) => void applyWebviewZoom(zoom),
  { immediate: true },
);

const darkMediaQuery = window.matchMedia("(prefers-color-scheme: dark)");
const prefersDark = ref(darkMediaQuery.matches);
darkMediaQuery.addEventListener("change", (event) => {
  prefersDark.value = event.matches;
});

const resolvedTheme = computed(() => {
  if (settings.theme === "system") {
    return prefersDark.value ? "dark" : "light";
  }
  if (settings.theme === "custom") {
    return settings.customBase;
  }
  if (settings.theme.startsWith("saved:")) {
    return activeCustomTheme()?.base ?? DEFAULT_SETTINGS.customBase;
  }
  return settings.theme;
});

function activeCustomTheme() {
  if (settings.theme === "custom") {
    return {
      base: settings.customBase,
      colors: settings.customColors,
      css: settings.customCss,
    };
  }
  if (settings.theme.startsWith("saved:")) {
    const savedId = settings.theme.slice(6);
    return settings.savedThemes.find((entry) => entry.id === savedId) ?? null;
  }
  return null;
}

watch(
  resolvedTheme,
  (themeId) => {
    document.documentElement.dataset.theme = themeId;
  },
  { immediate: true },
);

const CUSTOM_THEME_TOKENS = [
  { token: "--bg-app", label: "App background" },
  { token: "--bg-chrome", label: "Titlebar" },
  { token: "--bg-sidebar", label: "Explorer" },
  { token: "--bg-editor", label: "Editor background" },
  { token: "--bg-panel", label: "Console" },
  { token: "--bg-status", label: "Status bar" },
  { token: "--bg-elevated", label: "Menus and cards" },
  { token: "--bg-input", label: "Inputs" },
  { token: "--bg-hover", label: "Hover" },
  { token: "--bg-active", label: "Selection" },
  { token: "--border", label: "Borders" },
  { token: "--border-strong", label: "Strong borders" },
  { token: "--text", label: "Text" },
  { token: "--text-muted", label: "Muted text" },
  { token: "--text-faint", label: "Faint text" },
  { token: "--accent", label: "Accent" },
  { token: "--on-accent", label: "Text on accent" },
  { token: "--ok", label: "Success" },
  { token: "--warn", label: "Warning" },
  { token: "--danger", label: "Danger" },
];

const CUSTOM_THEME_STYLE_ID = "potassium-custom-theme";

function syncCustomThemeStyle() {
  let styleEl = document.getElementById(CUSTOM_THEME_STYLE_ID);
  const customTheme = activeCustomTheme();
  if (!customTheme) {
    styleEl?.remove();
    return;
  }
  if (!styleEl) {
    styleEl = document.createElement("style");
    styleEl.id = CUSTOM_THEME_STYLE_ID;
  }
  const colorVars = Object.entries(customTheme.colors)
    .filter(([, value]) => value.trim() !== "")
    .map(([token, value]) => `  ${token}: ${value};`)
    .join("\n");
  styleEl.textContent = `:root[data-theme="${customTheme.base}"] {\n${colorVars}\n}\n${customTheme.css}`;
  document.head.append(styleEl);
}

watch(
  [
    () => settings.theme,
    () => settings.customBase,
    () => settings.customColors,
    () => settings.customCss,
    () => settings.savedThemes,
  ],
  syncCustomThemeStyle,
  { deep: true, immediate: true },
);

watch(
  () => settings.streamerMode,
  (enabled) => {
    if (enabled) {
      document.documentElement.dataset.streamer = "on";
    } else {
      delete document.documentElement.dataset.streamer;
    }
  },
  { immediate: true },
);

watch(
  () => settings.theme,
  (nextTheme, prevTheme) => {
    if (nextTheme === "potassium-classic") {
      settings.explorerSide = "right";
    } else if (prevTheme === "potassium-classic") {
      settings.explorerSide = DEFAULT_SETTINGS.explorerSide;
    }
  },
);

watch(
  () => settings.explorerSide,
  (side) => {
    document.documentElement.dataset.explorer = side;
  },
  { immediate: true },
);

watch(
  settings,
  () => localStorage.setItem(SETTINGS_STORAGE_KEY, JSON.stringify(settings)),
  { deep: true },
);

applySeasonalTheme();

export {
  THEMES,
  THEME_IDS,
  DEFAULT_SETTINGS,
  ZOOM_LEVELS,
  INDENT_WIDTHS,
  FONT_SIZE_RANGE,
  CONSOLE_LIMIT_RANGE,
  MCP_PORT_RANGE,
  settings,
  mcpState,
  hasMigrated,
  applyLegacySettings,
  markMigrated,
  stepZoom,
  resetZoom,
  resolvedTheme,
  activeCustomTheme,
  CUSTOM_THEME_TOKENS,
};
