<script setup>
import { computed, nextTick, onMounted, ref, watch } from "vue";
import AppIcon from "./AppIcon.vue";
import ColorPicker from "./ColorPicker.vue";
import NumberField from "./NumberField.vue";
import SelectField from "./SelectField.vue";
import {
  apiIntegrationConnect,
  apiIntegrationDisconnect,
  apiIntegrationsStatus,
} from "../lib/ipc.js";
import {
  CONSOLE_LIMIT_RANGE,
  CUSTOM_THEME_TOKENS,
  FONT_SIZE_RANGE,
  INDENT_WIDTHS,
  MCP_PORT_RANGE,
  THEMES,
  mcpState,
  resolvedTheme,
  settings,
} from "../state/settings.js";

const props = defineProps({
  username: {},
});

const emit = defineEmits(["logout"]);

const categories = [
  { id: "appearance", label: "Appearance", glyph: "palette" },
  { id: "editor", label: "Editor", glyph: "code" },
  { id: "analysis", label: "Analysis", glyph: "scan-search" },
  { id: "window", label: "Window", glyph: "square-arrow-up" },
  { id: "client", label: "Client", glyph: "computer" },
  { id: "agents", label: "Agent access", glyph: "chevrons-in" },
  { id: "console", label: "Console", glyph: "terminal" },
  { id: "account", label: "Account", glyph: "user" },
];

const activeCategory = ref("appearance");
const searchQuery = ref("");
const isSearching = computed(() => searchQuery.value.trim().length > 0);
const paneViewKey = computed(() => (isSearching.value ? "@search" : activeCategory.value));
const paneView = ref(null);
const hasNoResults = ref(false);

function selectCategory(categoryId) {
  activeCategory.value = categoryId;
  searchQuery.value = "";
}

function applySearchFilter() {
  const container = paneView.value;
  if (!container) {
    return;
  }
  const query = searchQuery.value.trim().toLowerCase();
  let anyMatch = false;
  [...container.querySelectorAll("section")].forEach((sectionEl, index) => {
    const categoryLabel = categories[index]?.label.toLowerCase() ?? "";
    const categoryMatches = query !== "" && categoryLabel.includes(query);
    let sectionHasMatch = false;
    for (const rowEl of sectionEl.querySelectorAll(".row")) {
      const rowMatches =
        query === "" || categoryMatches || (rowEl.textContent ?? "").toLowerCase().includes(query);
      rowEl.classList.toggle("is-filtered", query !== "" && !rowMatches);
      if (rowMatches) {
        sectionHasMatch = true;
      }
    }
    sectionEl.classList.toggle("is-empty", query !== "" && !sectionHasMatch);
    if (sectionHasMatch) {
      anyMatch = true;
    }
  });
  hasNoResults.value = query !== "" && !anyMatch;
}

watch([searchQuery, activeCategory], async () => {
  await nextTick();
  applySearchFilter();
});

const themeOptions = computed(() => [
  { value: "system", label: "Match system" },
  ...THEMES.filter((theme) => !theme.hidden).map((theme) => ({
    value: theme.id,
    label: theme.label,
  })),
  ...settings.savedThemes.map((saved) => ({
    value: `saved:${saved.id}`,
    label: saved.name,
  })),
  { value: "custom", label: "Custom (unsaved)" },
]);

const baseThemeOptions = THEMES.filter((theme) => !theme.hidden).map((theme) => ({
  value: theme.id,
  label: theme.label,
}));

const indentWidthOptions = INDENT_WIDTHS.map((width) => ({
  value: width,
  label: `${width} columns`,
}));

const explorerSideOptions = [
  { value: "left", label: "Left" },
  { value: "right", label: "Right" },
];

const copiedMcpConfig = ref(false);

const mcpConfigJson = computed(() =>
  JSON.stringify(
    {
      mcpServers: {
        potassium: {
          type: "streamable-http",
          url: mcpState.url,
          headers: {
            Authorization: `Bearer ${mcpState.token}`,
          },
        },
      },
    },
    null,
    2,
  ),
);

async function copyMcpConfig() {
  if (!mcpState.token) {
    return;
  }
  await navigator.clipboard.writeText(mcpConfigJson.value);
  copiedMcpConfig.value = true;
  window.setTimeout(() => {
    copiedMcpConfig.value = false;
  }, 1600);
}

function activateCustomTheme() {
  if (settings.theme !== "custom") {
    settings.theme = "custom";
  }
}

function setCustomColor(token, value) {
  const nextColors = { ...settings.customColors };
  if (value.trim() === "") {
    delete nextColors[token];
  } else {
    nextColors[token] = value.trim();
  }
  settings.customColors = nextColors;
  activateCustomTheme();
}

function updateCustomCss(css) {
  settings.customCss = css;
  activateCustomTheme();
}

const computedTokenValues = ref({});

function refreshComputedTokens() {
  const style = getComputedStyle(document.documentElement);
  const values = {};
  for (const entry of CUSTOM_THEME_TOKENS) {
    values[entry.token] = style.getPropertyValue(entry.token).trim();
  }
  computedTokenValues.value = values;
}

onMounted(refreshComputedTokens);

watch([resolvedTheme, () => settings.customColors, () => settings.customCss], async () => {
  await nextTick();
  refreshComputedTokens();
});

const colorCanvasCtx = document.createElement("canvas").getContext("2d");

function cssColorToHex(rawColor) {
  if (!colorCanvasCtx || !rawColor) {
    return "#000000";
  }
  colorCanvasCtx.fillStyle = "#000000";
  try {
    colorCanvasCtx.fillStyle = rawColor;
  } catch {
    return "#000000";
  }
  const normalized = String(colorCanvasCtx.fillStyle);
  if (normalized.startsWith("#")) {
    return normalized.length === 7 ? normalized : normalized.slice(0, 7);
  }
  const channels = normalized.match(/[\d.]+/g);
  if (!channels) {
    return "#000000";
  }
  const scale = normalized.startsWith("color(") ? 255 : 1;
  const toHexByte = (channel) =>
    Math.max(0, Math.min(255, Math.round(channel * scale)))
      .toString(16)
      .padStart(2, "0");
  return `#${toHexByte(Number(channels[0]))}${toHexByte(Number(channels[1]))}${toHexByte(Number(channels[2]))}`;
}

const resolveTokenHex = (token) =>
  cssColorToHex(settings.customColors[token] || computedTokenValues.value[token] || "");

const themeStatusMessage = ref("");
let themeStatusTimer = 0;

function showThemeStatus(message) {
  themeStatusMessage.value = message;
  window.clearTimeout(themeStatusTimer);
  themeStatusTimer = window.setTimeout(() => {
    themeStatusMessage.value = "";
  }, 2400);
}

async function copyCustomTheme() {
  const payload = {
    name: settings.customName.trim() || undefined,
    base: settings.customBase,
    colors: settings.customColors,
    css: settings.customCss,
  };
  await navigator.clipboard.writeText(JSON.stringify(payload, null, 2));
  showThemeStatus("Copied to the clipboard.");
}

async function pasteCustomTheme() {
  try {
    const raw = await navigator.clipboard.readText();
    const parsed = JSON.parse(raw);
    const validBase = THEMES.find((theme) => theme.id === parsed.base)?.id;
    const validColors = {};
    if (parsed.colors && typeof parsed.colors === "object" && !Array.isArray(parsed.colors)) {
      for (const [token, value] of Object.entries(parsed.colors)) {
        if (token.startsWith("--") && typeof value === "string") {
          validColors[token] = value;
        }
      }
    }
    if (validBase) {
      settings.customBase = validBase;
    }
    settings.customColors = validColors;
    settings.customCss = typeof parsed.css === "string" ? parsed.css : "";
    if (typeof parsed.name === "string" && parsed.name.trim()) {
      settings.customName = parsed.name.slice(0, 48);
    }
    activateCustomTheme();
    showThemeStatus(
      settings.customName
        ? `${settings.customName} applied - save it to keep it.`
        : "Theme applied.",
    );
  } catch {
    showThemeStatus("The clipboard doesn't hold a theme.");
  }
}

function clearCustomTheme() {
  settings.customColors = {};
  settings.customCss = "";
  showThemeStatus("Back to the base theme.");
}

function saveCustomTheme() {
  const name = settings.customName.trim();
  if (!name) {
    showThemeStatus("Give it a name first.");
    return;
  }
  const nextSaved = [...settings.savedThemes];
  const existingIndex = nextSaved.findIndex(
    (item) => item.name.toLowerCase() === name.toLowerCase(),
  );
  const entry = {
    id:
      existingIndex === -1
        ? `t${Date.now().toString(36)}${Math.floor(Math.random() * 1e4)}`
        : nextSaved[existingIndex].id,
    name,
    base: settings.customBase,
    colors: { ...settings.customColors },
    css: settings.customCss,
  };
  if (existingIndex === -1) {
    nextSaved.push(entry);
  } else {
    nextSaved[existingIndex] = entry;
  }
  settings.savedThemes = nextSaved;
  settings.theme = `saved:${entry.id}`;
  showThemeStatus(
    existingIndex === -1 ? "Saved - it's in the theme list now." : `Updated ${name}.`,
  );
}

function editSavedTheme(savedTheme) {
  settings.customName = savedTheme.name;
  settings.customBase = savedTheme.base;
  settings.customColors = { ...savedTheme.colors };
  settings.customCss = savedTheme.css;
  settings.theme = "custom";
  showThemeStatus(`Editing ${savedTheme.name}.`);
}

function deleteSavedTheme(savedTheme) {
  if (settings.theme === `saved:${savedTheme.id}`) {
    settings.theme = savedTheme.base;
  }
  settings.savedThemes = settings.savedThemes.filter((item) => item.id !== savedTheme.id);
  showThemeStatus(`Deleted ${savedTheme.name}.`);
}

const agentClients = ref([]);
const busyClientId = ref("");
const clientErrorMessage = ref("");

async function refreshAgentClients() {
  try {
    agentClients.value = await apiIntegrationsStatus();
  } catch {
    agentClients.value = [];
  }
}

function clientDisabledReason(client) {
  if (client.state === "missing") {
    return "This client isn't installed.";
  }
  if (client.state === "unreadable") {
    return "Its config can't be parsed, so it isn't safe to edit.";
  }
  if (busyClientId.value === client.id) {
    return "Working…";
  }
  if (!mcpState.enabled && client.state !== "connected") {
    return "Turn the MCP server on first.";
  }
  return "";
}

async function toggleAgentClient(client, connect, inputEl) {
  busyClientId.value = client.id;
  clientErrorMessage.value = "";
  try {
    if (connect) {
      await apiIntegrationConnect(client.id);
    } else {
      await apiIntegrationDisconnect(client.id);
    }
  } catch (err) {
    clientErrorMessage.value = `${client.label}: ${String(err instanceof Error ? err.message : err)}`;
  } finally {
    busyClientId.value = "";
    await refreshAgentClients();
    const updated = agentClients.value.find((item) => item.id === client.id);
    inputEl.checked = updated?.state === "connected";
  }
}

onMounted(refreshAgentClients);
watch(() => [mcpState.enabled, mcpState.url, mcpState.token], refreshAgentClients);
</script>

<template>
  <div class="settings">
    <nav class="rail" aria-label="Settings categories">
      <div class="rail-search">
        <AppIcon name="search" :size="14" />
        <input
          v-model="searchQuery"
          type="search"
          placeholder="Search"
          spellcheck="false"
          aria-label="Search settings"
        />
      </div>
      <button
        v-for="category in categories"
        :key="category.id"
        :class="['rail-row', { 'is-active': activeCategory === category.id && !isSearching }]"
        @click="selectCategory(category.id)"
      >
        <AppIcon :name="category.glyph" :size="16" />
        <span>{{ category.label }}</span>
      </button>
    </nav>
    <div :class="['pane', { 'is-searching': isSearching }]">
      <div class="pane-scroll">
        <div class="inner">
          <div ref="paneView" :key="paneViewKey" class="pane-view">
            <section v-show="isSearching || activeCategory === 'appearance'">
              <h2>Appearance</h2>
              <div class="card">
                <div class="row">
                  <div class="label">
                    <span>Theme</span>
                    <small>Match system just follows whatever Windows is set to.</small>
                  </div>
                  <SelectField
                    v-model="settings.theme"
                    :options="themeOptions"
                    aria-label="Theme"
                  />
                </div>
                <label class="row">
                  <div class="label">
                    <span>Streamer mode</span>
                    <small>Blurs sensitive information.</small>
                  </div>
                  <input v-model="settings.streamerMode" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Tooltips</span>
                    <small>The little labels that appear when you hover a control.</small>
                  </div>
                  <input v-model="settings.tooltips" class="switch" type="checkbox" />
                </label>
              </div>
              <h2>Custom theme</h2>
              <div class="card">
                <div class="row">
                  <div class="label">
                    <span>Base theme</span>
                    <small>Anything you don't change comes from here, the editor's syntax colours included.</small>
                  </div>
                  <SelectField
                    v-model="settings.customBase"
                    :options="baseThemeOptions"
                    aria-label="Base theme"
                    @update:model-value="activateCustomTheme"
                  />
                </div>
                <div
                  v-for="entry in CUSTOM_THEME_TOKENS"
                  :key="entry.token"
                  class="row color-row"
                >
                  <div class="label">
                    <span>{{ entry.label }}</span>
                    <small class="token-name">{{ entry.token }}</small>
                  </div>
                  <div class="color-controls">
                    <ColorPicker
                      :hex="resolveTokenHex(entry.token)"
                      :label="entry.label"
                      @pick="setCustomColor(entry.token, $event)"
                    />
                    <input
                      type="text"
                      class="color-text"
                      spellcheck="false"
                      :placeholder="computedTokenValues[entry.token] || ''"
                      :value="settings.customColors[entry.token] ?? ''"
                      :aria-label="`${entry.label} value`"
                      @change="setCustomColor(entry.token, $event.target.value)"
                    />
                    <button
                      v-if="settings.customColors[entry.token]"
                      v-tooltip="'Back to the base theme'"
                      class="color-clear"
                      @click="setCustomColor(entry.token, '')"
                    >
                      ×
                    </button>
                    <span v-else class="color-clear is-ghost" />
                  </div>
                </div>
                <div class="row css-row">
                  <div class="label">
                    <span>Custom CSS</span>
                    <small>Raw CSS on top of everything else. Style whatever you want.</small>
                  </div>
                  <textarea
                    class="css-editor"
                    spellcheck="false"
                    :placeholder="`:root[data-theme] {\n  --radius-md: 10px;\n}`"
                    :value="settings.customCss"
                    aria-label="Custom CSS"
                    @change="updateCustomCss($event.target.value)"
                  />
                </div>
                <div class="row">
                  <div class="label">
                    <span>Save</span>
                    <small>Named themes go into the theme list above. Saving the same name updates it.</small>
                  </div>
                  <div class="color-controls">
                    <input
                      v-model="settings.customName"
                      type="text"
                      class="color-text name-input"
                      placeholder="Theme name"
                      spellcheck="false"
                      maxlength="48"
                      aria-label="Theme name"
                      @keydown.enter="saveCustomTheme"
                    />
                    <button class="chip-button" @click="saveCustomTheme">Save</button>
                  </div>
                </div>
                <div
                  v-for="savedTheme in settings.savedThemes"
                  :key="savedTheme.id"
                  class="row saved-row"
                >
                  <div class="label">
                    <span>{{ savedTheme.name }}</span>
                    <small>On {{ THEMES.find((theme) => theme.id === savedTheme.base)?.label }}</small>
                  </div>
                  <div class="color-controls">
                    <button class="chip-button" @click="editSavedTheme(savedTheme)">Edit</button>
                    <button class="chip-button" @click="deleteSavedTheme(savedTheme)">Delete</button>
                  </div>
                </div>
                <div class="row">
                  <div class="label">
                    <span>Share</span>
                    <small>Themes travel as JSON on the clipboard.</small>
                  </div>
                  <div class="color-controls">
                    <button class="chip-button" @click="copyCustomTheme">Copy</button>
                    <button class="chip-button" @click="pasteCustomTheme">Paste</button>
                    <button class="chip-button" @click="clearCustomTheme">Clear</button>
                  </div>
                </div>
                <p v-if="themeStatusMessage" class="theme-status">{{ themeStatusMessage }}</p>
              </div>
            </section>
            <section v-show="isSearching || activeCategory === 'editor'">
              <h2>Editor</h2>
              <div class="card">
                <div class="row">
                  <div class="label">
                    <span>Font size</span>
                    <small>{{ FONT_SIZE_RANGE.min }}–{{ FONT_SIZE_RANGE.max }} pixels.</small>
                  </div>
                  <NumberField
                    v-model="settings.fontSize"
                    :min="FONT_SIZE_RANGE.min"
                    :max="FONT_SIZE_RANGE.max"
                    aria-label="Font size"
                  />
                </div>
                <div class="row">
                  <div class="label">
                    <span>Indent width</span>
                    <small>How wide one level of indentation is.</small>
                  </div>
                  <SelectField
                    v-model="settings.indentWidth"
                    :options="indentWidthOptions"
                    aria-label="Indent width"
                  />
                </div>
                <label class="row">
                  <div class="label">
                    <span>Insert spaces</span>
                    <small>Turn this off to indent with real tabs.</small>
                  </div>
                  <input v-model="settings.insertSpaces" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Word wrap</span>
                    <small>Wrap long lines to the editor width.</small>
                  </div>
                  <input v-model="settings.wordWrap" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Minimap</span>
                    <small>The zoomed-out preview of the file down the right side.</small>
                  </div>
                  <input v-model="settings.minimap" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Line numbers</span>
                  </div>
                  <input v-model="settings.lineNumbers" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Bracket pair colours</span>
                    <small>Give each pair of brackets its own colour.</small>
                  </div>
                  <input v-model="settings.bracketColors" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Smooth cursor</span>
                    <small>Let the cursor glide instead of jumping.</small>
                  </div>
                  <input v-model="settings.smoothCursor" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Smooth scrolling</span>
                    <small>Scrolling eases in and out instead of snapping.</small>
                  </div>
                  <input v-model="settings.smoothScrolling" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Code folding</span>
                    <small>Arrows in the gutter for collapsing blocks.</small>
                  </div>
                  <input v-model="settings.folding" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Sticky scroll</span>
                    <small>Keeps whatever you're inside pinned to the top as you scroll.</small>
                  </div>
                  <input v-model="settings.stickyScroll" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Font ligatures</span>
                    <small>Draws pairs like -> and != as one character.</small>
                  </div>
                  <input v-model="settings.fontLigatures" class="switch" type="checkbox" />
                </label>
              </div>
            </section>
            <section v-show="isSearching || activeCategory === 'analysis'">
              <h2>Analysis</h2>
              <div class="card">
                <label class="row">
                  <div class="label">
                    <span>Autocomplete</span>
                    <small>Suggest globals, members and the Roblox API as you type.</small>
                  </div>
                  <input v-model="settings.autocomplete" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Errors and warnings</span>
                    <small>Underline problems in the editor and count them in the status bar.</small>
                  </div>
                  <input v-model="settings.diagnostics" class="switch" type="checkbox" />
                </label>
              </div>
            </section>
            <section v-show="isSearching || activeCategory === 'window'">
              <h2>Window</h2>
              <div class="card">
                <div class="row">
                  <div class="label">
                    <span>Explorer side</span>
                    <small>Which side of the window the file tree sits on.</small>
                  </div>
                  <SelectField
                    v-model="settings.explorerSide"
                    :options="explorerSideOptions"
                    aria-label="Explorer side"
                  />
                </div>
                <label class="row">
                  <div class="label">
                    <span>Always on top</span>
                    <small>Keep the window above other apps.</small>
                  </div>
                  <input v-model="settings.alwaysOnTop" class="switch" type="checkbox" />
                </label>
              </div>
            </section>
            <section v-show="isSearching || activeCategory === 'client'">
              <h2>Client</h2>
              <div class="card">
                <label class="row">
                  <div class="label">
                    <span>Auto attach</span>
                    <small>Inject into new Roblox clients automatically.</small>
                  </div>
                  <input v-model="settings.autoAttach" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Multi instance</span>
                    <small>Lets you run more than one Roblox client at a time.</small>
                  </div>
                  <input v-model="settings.multiInstance" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Show usernames</span>
                    <small>Show the in-game username instead of the process ID.</small>
                  </div>
                  <input v-model="settings.showUsernames" class="switch" type="checkbox" />
                </label>
              </div>
              <h2>Environment</h2>
              <div class="card">
                <label class="row">
                  <div class="label">
                    <span>Enable RakNet</span>
                    <small>Enables the use of the RakNet functions.</small>
                  </div>
                  <input v-model="settings.rakNet" class="switch" type="checkbox" />
                </label>
                <div class="row">
                  <div class="label">
                    <span>Block in-game purchases</span>
                    <small>Ask with a message box before anything is bought, or let purchases through.</small>
                  </div>
                  <div
                    :class="['seg', { 'is-right': settings.purchases === 'allow' }]"
                    role="radiogroup"
                    aria-label="In-game purchases"
                  >
                    <button
                      v-snap
                      v-tooltip="'Ask with a message box'"
                      type="button"
                      :class="['seg-option', { 'is-on': settings.purchases === 'prompt' }]"
                      role="radio"
                      :aria-checked="settings.purchases === 'prompt'"
                      @click="settings.purchases = 'prompt'"
                    >
                      <AppIcon name="hand" :size="16" />
                    </button>
                    <button
                      v-snap
                      v-tooltip="'Allow purchases'"
                      type="button"
                      :class="['seg-option', { 'is-on': settings.purchases === 'allow' }]"
                      role="radio"
                      :aria-checked="settings.purchases === 'allow'"
                      @click="settings.purchases = 'allow'"
                    >
                      <AppIcon name="check" :size="16" />
                    </button>
                  </div>
                </div>
              </div>
            </section>
            <section v-show="isSearching || activeCategory === 'agents'">
              <h2>Agent access</h2>
              <div class="card">
                <label class="row">
                  <div class="label">
                    <span>MCP server</span>
                    <small>Lets AI agents on this PC see your clients, run scripts and read the console.</small>
                  </div>
                  <input v-model="settings.mcpEnabled" class="switch" type="checkbox" />
                </label>
                <div class="row">
                  <div class="label">
                    <span>Port</span>
                    <small>Only this PC can reach it. Nothing is exposed to your network.</small>
                  </div>
                  <NumberField
                    v-model="settings.mcpPort"
                    :min="MCP_PORT_RANGE.min"
                    :max="MCP_PORT_RANGE.max"
                    aria-label="MCP server port"
                  />
                </div>
                <div v-if="settings.mcpEnabled || mcpState.error" class="mcp-details">
                  <p
                    :class="[
                      'runtime',
                      { 'is-running': mcpState.enabled, 'is-error': mcpState.error },
                    ]"
                  >
                    <span class="runtime-dot" />
                    <template v-if="mcpState.pending">Applying…</template>
                    <template v-else-if="mcpState.error">{{ mcpState.error }}</template>
                    <template v-else-if="mcpState.enabled">Listening for agents</template>
                    <template v-else>Stopped</template>
                  </p>
                  <dl v-if="mcpState.token" class="credentials">
                    <div>
                      <dt>Endpoint</dt>
                      <dd>
                        <code>{{ mcpState.url }}</code>
                      </dd>
                    </div>
                    <div>
                      <dt>Bearer token</dt>
                      <dd>
                        <code class="private">{{ mcpState.token }}</code>
                      </dd>
                    </div>
                  </dl>
                  <div class="mcp-actions">
                    <button class="chip-button" :disabled="!mcpState.token" @click="copyMcpConfig">
                      {{ copiedMcpConfig ? "Copied" : "Copy agent config" }}
                    </button>
                    <small>Anyone with this token can run scripts on your clients. Keep it to yourself.</small>
                  </div>
                  <div v-if="agentClients.length" class="clients">
                    <p class="clients-head">Installed agent clients</p>
                    <label
                      v-for="client in agentClients"
                      :key="client.id"
                      v-tooltip="clientDisabledReason(client)"
                      class="row"
                    >
                      <div class="label">
                        <span>{{ client.label }}</span>
                        <small v-if="client.state === 'missing'">Not installed.</small>
                        <small v-else-if="client.state === 'unreadable'" class="is-warn">
                          Couldn't read its config, so nothing was changed. You'll have to add it yourself.
                        </small>
                        <small v-else-if="client.state === 'outdated'" class="is-warn">
                          Still pointing at an old port or token. Switch it on to update.
                        </small>
                        <small v-else class="path selectable private">{{ client.path }}</small>
                      </div>
                      <input
                        class="switch"
                        type="checkbox"
                        :checked="client.state === 'connected'"
                        :disabled="!!clientDisabledReason(client)"
                        :aria-label="`Register with ${client.label}`"
                        @change="toggleAgentClient(client, $event.target.checked, $event.target)"
                      />
                    </label>
                    <p v-if="clientErrorMessage" class="client-error">{{ clientErrorMessage }}</p>
                  </div>
                </div>
              </div>
            </section>
            <section v-show="isSearching || activeCategory === 'console'">
              <h2>Console</h2>
              <div class="card">
                <label class="row">
                  <div class="label">
                    <span>Show console</span>
                    <small>Show the output panel under the editor.</small>
                  </div>
                  <input v-model="settings.showConsole" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Timestamps</span>
                    <small>Put the time it came in at the front of every line.</small>
                  </div>
                  <input v-model="settings.consoleTimestamps" class="switch" type="checkbox" />
                </label>
                <div class="row">
                  <div class="label">
                    <span>Scrollback</span>
                    <small>How many lines to keep before the old ones fall off.</small>
                  </div>
                  <NumberField
                    v-model="settings.consoleLimit"
                    :min="CONSOLE_LIMIT_RANGE.min"
                    :max="CONSOLE_LIMIT_RANGE.max"
                    :step="50"
                    aria-label="Console scrollback"
                  />
                </div>
                <label class="row">
                  <div class="label">
                    <span>Redirect output</span>
                    <small>Show whatever the client <code>print</code>s here.</small>
                  </div>
                  <input v-model="settings.redirectOutput" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Redirect errors</span>
                    <small>Show its errors and warnings here too.</small>
                  </div>
                  <input v-model="settings.redirectErrors" class="switch" type="checkbox" />
                </label>
                <label class="row">
                  <div class="label">
                    <span>Clear on teleport</span>
                    <small>Clear the console when the game teleports you.</small>
                  </div>
                  <input v-model="settings.clearOnTeleport" class="switch" type="checkbox" />
                </label>
              </div>
            </section>
            <section v-show="isSearching || activeCategory === 'account'">
              <h2>Account</h2>
              <div class="card">
                <div class="row">
                  <div class="label">
                    <span class="private">{{ props.username || "Signed in" }}</span>
                    <small>Signing out drops you back at the login screen.</small>
                  </div>
                  <button class="chip-button" @click="emit('logout')">Sign out</button>
                </div>
              </div>
            </section>
            <p v-if="hasNoResults" class="no-results">Nothing matches "{{ searchQuery }}".</p>
          </div>
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.settings {
  flex: 1;
  min-height: 0;
  display: flex;
  background-color: var(--bg-editor);
}

.rail {
  flex: none;
  width: 220px;
  display: flex;
  flex-direction: column;
  gap: 2px;
  padding: 20px 8px 18px;
  border-right: 1px solid color-mix(in srgb, var(--border) 60%, transparent);
  background-color: var(--bg-sidebar);
  overflow-y: auto;
}

.rail-search {
  position: relative;
  margin-bottom: 14px;
}

.rail-search svg {
  position: absolute;
  top: 50%;
  left: 9px;
  translate: 0 calc(-50% + 1px);
  color: var(--text-faint);
  pointer-events: none;
}

.rail-search input {
  width: 100%;
  height: 30px;
  padding: 0 8px 0 30px;
  border: 1px solid transparent;
  border-radius: 8px;
  background-color: color-mix(in srgb, var(--text) 6%, transparent);
  color: var(--text);
  font-size: 13px;
  outline: none;
  transition:
    border-color 0.12s ease,
    background-color 0.12s ease;
}

.rail-search input::placeholder {
  color: var(--text-faint);
}

.rail-search input:focus {
  border-color: var(--border-strong);
  background-color: var(--bg-input);
}

.rail-row {
  display: flex;
  align-items: center;
  gap: 9px;
  height: 32px;
  padding: 0 10px;
  border-radius: 6px;
  color: var(--text-muted);
  font-size: 14px;
  text-align: left;
  transition:
    background-color 0.12s ease,
    color 0.12s ease;
}

.rail-row svg {
  color: var(--text-muted);
  flex: none;
  transition: color 0.12s ease;
}

.rail-row span {
  line-height: 20px;
}

.rail-row:hover {
  background-color: var(--bg-hover);
  color: var(--text);
}

.rail-row:hover svg {
  color: var(--text);
}

.rail-row.is-active {
  background-color: color-mix(in srgb, var(--text) 11%, transparent);
  color: var(--text);
}

.rail-row.is-active svg {
  color: var(--text);
}

.pane {
  flex: 1;
  min-width: 0;
  display: flex;
  flex-direction: column;
}

.pane-scroll {
  flex: 1;
  min-height: 0;
  margin-top: 38px;
  overflow-y: auto;
  scrollbar-gutter: stable;
}

.inner {
  max-width: 720px;
  margin: 0 auto;
  padding: 0 28px 30px;
}

.pane-view {
  animation: pane-in 0.16s cubic-bezier(0.33, 1, 0.68, 1);
}

@keyframes pane-in {
  0% {
    opacity: 0;
    transform: translateY(4px);
  }
}

section {
  margin-bottom: 18px;
}

section h2 {
  margin: 0 0 8px;
  padding-left: 2px;
  font-size: 17px;
  font-weight: 600;
  line-height: 24px;
  letter-spacing: -0.01em;
}

section .card + h2 {
  margin-top: 20px;
}

.card {
  padding: 2px 16px;
  border: 1px solid var(--border);
  border-radius: 10px;
  background-color: color-mix(in srgb, var(--text) 3%, var(--bg-editor));
}

section .row:last-child {
  border-bottom: none;
}

.row.is-filtered {
  display: none;
}

section.is-empty {
  display: none;
}

.is-searching .mcp-details {
  display: none;
}

.no-results {
  margin: 4px 2px;
  color: var(--text-faint);
  font-size: 13px;
}

.token-name {
  font-family: var(--font-mono);
  font-size: 11px !important;
}

.color-controls {
  display: flex;
  align-items: center;
  gap: 8px;
  flex: none;
}

.color-text {
  width: 168px;
  height: 26px;
  padding: 0 8px;
  border: 1px solid var(--border);
  border-radius: 5px;
  background-color: var(--bg-input);
  color: var(--text);
  font-family: var(--font-mono);
  font-size: 12px;
  outline: none;
  transition: border-color 0.12s ease;
}

.color-text:focus {
  border-color: var(--border-strong);
}

.color-text::placeholder {
  color: var(--text-faint);
}

.color-clear {
  width: 20px;
  color: var(--text-faint);
  font-size: 14px;
  text-align: center;
}

.color-clear:hover {
  color: var(--text);
}

.color-clear.is-ghost {
  pointer-events: none;
}

.row.css-row {
  flex-direction: column;
  align-items: stretch;
  gap: 8px;
}

.row.css-row .label {
  flex: none;
}

.css-editor {
  width: 100%;
  min-height: 132px;
  padding: 10px 12px;
  border: 1px solid var(--border);
  border-radius: 6px;
  background-color: var(--bg-input);
  color: var(--text);
  font-family: var(--font-mono);
  font-size: 12px;
  line-height: 1.55;
  outline: none;
  resize: vertical;
  transition: border-color 0.12s ease;
}

.css-editor:focus {
  border-color: var(--border-strong);
}

.css-editor::placeholder {
  color: var(--text-faint);
}

.theme-status {
  margin: 10px 0;
  color: var(--text-muted);
  font-size: 12.5px;
}

@media (prefers-reduced-motion: reduce) {
  .pane-view {
    animation: none;
  }
  .rail-row,
  .rail-row svg,
  .rail-search input {
    transition: none;
  }
}

.row {
  display: flex;
  align-items: center;
  gap: 16px;
  padding: 12px 0;
  border-bottom: 1px solid var(--border);
}

label.row {
  cursor: pointer;
}

.label {
  display: flex;
  flex-direction: column;
  gap: 2px;
  flex: 1;
  min-width: 0;
}

.label span {
  font-size: 14px;
  line-height: 20px;
}

.label small {
  color: var(--text-muted);
  font-size: 13px;
  line-height: 18px;
}

.switch {
  position: relative;
  flex: none;
  width: 40px;
  height: 22px;
  margin: 0;
  border: 1px solid var(--border-strong);
  border-radius: 999px;
  background-color: var(--bg-input);
  -webkit-appearance: none;
  -moz-appearance: none;
  appearance: none;
  cursor: pointer;
  outline: none;
  transition:
    background-color 0.15s ease,
    border-color 0.15s ease;
}

.switch:after {
  content: "";
  position: absolute;
  top: 3px;
  left: 3px;
  width: 14px;
  height: 14px;
  border-radius: 50%;
  background-color: var(--text-faint);
  transition:
    transform 0.15s ease,
    background-color 0.15s ease;
}

.switch:checked {
  border-color: var(--accent);
  background-color: var(--accent);
}

.switch:checked:after {
  background-color: var(--on-accent);
  transform: translate(18px);
}

.switch:focus-visible {
  box-shadow: 0 0 0 2px var(--accent-soft);
}

.seg {
  position: relative;
  display: grid;
  grid-template-columns: 1fr 1fr;
  flex: none;
  width: 66px;
  height: 28px;
  padding: 2px;
  border: 1px solid var(--border-strong);
  border-radius: 999px;
  background-color: var(--bg-input);
}

.seg:before {
  content: "";
  position: absolute;
  top: 2px;
  left: 2px;
  width: calc(50% - 2px);
  height: calc(100% - 4px);
  border-radius: 999px;
  background-color: var(--accent);
  transition: transform 0.15s ease;
}

.seg.is-right:before {
  transform: translate(100%);
}

.seg-option {
  position: relative;
  display: flex;
  align-items: center;
  justify-content: center;
  border-radius: 999px;
  color: var(--text-faint);
  transition: color 0.15s ease;
}

.seg-option:hover {
  color: var(--text);
}

.seg-option.is-on {
  color: var(--on-accent);
}

.seg:has(.seg-option:focus-visible) {
  box-shadow: 0 0 0 2px var(--accent-soft);
}

.switch:disabled {
  opacity: 0.4;
}

label.row:has(.switch:disabled) {
  cursor: default;
}

.mcp-details {
  margin: 12px 0 14px;
  padding: 14px;
  border: 1px solid var(--border);
  border-radius: var(--radius-md);
  background-color: var(--bg-input);
}

.runtime {
  display: flex;
  align-items: center;
  gap: 8px;
  margin: 0 0 12px;
  color: var(--text-muted);
  font-size: 13px;
}

.runtime-dot {
  width: 7px;
  height: 7px;
  border-radius: 50%;
  background-color: var(--text-faint);
}

.runtime.is-running .runtime-dot {
  background-color: var(--accent);
  box-shadow: 0 0 0 3px color-mix(in srgb, var(--accent) 16%, transparent);
}

.runtime.is-error {
  color: var(--danger);
}

.runtime.is-error .runtime-dot {
  background-color: var(--danger);
}

.credentials {
  display: grid;
  gap: 10px;
  margin: 0;
}

.credentials div {
  min-width: 0;
}

.credentials dt {
  margin-bottom: 4px;
  color: var(--text-faint);
  font-size: 11px;
  font-weight: 600;
  letter-spacing: 0.05em;
  text-transform: uppercase;
}

.credentials dd {
  margin: 0;
}

.credentials code {
  display: block;
  overflow: hidden;
  padding: 6px 8px;
  border: 1px solid var(--border);
  border-radius: var(--radius-sm);
  background-color: var(--bg-editor);
  color: var(--text-muted);
  font-size: 12px;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.clients {
  margin-top: 14px;
  padding-top: 12px;
  border-top: 1px solid var(--border);
}

.clients-head {
  margin: 0 0 4px;
  color: var(--text-faint);
  font-size: 12px;
  font-weight: 600;
  letter-spacing: 0.06em;
  text-transform: uppercase;
}

.clients .label small.is-warn {
  color: var(--warn);
}

.clients .path {
  font-family: var(--font-mono);
  font-size: 11.5px;
  word-break: break-all;
}

.clients .row:last-of-type {
  border-bottom: none;
  padding-bottom: 2px;
}

.client-error {
  margin: 8px 0 0;
  color: var(--danger);
  font-size: 12.5px;
}

.mcp-actions {
  display: flex;
  align-items: center;
  gap: 12px;
  margin-top: 12px;
}

.mcp-actions small {
  color: var(--text-faint);
  font-size: 12px;
}
</style>
