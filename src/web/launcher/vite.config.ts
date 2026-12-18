import tailwindcss from "@tailwindcss/vite"
import react from "@vitejs/plugin-react"
import { fileURLToPath } from "node:url"
import { defineConfig } from "vite"

// The launcher is served beside the two game builds with no server of its own, so every path is relative and the
// file names are fixed (CMake and tools/web/pair_site.py copy them by name). The page's classic scripts
// (game_launch.js and the others) are shared with the game page and stay separate files.
export default defineConfig({
  base: "./",
  plugins: [react(), tailwindcss()],
  resolve: { alias: { "@": fileURLToPath(new URL("./src", import.meta.url)) } },
  build: {
    outDir: process.env.LAUNCHER_OUT_DIR || "dist",
    emptyOutDir: true,
    assetsDir: "",
    cssCodeSplit: false,
    modulePreload: false,
    reportCompressedSize: false,
    rolldownOptions: {
      output: {
        entryFileNames: "home.js",
        chunkFileNames: "home-[name].js",
        assetFileNames: "home[extname]",
      },
    },
  },
})
