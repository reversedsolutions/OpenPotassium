/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/lib/windowState.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part1:284..286]

import { getCurrentWindow } from "@tauri-apps/api/window";
import { isTauri } from "./ipc.js";

const WINDOW_STORAGE_KEY = "potassium.window";

function saveWindowMaximized(maximized) {
  try {
    localStorage.setItem(WINDOW_STORAGE_KEY, JSON.stringify({ maximized }));
  } catch {}
}

async function restoreWindowMaximized() {
  if (!isTauri) {
    return;
  }
  try {
    const saved = JSON.parse(localStorage.getItem(WINDOW_STORAGE_KEY) ?? "{}");
    if (saved.maximized === true) {
      await getCurrentWindow().maximize();
    }
  } catch {}
}

export { saveWindowMaximized, restoreWindowMaximized };
