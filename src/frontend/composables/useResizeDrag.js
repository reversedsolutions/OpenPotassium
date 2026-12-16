/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/composables/useResizeDrag.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:371]

import { ref } from "vue";

function useResizeDrag(options) {
  const dragging = ref(false);
  const bodyClass = options.axis === "x" ? "is-resizing-x" : "is-resizing-y";

  function onPointerDown(downEvent) {
    const handleEl = downEvent.currentTarget;
    const startCoord = options.axis === "x" ? downEvent.clientX : downEvent.clientY;
    const startSize = options.get();

    dragging.value = true;
    document.body.classList.add(bodyClass);
    handleEl.setPointerCapture(downEvent.pointerId);

    const onPointerMove = (moveEvent) => {
      const delta = (options.axis === "x" ? moveEvent.clientX : moveEvent.clientY) - startCoord;
      const nextSize = startSize + (options.invert?.() ? -delta : delta);
      options.set(Math.min(Math.max(nextSize, options.min), options.max()));
    };

    const onPointerEnd = (endEvent) => {
      dragging.value = false;
      document.body.classList.remove(bodyClass);
      handleEl.releasePointerCapture(endEvent.pointerId);
      handleEl.removeEventListener("pointermove", onPointerMove);
      handleEl.removeEventListener("pointerup", onPointerEnd);
      handleEl.removeEventListener("pointercancel", onPointerEnd);
    };

    handleEl.addEventListener("pointermove", onPointerMove);
    handleEl.addEventListener("pointerup", onPointerEnd);
    handleEl.addEventListener("pointercancel", onPointerEnd);
  }

  return {
    dragging,
    onPointerDown,
  };
}

export { useResizeDrag };
