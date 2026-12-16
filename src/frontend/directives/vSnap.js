/*
 * [OpenPotassium] Reconstructed 1:1 from B1 Stage-1 (`OpXOyuApWKTlFzrV/Potassium.exe`)
 * Source SHA-256 : f598bb944f5b83171dddd29e2633c1be0e37c9e9b1ae7d22d41d4843897259d1
 * Origin         : @rdata:0x140ea360c..0x141488000 (Tauri PHF table @0x141488058 -> Brotli `assets/index-DB7bQb-0.js`)
 * Module         : src/frontend/directives/vSnap.js
 * Confidence     : ALTA (0.99 - Verbatim AST logic, reconstructed semantic identifiers)
 * Pending Blocks : 0
 */
// Reconstructed from Potassium.exe Vite bundle [part2:397..399]

function snapElementSubpixel(el) {
  const dpr = window.devicePixelRatio || 1;
  el.style.transform = "";
  const rect = el.getBoundingClientRect();
  const offsetX = Math.round(rect.left * dpr) / dpr - rect.left;
  const offsetY = Math.round(rect.top * dpr) / dpr - rect.top;
  el.style.transform = offsetX || offsetY ? `translate(${offsetX}px, ${offsetY}px)` : "";
}

function findScrollParent(el) {
  let parent = el.parentElement;
  while (parent) {
    const overflowY = getComputedStyle(parent).overflowY;
    if (overflowY === "auto" || overflowY === "scroll") {
      return parent;
    }
    parent = parent.parentElement;
  }
  return document.documentElement;
}

const vSnap = {
  mounted(el) {
    let rafId = 0;

    const scheduleSnap = () => {
      cancelAnimationFrame(rafId);
      rafId = requestAnimationFrame(() => snapElementSubpixel(el));
    };

    const resizeObserver = new ResizeObserver(scheduleSnap);
    resizeObserver.observe(document.documentElement);

    const scrollParent = findScrollParent(el);
    resizeObserver.observe(scrollParent);
    if (scrollParent.firstElementChild) {
      resizeObserver.observe(scrollParent.firstElementChild);
    }

    let dprMediaQuery;
    const onDprChange = () => {
      watchDpr();
      scheduleSnap();
    };
    const watchDpr = () => {
      dprMediaQuery?.removeEventListener("change", onDprChange);
      dprMediaQuery = window.matchMedia(`(resolution: ${window.devicePixelRatio}dppx)`);
      dprMediaQuery.addEventListener("change", onDprChange);
    };
    watchDpr();

    const listenerOptions = {
      capture: true,
      passive: true,
    };
    window.addEventListener("scroll", scheduleSnap, listenerOptions);
    window.addEventListener("animationend", scheduleSnap, listenerOptions);
    window.addEventListener("transitionend", scheduleSnap, listenerOptions);
    scheduleSnap();

    el._unsnap = () => {
      cancelAnimationFrame(rafId);
      resizeObserver.disconnect();
      dprMediaQuery?.removeEventListener("change", onDprChange);
      window.removeEventListener("scroll", scheduleSnap, listenerOptions);
      window.removeEventListener("animationend", scheduleSnap, listenerOptions);
      window.removeEventListener("transitionend", scheduleSnap, listenerOptions);
    };
  },

  updated(el) {
    requestAnimationFrame(() => snapElementSubpixel(el));
  },

  unmounted(el) {
    el._unsnap?.();
  },
};

export { vSnap };
