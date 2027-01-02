// Builds the launcher's screens into dist/, the files CMake and tools/web/pair_site.py copy beside the game.
//   node scripts/build.mjs           check sources, then build into dist/
//   node scripts/build.mjs --check   check sources, then compare dist/ with a fresh build
// dist/ is committed, so a build of the game needs neither Node nor this folder's packages.
import { checkSource } from "./styles.mjs"
import { checkTypes } from "./types.mjs"
import { execFileSync } from "node:child_process"
import { mkdtempSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { build } from "vite"
import { fileURLToPath } from "node:url"

const root = fileURLToPath(new URL("../", import.meta.url))
const check = process.argv.includes("--check")
const preview = process.env.COD2_CODX_147 === "1"
const screens = preview ? "dist147" : "dist"
const vite = join(root, "node_modules", "vite", "bin", "vite.js")

execFileSync(process.execPath, [join(root, "scripts", "tokens.mjs"), "--check"], {
  stdio: "inherit",
  cwd: root,
})

function files(folder, prefix = "") {
  return readdirSync(folder)
    .sort()
    .flatMap((name) => {
      const path = join(folder, name)
      return statSync(path).isDirectory() ? files(path, prefix + name + "/") : [prefix + name]
    })
}

const sources = [
  "index.html",
  "vite.config.ts",
  "oxlint.config.ts",
  "oxlint.shared.ts",
  ...files(join(root, "src"), "src/"),
  ...files(join(root, "scripts"), "scripts/"),
]
for (const path of sources) {
  if (!/\.(css|html|[cm]?[jt]sx?)$/.test(path)) {
    continue
  }
  const source = readFileSync(join(root, path), "utf8")
  checkSource(path, source)
  checkTypes(path, source)
}

// Keep the same gate for a local build, a release check and a direct invocation without pnpm.
function run(tool, args) {
  execFileSync(process.execPath, [join(root, "node_modules", tool, "bin", tool), ...args], {
    stdio: "inherit",
    cwd: root,
  })
}

run("oxlint", ["--threads", "2", "--deny-warnings"])
run("oxfmt", ["--threads", "2", "--check", "."])
execFileSync(process.execPath, [join(root, "node_modules", "typescript", "bin", "tsc"), "--noEmit"], {
  stdio: "inherit",
  cwd: root,
})

// A standalone game also ships without Home. Keep this bundle self-contained.
// Vite makes the source comments in the unminified script relative to the
// caller’s working directory, even with an explicit project root.
process.chdir(root)
async function gameScript(entry, name) {
  const game = await build({
    define: { COD2_CODX_147: JSON.stringify(preview) },
    root,
    configFile: false,
    publicDir: false,
    logLevel: "error",
    build: {
      target: "es2022",
      minify: false,
      write: false,
      lib: { entry: join(root, "src/game", entry + ".ts"), formats: ["iife"], name },
    },
  })
  const [chunk] = (Array.isArray(game) ? game[0] : game).output
  if (chunk.type !== "chunk") {
    throw new Error("Missing game entry")
  }
  return chunk.code
}
// Give the exporter complete blocks. The game still loads one classic script
// and plain sources need neither the branded launcher nor the other edition.
const shared = await gameScript("start", "GameStart")
const brand = await gameScript("brand", "GameBrand")
const edition = await gameScript("edition", "GameEdition")

let previewStart
function generated(name, content) {
  if (preview && name === "game_start.js") {
    previewStart = content
    return
  }
  const target = join(root, "..", name)
  if (check || preview) {
    if (readFileSync(target, "utf8") !== content) {
      throw new Error(name + " is stale. Run: node scripts/build.mjs")
    }
  } else {
    writeFileSync(target, content)
  }
}
generated(
  "game_start.js",
  "// Generated from launcher/src/game by launcher/scripts/build.mjs.\n" +
    shared +
    "// export-begin: app\n" +
    brand +
    "// export-end\n" +
    "// export-begin: codx\n" +
    edition +
    "// export-end\n"
)
const page = await build({
  root,
  mode: "game",
  logLevel: "error",
  define: { "process.env.NODE_ENV": JSON.stringify("production") },
})
const output = (Array.isArray(page) ? page[0] : page).output
const script = output.find((item) => item.type === "chunk")
const sheet = output.find((item) => item.type === "asset" && item.fileName === "game_page.css")
if (!script || !sheet || output.length !== 2) {
  throw Error("The game page must ship as one script and one stylesheet.")
}
generated(
  "game_page.js",
  "// Generated from launcher/src/game/loading.tsx by launcher/scripts/build.mjs.\n" + script.code
)
// The controls use the same Tailwind scale and theme as the loading card.
generated("launcher.css", sheet.source)

const out = check ? mkdtempSync(join(tmpdir(), "cod2-launcher-")) : join(root, screens)
try {
  execFileSync(process.execPath, [vite, "build", "--logLevel", "error"], {
    stdio: "inherit",
    cwd: root,
    env: { ...process.env, LAUNCHER_OUT_DIR: out, NODE_ENV: "production" },
  })
  if (preview) {
    writeFileSync(join(out, "game_start.js"), previewStart)
  }
  if (check) {
    const want = files(out),
      have = files(join(root, screens))
    const differ = [...new Set([...want, ...have])].filter(
      (name) =>
        !want.includes(name) ||
        !have.includes(name) ||
        !readFileSync(join(out, name)).equals(readFileSync(join(root, screens, name)))
    )
    if (differ.length) {
      process.stderr.write(
        "dist/ is not the build of these sources: " + differ.join(", ") + ". Run: node scripts/build.mjs\n"
      )
      process.exitCode = 1
    } else {
      process.stdout.write("dist/ matches a fresh build (" + want.join(", ") + ")" + "\n")
    }
  } else {
    process.stdout.write("built dist/: " + files(out).join(", ") + "\n")
  }
} finally {
  if (check) {
    rmSync(out, { recursive: true, force: true })
  }
}
