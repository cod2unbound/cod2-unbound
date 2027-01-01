import tailwindcss from "@tailwindcss/vite"
import { cn } from "cn/vite"
import react from "@vitejs/plugin-react"
import { fileURLToPath } from "node:url"
import { defineConfig } from "vite"

// The launcher is served beside the two game builds with no server of its own, so every path is relative and the
// file names are fixed (CMake and tools/web/pair_site.py copy them by name). The page's classic scripts
// (game_launch.js and the others) are shared with the game page and stay separate files.
// Include theme sizes and shadows when merging registry defaults with screen classes.
// Keep the compiler and its full rule set out of the browser bundle.
const page = (path: string) => fileURLToPath(new URL(path, import.meta.url))
const tables = "node_modules/.cache/launcher-tables.mjs"

export default defineConfig(({ mode }) => ({
  base: "./",
  define: {
    COD2_CODX_147: JSON.stringify(process.env.COD2_CODX_147 === "1"),
    COD2X_TITLE: JSON.stringify(process.env.COD2_CODX_147 === "1" ? "CoD2x 1.4.7.1-test.3" : "CoD2x 1.4.6.8"),
  },
  plugins: [react(), tailwindcss(), cn({ content: ["src/**/*.{ts,tsx}"], out: tables })],
  resolve: {
    alias: [
      { find: "@", replacement: fileURLToPath(new URL("./src", import.meta.url)) },
      { find: /^cn$/, replacement: fileURLToPath(new URL("./src/lib/utils.ts", import.meta.url)) },
      { find: "launcher-class-tables", replacement: fileURLToPath(new URL(tables, import.meta.url)) },
    ],
  },
  // The reader of recordings runs in a worker; its program is loaded with importScripts.
  worker: {
    format: "iife",
    rolldownOptions: { output: { entryFileNames: "home-[name].js" } },
  },
  build:
    mode === "game"
      ? {
          target: "es2022",
          write: false,
          lib: {
            entry: page("src/game/loading.tsx"),
            formats: ["iife"],
            name: "GamePage",
            cssFileName: "game_page",
          },
          cssCodeSplit: false,
        }
      : {
          outDir: process.env.LAUNCHER_OUT_DIR || "dist",
          emptyOutDir: true,
          assetsDir: "",
          cssCodeSplit: false,
          modulePreload: false,
          reportCompressedSize: false,
          rolldownOptions: {
            // The page, and what the game page loads from beside it to keep the last game's log.
            input: { home: page("index.html"), "game-record": page("src/game-record.ts") },
            output: {
              entryFileNames: ({ name }) => (name === "home" ? "home.js" : `home-${name}.js`),
              chunkFileNames: "home-[name].js",
              assetFileNames: "home[extname]",
            },
          },
        },
}))
