import { defineConfig } from "vite";
import vue from "@vitejs/plugin-vue";
import path from "node:path";

export default defineConfig({
  plugins: [vue()],
  clearScreen: false,
  resolve: {
    alias: {
      "@": path.resolve(__dirname),
    },
  },
  server: {
    port: 1420,
    strictPort: true,
    watch: {
      ignored: ["../tauri/**", "../decompiler/**", "../driver/**", "../injector/**", "../executor/**"],
    },
  },
});
