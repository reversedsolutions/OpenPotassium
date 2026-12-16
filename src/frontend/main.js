/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/main.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:412..413]

import { createApp } from "vue";
import App from "./App.vue";
import { vSnap } from "./directives/vSnap.js";
import { vTooltip } from "./directives/vTooltip.js";
import "./styles/themes_and_global.css";

window.addEventListener("contextmenu", (event) => event.preventDefault());
createApp(App).directive("tooltip", vTooltip).directive("snap", vSnap).mount("#app");
