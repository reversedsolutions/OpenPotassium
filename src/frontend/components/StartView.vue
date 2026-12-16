<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/components/StartView.vue (original __name: start_view, scopeId: data-v-007fb9f8)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed } from "vue";
import AppIcon from "./AppIcon.vue";
import { openExternalUrl } from "../lib/ipc.js";
import { onboarding } from "../state/onboarding.js";
import {
  RECENT_LIMIT,
  clients,
  findNode,
  newUntitled,
  openChat,
  openExplore,
  openNode,
  openSettings,
  recentFiles,
} from "../state/workspace.js";

const DOCS_URL = "https://docs.potassium.pro";

const DAILY_TIPS = [
  { fn: "oth.hook", text: "hooks C functions securely from an isolated thread." },
  { fn: "decompile", text: "gives you the source of any script in the game." },
  {
    fn: "setrbxclipboard",
    text: "lets you copy a serialized object in-game and paste it into Studio.",
  },
  {
    fn: "raknet.add_send_hook",
    text: "shows you and lets you modify every packet before it goes to the server.",
  },
  { fn: "gethiddenproperty", text: "can read properties that are NonScriptable." },
  { text: "You can write MoonScript. Save it as .moon and it compiles when you run it." },
  {
    fn: "getconnections",
    text: "lets you disconnect or inspect any of the game's connections.",
  },
  { fn: "queueonteleport", text: "makes your script run again after you teleport." },
  {
    fn: "Drawing.new",
    text: "supports Shader objects, so you can render actual HLSL shaders in-game.",
  },
  { fn: "getcustomasset", text: "loads a file from your workspace as an in-game asset." },
  { fn: "fireproximityprompt", text: "triggers a prompt instantly without holding it." },
  {
    fn: "filtergc",
    text: "finds a specific function or table with options, no getgc loop needed.",
  },
  { text: "Close All leaves pinned tabs alone." },
  { fn: "setstackhidden", text: "keeps a function out of the call stack." },
  { fn: "saveinstance", text: "serializes an instance into a Roblox Studio format." },
  {
    fn: "getgenv",
    text: "is shared across all your scripts, so one can leave data for another.",
  },
  { fn: "setfflag", text: "lets you change Roblox fast flags from a script." },
  {
    fn: "replicatesignal",
    text: "fires a signal on the server with whatever arguments you want.",
  },
  { fn: "DrawingImmediate", text: "is a faster way of drawing things on the fly." },
  {
    text: "Compiler directives such as --!nocheck or --!nolint can be useful to terminate error messages in the editor.",
  },
];

function localDayIndex() {
  const now = new Date();
  return Math.floor((now.getTime() - now.getTimezoneOffset() * 60000) / 86400000);
}

const tipOfTheDay = DAILY_TIPS[localDayIndex() % DAILY_TIPS.length];

const props = defineProps({
  username: {},
});

const recentScriptNodes = computed(() =>
  recentFiles
    .map((entry) => findNode(`${entry.section}:${entry.path}`))
    .filter((node) => node?.kind === "file")
    .slice(0, RECENT_LIMIT),
);

const quickActions = [
  { glyph: "plus", title: "New script", run: () => newUntitled() },
  { glyph: "sparkles", title: "Ask the assistant", run: () => openChat() },
  { glyph: "globe", title: "Explore scripts", run: () => openExplore() },
  { glyph: "gear", title: "Settings", run: () => openSettings() },
];

const onboardingSteps = computed(() => {
  const steps = [
    { title: "Sign in", done: true },
    { title: "Open Roblox and attach", done: onboarding.attached },
    { title: "Run your first script", done: onboarding.ran },
    { title: "Save a script", done: onboarding.saved },
  ];
  return steps.map((step, index) => ({
    ...step,
    last: index === steps.length - 1,
  }));
});

const completedStepsCount = computed(
  () => onboardingSteps.value.filter((step) => step.done).length,
);

function openDocs() {
  void openExternalUrl(DOCS_URL);
}
</script>

<template>
  <div class="start">
    <div class="inner wide">
      <header class="hero">
        <h1>Potassium</h1>
        <p class="tagline">
          <template v-if="props.username">
            Signed in as <span class="private">{{ props.username }}</span>.
          </template>
          <template v-else>A Luau workspace.</template>
          {{ " " }}
          <span :class="clients.length ? 'is-on' : 'is-off'">
            {{
              clients.length
                ? `${clients.length} client${clients.length === 1 ? "" : "s"} attached.`
                : "No client attached."
            }}
          </span>
        </p>
      </header>
      <div class="columns">
        <div class="column">
          <section class="links">
            <h2>Start</h2>
            <button
              v-for="action in quickActions"
              :key="action.title"
              class="link-row"
              @click="action.run()"
            >
              <AppIcon :name="action.glyph" :size="16" />
              <span>{{ action.title }}</span>
            </button>
          </section>
          <section class="recent">
            <h2>Recent scripts</h2>
            <button
              v-for="node in recentScriptNodes"
              :key="node.id"
              class="recent-row"
              @click="openNode(node)"
            >
              <AppIcon name="file-code" :size="16" />
              <span>{{ node.name }}</span>
            </button>
            <p v-if="!recentScriptNodes.length" class="recent-empty">
              Scripts you open show up here.
            </p>
          </section>
        </div>
        <div class="column">
          <section class="guide">
            <h2>
              Getting started
              <span class="count">{{ completedStepsCount }} of {{ onboardingSteps.length }}</span>
            </h2>
            <div
              v-for="step in onboardingSteps"
              :key="step.title"
              :class="['step', { 'is-done': step.done, 'is-last': step.last }]"
            >
              <span class="mark">
                <AppIcon v-if="step.done" name="check" :size="12" />
              </span>
              <span>{{ step.title }}</span>
            </div>
          </section>
          <section class="tip">
            <h2>Tip of the day</h2>
            <p>
              <template v-if="tipOfTheDay.fn">
                <code>{{ tipOfTheDay.fn }}</code>{{ " " }}
              </template>
              {{ tipOfTheDay.text }}
              <button v-if="tipOfTheDay.fn" class="tip-docs" @click="openDocs">docs</button>
            </p>
          </section>
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.start {
  flex: 1;
  min-height: 0;
  overflow-y: auto;
  scrollbar-gutter: stable;
  background-color: var(--bg-editor);
}

.inner {
  max-width: 640px;
  margin: 0 auto;
  padding: 30px 28px;
}

.inner.wide {
  max-width: 880px;
}

.hero h1 {
  margin: 0;
  font-size: 32px;
  font-weight: 600;
  letter-spacing: -0.01em;
}

.tagline {
  margin: 8px 0 0;
  color: var(--text-muted);
  font-size: 15px;
  line-height: 22px;
}

.tagline .is-on {
  color: var(--ok);
}

.tagline .is-off {
  color: var(--text-faint);
}

.columns {
  display: grid;
  grid-template-columns: 1fr;
  gap: 0 32px;
  align-items: start;
}

.inner.wide .columns {
  grid-template-columns: repeat(auto-fit, minmax(240px, 1fr));
}

.inner.wide .column {
  display: grid;
  grid-template-rows: subgrid;
  grid-row: span 2;
  align-content: start;
}

.links,
.recent,
.guide {
  margin-top: 22px;
}

.links h2,
.recent h2,
.guide h2,
.tip h2 {
  margin: 0 0 8px;
  color: var(--text-faint);
  font-size: 12px;
  font-weight: 600;
  letter-spacing: 0.06em;
  text-transform: uppercase;
}

.guide h2 {
  display: flex;
  align-items: baseline;
  justify-content: space-between;
  gap: 12px;
}

.count {
  font-variant-numeric: tabular-nums;
}

.link-row,
.recent-row {
  display: flex;
  align-items: center;
  gap: 10px;
  width: 100%;
  height: 36px;
  padding: 0 6px;
  border-radius: var(--radius-sm);
  color: var(--text-muted);
  font-size: 14px;
  text-align: left;
  transition:
    background-color 0.08s ease,
    color 0.08s ease;
}

.link-row:hover,
.recent-row:hover {
  background-color: var(--bg-hover);
  color: var(--text);
}

.link-row svg,
.recent-row svg {
  color: var(--row-icon, var(--text-muted));
  transition: color 0.08s ease;
}

.link-row:hover svg,
.recent-row:hover svg {
  color: var(--text);
}

@media (prefers-reduced-motion: reduce) {
  .link-row,
  .recent-row,
  .link-row svg,
  .recent-row svg {
    transition: none;
  }
}

.recent-empty {
  margin: 0;
  padding: 0 6px;
  height: 36px;
  display: flex;
  align-items: center;
  color: var(--text-faint);
  font-size: 14px;
}

.step {
  position: relative;
  display: flex;
  align-items: center;
  gap: 11px;
  padding: 7px 6px;
  color: var(--text-faint);
  font-size: 14px;
  line-height: 20px;
}

.step:not(.is-last):after {
  content: "";
  position: absolute;
  left: 15px;
  top: calc(50% + 10px);
  bottom: calc(10px - 50%);
  width: 2px;
  border-radius: 1px;
  background-color: var(--bg-active);
}

.step .mark {
  width: 20px;
  height: 20px;
  flex: none;
  display: flex;
  align-items: center;
  justify-content: center;
  border: 2px solid var(--border-strong);
  border-radius: 50%;
  box-shadow: 0 1px 4px #00000057;
}

.step.is-done .mark svg {
  transform: translateY(2.19%);
}

.step.is-done .mark {
  background-color: var(--bg-active);
  color: var(--text);
  box-shadow: 0 1px 4px #0000006b;
  border-color: transparent;
}

.step.is-done span:last-child {
  color: var(--text-muted);
}

.tip {
  margin-top: 22px;
}

.tip p {
  padding: 0 6px;
  margin: 0;
  color: var(--text-faint);
  font-size: 13px;
  line-height: 1.55;
}

.tip code {
  padding: 1px 5px;
  border-radius: 4px;
  background-color: var(--bg-active);
  color: var(--text-muted);
  font-family: var(--font-mono);
  font-size: 12px;
}

.tip-docs {
  margin-left: 4px;
  color: var(--text-muted);
  font-size: 12.5px;
  white-space: nowrap;
}

.tip-docs:hover {
  color: var(--text);
  text-decoration: underline;
}
</style>
