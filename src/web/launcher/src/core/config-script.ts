import { latin1 } from "./bytes.ts"
import { ConfigDocument, keyNumber } from "./config-document.ts"
import type { ConfigCommand, ConfigDialect } from "./config-document.ts"
import { conservativeFlags, protectionKnown } from "./config-catalog.ts"
import type { ConfigCatalog } from "./config-catalog.ts"
import { isCredentialName } from "./credentials.ts"

// How stored text turns into commands: assignments, bindings and files run by exec.

export interface ConfigSettingInfo {
  readonly archived?: boolean
  readonly cheatProtected?: boolean
  readonly readOnly?: boolean
  readonly writeProtected?: boolean
  readonly inert?: boolean
}

/** What the import rules ask about a name. Names arrive in lower case. */
export interface ConfigNames {
  setting(name: string, dialect: ConfigDialect): ConfigSettingInfo | null
  command(name: string, dialect: ConfigDialect): { readonly bindable: boolean } | null
}

export function catalogNames(catalog: ConfigCatalog): ConfigNames {
  return {
    setting(name, dialect) {
      const variant = catalog.setting(name)?.variants[dialect]
      if (!variant) {
        return null
      }
      let flags = variant.flags
      for (const site of variant.sites) {
        const siteFlags = conservativeFlags(site)
        flags |= siteFlags
      }
      return {
        archived:
          (flags & 1) !== 0 &&
          variant.sites.every((site) => protectionKnown(site) && (conservativeFlags(site) & 1) !== 0),
        cheatProtected: (flags & 128) !== 0,
        readOnly: (flags & 64) !== 0,
        writeProtected: (flags & 16) !== 0 || variant.sites.some((site) => !protectionKnown(site)),
      }
    },
    command(name, dialect) {
      const command = catalog.command(name)
      return command?.variants[dialect] ? { bindable: command.bindable } : null
    },
  }
}

const reservedCommands: ReadonlySet<string> = new Set([
  "toggle",
  "togglep",
  "reset",
  "setfromdvar",
  "increase",
  "decrease",
  "wait",
  "connect",
  "reconnect",
  "disconnect",
  "quit",
  "rcon",
  "openscriptmenu",
  "match",
  "mr",
  "say",
  "say_team",
  "tell",
  "cmd",
  "callvote",
  "vote",
  "voicechat",
  "voiceteamchat",
  "mp_quickmessage",
  "writeconfig",
  "writedefaults",
  "condump",
  "record",
  "screenshot",
  "screenshotjpeg",
])
const executableNames: ReadonlySet<string> = new Set([
  "connect",
  "reconnect",
  "quit",
  "rcon",
  "openscriptmenu",
  "match",
  "mr",
  "say",
  "say_team",
  "wait",
  "toggle",
  "togglep",
  "setfromdvar",
  "writeconfig",
])
const executableKinds: ReadonlySet<string> = new Set([
  "setting",
  "bind",
  "exec",
  "vstr",
  "unbind",
  "unbindall",
])

const alone = (command: ConfigCommand, document: ConfigDocument): ConfigDocument =>
  new ConfigDocument(document.commandBytes(command), document.dialect)

export interface ConfigAssignment {
  readonly name: string
  readonly value: Uint8Array
}

/** The setting a command writes, with or without set in front of it. */
export function commandAssignment(
  command: ConfigCommand,
  document: ConfigDocument,
  names: ConfigNames,
  isKnown: (name: string) => boolean
): ConfigAssignment | null {
  const { tokens, kind } = command
  const explicit = kind === "setting"
  if (tokens.length < (explicit ? 3 : 2)) {
    return null
  }
  const name = tokens[explicit ? 1 : 0].text.toLowerCase()
  if (
    !explicit &&
    (kind !== "unknown" ||
      names.command(name, document.dialect) !== null ||
      reservedCommands.has(name) ||
      (names.setting(name, document.dialect) === null && !isKnown(name)))
  ) {
    return null
  }
  const value = alone(command, document).effectiveSettingBytes(name)
  return value && { name, value }
}

export const commandBinding = (command: ConfigCommand, document: ConfigDocument): Uint8Array | null =>
  command.tokens.length < 3 ? null : alone(command, document).effectiveBindBytes(command.tokens[1].text)

export function bindingWasTruncated(command: ConfigCommand): boolean {
  const values = command.tokens.slice(2).map((token) => token.value)
  if (values.length === 1) {
    return values[0].length > 1023
  }
  const spaces = Math.max(0, values.length - 1)
  return values.reduce((length, value) => length + value.length + (value.includes(32) ? 2 : 0), spaces) > 1023
}

/** Whether stored text reads like commands rather than a value. */
export function looksExecutable(bytes: Uint8Array, dialect: ConfigDialect): boolean {
  const populated = new ConfigDocument(bytes, dialect).commands.filter(({ tokens }) => tokens.length > 0)
  const command = populated[0]
  if (!command || populated.length > 1) {
    return populated.length > 1
  }
  const { name, kind } = command
  return (
    /^[+-]/.test(name) ||
    isCredentialName(name) ||
    name.includes("login") ||
    executableKinds.has(kind) ||
    executableNames.has(name)
  )
}

/** The file an exec runs, inside the game's folder, or null when the name leaves it. */
export function execPath(bytes: Uint8Array): string | null {
  if (bytes.length === 0 || bytes.length > 63 || bytes.some((value) => value < 32 || value >= 127)) {
    return null
  }
  const name = latin1(bytes).replaceAll("\\", "/")
  if (name.startsWith("/") || name.endsWith("/") || name.includes("..") || /[:%?#]/.test(name)) {
    return null
  }
  const segments = name.split("/").filter(Boolean)
  const leaf = segments.at(-1)
  if (!leaf || segments.includes(".")) {
    return null
  }
  const path = segments.join("/") + (leaf.includes(".") ? "" : ".cfg")
  return path.length <= 63 ? path : null
}

export const sameKey = (left: string, right: string): boolean => {
  const number = keyNumber(left)
  return number !== null && number === keyNumber(right)
}
