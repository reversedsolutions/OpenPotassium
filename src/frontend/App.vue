<!--
  [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
  Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
  Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js` + `assets/index-4cA48_vg.css`)
  Module         : src/frontend/App.vue (original scopeId: data-v-29a261d3)
  Confidence     : ALTA (0.99 - Verbatim Vue 3 SFC reconstruction, reconstructed semantic identifiers)
  Pending Blocks : 0
-->
<script setup>
import { computed, onMounted, ref } from "vue";
import loginBgImg from "./assets/login-bg.jpg";
import loginHalloweenImg from "./assets/login-halloween.png";
import loginWinterImg from "./assets/login-winter.svg";
import BuildWatermark from "./components/BuildWatermark.vue";
import LoginView from "./components/LoginView.vue";
import MainWindow from "./components/MainWindow.vue";
import PrepareView from "./components/PrepareView.vue";
import TitleBar from "./components/TitleBar.vue";
import { bindBackendEvents } from "./lib/bootstrap.js";
import {
  apiCheckForUpdate,
  apiDownloadBinaries,
  apiLogout,
  apiSessionStatus,
  closeCurrentWindow,
  onTauriEvent,
} from "./lib/ipc.js";
import { restoreWindowMaximized } from "./lib/windowState.js";
import { resolvedTheme } from "./state/settings.js";

const SESSION_CHECK_INTERVAL_MS = 60000;

const phase = ref("updating");
const backdropImage = computed(() =>
  resolvedTheme.value === "halloween"
    ? loginHalloweenImg
    : resolvedTheme.value === "winter"
      ? loginWinterImg
      : loginBgImg,
);
const username = ref("");
const progress = ref(null);
const prepareError = ref("");

let unlistenDownload;
let loginShownAt = 0;
let loginElapsedMs = 0;
let loggedStartup = false;
let sessionCheckTimer;

onMounted(async () => {
  restoreWindowMaximized();
  try {
    const unlistenUpdate = await onTauriEvent("update-progress", (payload) => {
      progress.value = payload;
    });
    const updateApplied = await apiCheckForUpdate();
    unlistenUpdate();
    if (updateApplied) {
      await closeCurrentWindow();
      return;
    }
  } catch (err) {
    const { log } = await import("./state/workspace.js");
    log("warn", `Couldn't check for updates: ${err instanceof Error ? err.message : err}`);
  }

  progress.value = null;
  phase.value = "checking";

  try {
    const status = await apiSessionStatus();
    if (status.valid) {
      username.value = status.username ?? "";
      await prepareAndEnter();
      return;
    }
  } catch {}

  phase.value = "login";
  loginShownAt = performance.now();
});

async function handleLogin(signedInUsername) {
  loginElapsedMs += performance.now() - loginShownAt;
  username.value = signedInUsername;
  await prepareAndEnter();
}

async function prepareAndEnter() {
  phase.value = "preparing";
  prepareError.value = "";
  progress.value = null;
  if (!unlistenDownload) {
    unlistenDownload = await onTauriEvent("download-progress", (payload) => {
      progress.value = payload;
    });
  }

  try {
    await apiDownloadBinaries();
    await bindBackendEvents();
    if (!loggedStartup) {
      loggedStartup = true;
      const { log } = await import("./state/workspace.js");
      log("system", `Potassium initialized in ${Math.round(performance.now() - loginElapsedMs)} ms.`);
    }
    await new Promise((resolve) => setTimeout(resolve, 900));
    phase.value = "ready";
    startSessionMonitor();
  } catch (err) {
    prepareError.value = String(err instanceof Error ? err.message : err);
  }
}

async function handleLogout() {
  await apiLogout();
  username.value = "";
  phase.value = "login";
}

async function verifySession() {
  if (phase.value !== "ready") {
    return;
  }
  try {
    if ((await apiSessionStatus()).valid) {
      return;
    }
  } catch {
    return;
  }
  const { log } = await import("./state/workspace.js");
  log("warn", "Your session expired. Sign in again to keep running scripts.");
  await handleLogout();
}

function startSessionMonitor() {
  window.clearInterval(sessionCheckTimer);
  sessionCheckTimer = window.setInterval(() => void verifySession(), SESSION_CHECK_INTERVAL_MS);
  window.addEventListener("focus", () => void verifySession());
}
</script>

<template>
  <Transition name="backdrop">
    <div
      v-if="phase !== 'ready'"
      class="backdrop"
      :style="{ backgroundImage: `url(${backdropImage})` }"
      aria-hidden="true"
    />
  </Transition>
  <TitleBar :bare="phase !== 'ready'" />
  <div class="stage">
    <Transition name="phase">
      <PrepareView
        v-if="phase === 'updating' || phase === 'checking' || phase === 'preparing'"
        :run="phase === 'preparing' ? 'prepare' : 'update'"
        :progress="progress"
        :error="phase === 'preparing' ? prepareError : ''"
        @retry="prepareAndEnter"
      />
      <LoginView v-else-if="phase === 'login'" @login="handleLogin" />
      <MainWindow v-else-if="phase === 'ready'" :username="username" @logout="handleLogout" />
    </Transition>
  </div>
  <BuildWatermark />
</template>

<style scoped>
.backdrop {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  background-position: center;
  background-size: cover;
  background-repeat: no-repeat;
}

.backdrop-enter-active,
.backdrop-leave-active {
  transition: opacity 0.26s ease;
}

.backdrop-enter-from,
.backdrop-leave-to {
  opacity: 0;
}

.stage {
  position: relative;
  display: flex;
  flex-direction: column;
  flex: 1;
  min-height: 0;
  overflow: hidden;
}

.phase-enter-active {
  transition:
    opacity 0.16s ease-out,
    transform 0.32s cubic-bezier(0.4, 0, 0.2, 1);
}

.phase-leave-active {
  position: absolute;
  top: 0;
  right: 0;
  bottom: 0;
  left: 0;
  z-index: 1;
  transition:
    opacity 0.18s ease-in,
    transform 0.26s cubic-bezier(0.5, 0, 0.75, 0.6);
}

.phase-enter-from {
  opacity: 0;
  transform: scale(0.95);
}

.phase-leave-to {
  opacity: 0;
  transform: scale(1.06);
}

@media (prefers-reduced-motion: reduce) {
  .phase-enter-active,
  .phase-leave-active {
    transition: none;
  }
}
</style>
