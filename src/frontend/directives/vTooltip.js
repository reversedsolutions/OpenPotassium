/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/directives/vTooltip.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:400..411]

import { settings } from "../state/settings.js";

const TOOLTIP_DELAY_MS = 600;
const TOOLTIP_GAP = 8;

let tooltipEl = null;
let tooltipTimer;
let tooltipTarget = null;

function ensureTooltipEl() {
  if (tooltipEl) {
    return tooltipEl;
  }
  const el = document.createElement("div");
  el.className = "app-tooltip";
  el.setAttribute("role", "tooltip");
  document.body.appendChild(el);
  tooltipEl = el;
  return el;
}

function positionTooltip(targetEl, tipEl) {
  const targetRect = targetEl.getBoundingClientRect();
  const tipWidth = tipEl.offsetWidth;
  const tipHeight = tipEl.offsetHeight;

  let top = targetRect.bottom + TOOLTIP_GAP;
  if (top + tipHeight > window.innerHeight - 4) {
    top = targetRect.top - TOOLTIP_GAP - tipHeight;
  }

  let left = targetRect.left + targetRect.width / 2 - tipWidth / 2;
  left = Math.max(6, Math.min(left, window.innerWidth - tipWidth - 6));

  tipEl.style.left = `${Math.round(left)}px`;
  tipEl.style.top = `${Math.round(top)}px`;
}

function showTooltip(targetEl) {
  const text = targetEl._tipText;
  if (!text) {
    return;
  }
  const tipEl = ensureTooltipEl();
  tipEl.textContent = text;
  tipEl.classList.add("is-visible");
  positionTooltip(targetEl, tipEl);
}

function hideTooltip() {
  clearTimeout(tooltipTimer);
  tooltipTarget = null;
  tooltipEl?.classList.remove("is-visible");
}

function onTooltipEnter(event) {
  if (!settings.tooltips) {
    return;
  }
  const targetEl = event.currentTarget;
  tooltipTarget = targetEl;
  clearTimeout(tooltipTimer);
  tooltipTimer = setTimeout(() => {
    if (tooltipTarget === targetEl) {
      showTooltip(targetEl);
    }
  }, TOOLTIP_DELAY_MS);
}

function onTooltipLeave() {
  hideTooltip();
}

const vTooltip = {
  mounted(el, binding) {
    el._tipText = binding.value;
    if (binding.value) {
      el.setAttribute("aria-label", binding.value);
    }
    el.addEventListener("mouseenter", onTooltipEnter);
    el.addEventListener("mouseleave", onTooltipLeave);
    el.addEventListener("mousedown", onTooltipLeave);
    el.addEventListener("blur", onTooltipLeave, true);
  },

  updated(el, binding) {
    el._tipText = binding.value;
    if (binding.value) {
      el.setAttribute("aria-label", binding.value);
    } else {
      el.removeAttribute("aria-label");
    }
    if (tooltipTarget === el && tooltipEl?.classList.contains("is-visible")) {
      if (binding.value) {
        showTooltip(el);
      } else {
        hideTooltip();
      }
    }
  },

  beforeUnmount(el) {
    el.removeEventListener("mouseenter", onTooltipEnter);
    el.removeEventListener("mouseleave", onTooltipLeave);
    el.removeEventListener("mousedown", onTooltipLeave);
    el.removeEventListener("blur", onTooltipLeave, true);
    if (tooltipTarget === el) {
      hideTooltip();
    }
  },
};

export { vTooltip };
