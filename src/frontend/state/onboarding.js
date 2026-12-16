/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/state/onboarding.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part1:162..166]

import { reactive } from "vue";

const ONBOARDING_STORAGE_KEY = "potassium.onboarding";
const ONBOARDING_STEPS = ["attached", "ran", "saved"];

function loadOnboarding() {
  const state = {
    attached: false,
    ran: false,
    saved: false,
  };
  try {
    const stored = JSON.parse(localStorage.getItem(ONBOARDING_STORAGE_KEY) ?? "{}");
    for (const step of ONBOARDING_STEPS) {
      state[step] = stored[step] === true;
    }
  } catch {}
  return state;
}

const onboarding = reactive(loadOnboarding());

function markOnboardingStep(step) {
  if (!onboarding[step]) {
    onboarding[step] = true;
    try {
      localStorage.setItem(ONBOARDING_STORAGE_KEY, JSON.stringify(onboarding));
    } catch {}
  }
}

export { onboarding, markOnboardingStep };
