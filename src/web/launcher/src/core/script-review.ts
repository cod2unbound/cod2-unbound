import { sameBytes } from "./bytes.ts"
import { ConfigChainError, behaviorTexts, ownedChains, prepareChains } from "./chains.ts"
import type { ConfigChainEdit } from "./chains.ts"
import type { ConfigCatalog } from "./config-catalog.ts"
import {
  ConfigDocument,
  ConfigEditError,
  encodeConfigText,
  keyNumber,
  keySpelling,
} from "./config-document.ts"
import { sameKey } from "./config-script.ts"
import type { ConfigProfileRead } from "./profile.ts"

// Which settings a loadout's own commands and binds can change while playing, and whether
// anything in it runs text we cannot see. Advice and server checks hold back when it does.

const unmodeled: ReadonlySet<string> = new Set([
  "setrecommended",
  "sizeup",
  "sizedown",
  "match",
  "cinematic",
  "map",
  "devmap",
  "map_rotate",
  "maprotate",
  "disconnect",
  "vid_restart",
  "snd_restart",
  "cg_shellshock_load",
  "r_loadsun",
  "cg_hudradarcalibrate",
  "addip",
  "removeip",
])
const knownTargets: ReadonlyMap<string, ReadonlyArray<string>> = new Map([
  ["sizeup", ["cg_viewsize"]],
  ["sizedown", ["cg_viewsize"]],
  ["match", ["match_login"]],
  ["cinematic", ["nextmap", "com_introplayed"]],
  ["map", ["sv_cheats"]],
  ["devmap", ["sv_cheats"]],
  ["map_rotate", ["sv_maprotationcurrent", "g_gametype"]],
  ["disconnect", ["fs_game"]],
  ["addip", ["g_banips"]],
  ["removeip", ["g_banips"]],
])
const changers: ReadonlySet<string> = new Set([
  "toggle",
  "togglep",
  "reset",
  "setfromdvar",
  "increase",
  "decrease",
  "dvar_bool",
  "dvar_int",
  "dvar_float",
])
/** What a key can run without hiding anything: each changes only the setting it names. The game binds Pause to one itself. */
const boundCommands: ReadonlySet<string> = new Set(["toggle", "togglep", "reset"])

export interface ConfigScriptReview {
  /** In lower case. */
  readonly commands: ReadonlySet<string>
  readonly changedSettings: ReadonlySet<string>
  readonly unresolved: boolean
}

export function reviewScripts(profile: ConfigProfileRead, catalog: ConfigCatalog): ConfigScriptReview {
  const { document, metadata, version } = profile
  const { dialect } = document
  const commands = new Set<string>()
  const changedSettings = new Set<string>()
  let unresolved = false

  const review = (text: ConfigDocument, topLevel: boolean) => {
    if (
      text.diagnostics.length > 0 ||
      text.unresolvedCommands.some(({ name }) => topLevel || !boundCommands.has(name))
    ) {
      unresolved = true
    }
    for (const { tokens, name, kind } of text.commands) {
      if (tokens.length === 0) {
        continue
      }
      commands.add(name)
      const target = tokens[1]?.text.toLowerCase()
      if (kind === "bind") {
        unresolved ||= !topLevel
      } else if (kind === "setting") {
        if (!topLevel && target !== undefined) {
          changedSettings.add(target)
        }
      } else if (changers.has(name)) {
        if (target === undefined) {
          unresolved = true
        } else {
          changedSettings.add(target)
        }
      } else if (catalog.setting(name)) {
        if (!topLevel && target !== undefined) {
          changedSettings.add(name)
        }
      } else if (
        unmodeled.has(name) ||
        (name === "cg_shellshock" && tokens.length > 2) ||
        !catalog.command(name)
      ) {
        unresolved = true
        for (const setting of knownTargets.get(name) ?? []) {
          changedSettings.add(setting)
        }
      }
    }
  }

  review(document, true)
  let owned: ConfigChainEdit | null = null
  if (metadata.chainDefinitions) {
    try {
      owned = prepareChains(ownedChains(profile), profile)
    } catch (error) {
      if (!(error instanceof ConfigChainError || error instanceof ConfigEditError)) {
        throw error
      }
      unresolved = true
    }
  } else if (version.chain) {
    const chain = new ConfigDocument(version.chain, dialect)
    if (chain.diagnostics.length > 0 || chain.commands.some(({ tokens }) => tokens.length > 0)) {
      unresolved = true
    }
  }

  const keys = new Set(
    document.commands
      .filter(({ kind, tokens }) => kind === "bind" && tokens.length > 1)
      .flatMap(({ tokens }) => keyNumber(tokens[1].text) ?? [])
  )
  for (const key of keys) {
    const spelling = keySpelling(key)
    const binding = document.effectiveBindBytes(spelling)
    if (!binding) {
      continue
    }
    const chain = owned?.chains.find((item) => sameKey(item.key, spelling))
    if (!owned || !chain || !sameBytes(binding, owned.document.effectiveBindBytes(spelling))) {
      review(new ConfigDocument(binding, dialect), false)
    } else if (chain.behavior.kind === "settingCycle") {
      changedSettings.add(chain.behavior.setting.toLowerCase())
    } else {
      for (const text of behaviorTexts(chain.behavior)) {
        review(new ConfigDocument(encodeConfigText(text), dialect), false)
      }
    }
  }
  return { commands, changedSettings, unresolved }
}
