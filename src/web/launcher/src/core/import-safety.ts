import { compareText, concatBytes, latin1, sameBytes, utf8Bytes } from "./bytes.ts"
import { ConfigDocument, keyNumber, keySpelling, maxConfigBytes } from "./config-document.ts"
import type { ConfigCommand, ConfigDialect, ConfigToken } from "./config-document.ts"
import {
  bindingWasTruncated,
  commandAssignment,
  commandBinding,
  execPath,
  looksExecutable,
} from "./config-script.ts"
import type { ConfigNames } from "./config-script.ts"
import { hasCredentialUrl, isCredentialName } from "./credentials.ts"
import { importLimits } from "./import-source.ts"
import { importLevels } from "./import-review.ts"
import type {
  ConfigImportBundle,
  ConfigImportCandidate,
  ConfigImportClassification,
  ConfigImportDependency,
  ConfigImportEffect,
  ConfigImportFile,
  ConfigImportLocation,
  ConfigImportReview,
  ConfigImportRisk,
} from "./import-review.ts"

// Reads what every line of an import could do, through binds, stored scripts and files,
// without running any of it. In doubt a line is held back.

const hidden = "[Password, key or login hidden]"
const maximumCommands = 8192
const maximumCopies = 65_536

/** Texts a variable may hold, by their characters. Those sort in the same order as the bytes. */
type Values = Map<string, Uint8Array>

const sameLocation = (left: ConfigImportLocation, right: ConfigImportLocation): boolean =>
  left.file === right.file &&
  left.span.start === right.span.start &&
  left.span.end === right.span.end &&
  left.context.length === right.context.length &&
  left.context.every((step, index) => step === right.context[index])

function entryOf<Value>(map: Map<string, Value>, name: string, create: () => Value): Value {
  let value = map.get(name)
  if (value === undefined) {
    map.set(name, (value = create()))
  }
  return value
}

/** Every variable an import may define, copy or run. */
class ImportGraph {
  readonly values = new Map<string, Values>()
  readonly origins = new Map<string, Array<ConfigImportLocation>>()
  readonly referenced = new Set<string>()
  readonly credentialSources = new Set<string>()
  readonly archivedNames = new Set<string>()
  limited = false
  readonly #names: ConfigNames
  readonly #copies: Array<{ destination: string; source: string }> = []
  readonly #visited = new Set<string>()
  #count = 0

  constructor(files: ReadonlyArray<ConfigImportFile>, names: ConfigNames) {
    this.#names = names
    // A bare write can come before the line that defines its variable, so go over everything twice.
    for (let pass = 0; pass < 2; pass++) {
      this.#visited.clear()
      this.#count = 0
      for (const file of files) {
        this.#collect(file.document, file.path, [], 0)
      }
    }
    this.#resolveCopies()
  }

  valuesOf(name: string): Values {
    return entryOf(this.values, name, () => new Map())
  }

  #originsOf(name: string): Array<ConfigImportLocation> {
    return entryOf(this.origins, name, () => [])
  }

  #collect(document: ConfigDocument, file: string, context: ReadonlyArray<string>, depth: number): void {
    if (depth > 16 || this.#count >= maximumCommands) {
      this.limited = true
      return
    }
    const text = latin1(document.bytes)
    if (this.#visited.has(text)) {
      return
    }
    this.#visited.add(text)
    const follow = (bytes: Uint8Array, step: string) =>
      this.#collect(new ConfigDocument(bytes, document.dialect), file, [...context, step], depth + 1)

    for (const { kind, name, tokens } of document.commands) {
      if (kind !== "setting" || tokens.length < 3) {
        continue
      }
      const variable = tokens[1].text.toLowerCase()
      this.valuesOf(variable)
      if (name === "seta") {
        this.archivedNames.add(variable)
      }
    }
    for (const command of document.commands) {
      if (++this.#count >= maximumCommands) {
        this.limited = true
        return
      }
      const { tokens, kind, name } = command
      const location = { file, context, span: command.span }
      const assignment = commandAssignment(command, document, this.#names, (known) => this.values.has(known))
      if (assignment) {
        this.valuesOf(assignment.name).set(latin1(assignment.value), assignment.value)
        const origins = this.#originsOf(assignment.name)
        if (!origins.some((origin) => sameLocation(origin, location))) {
          origins.push(location)
        }
        if (looksExecutable(assignment.value, document.dialect)) {
          follow(assignment.value, `variable:${assignment.name}`)
        }
      } else if (kind === "bind") {
        const binding = commandBinding(command, document)
        if (binding) {
          follow(binding, `bind:${tokens[1].text}`)
        }
      }

      if (tokens.length === 0) {
        continue
      }
      const target = tokens[1]?.text.toLowerCase() ?? ""
      if (kind === "vstr" && tokens.length === 2) {
        this.referenced.add(target)
      }
      if (name === "setfromdvar" && tokens.length === 3) {
        this.#copies.push({ destination: target, source: tokens[2].text.toLowerCase() })
        this.#originsOf(target).push(location)
      }
      if ((name === "toggle" || name === "togglep") && tokens.length > 2) {
        for (const token of tokens.slice(2)) {
          this.valuesOf(target).set(token.text, token.value)
        }
      }
    }
  }

  #resolveCopies(): void {
    let size = [...this.values.values()].reduce((total, values) => total + values.size, 0)
    for (let pass = 0; pass < 32; pass++) {
      let changed = false
      for (const { destination, source } of this.#copies) {
        if (
          (isCredentialName(destination) || this.credentialSources.has(destination)) &&
          !this.credentialSources.has(source)
        ) {
          this.credentialSources.add(source)
          changed = true
        }
        const target = this.valuesOf(destination)
        if (destination === source) {
          continue
        }
        for (const [text, value] of this.values.get(source) ?? []) {
          if (target.has(text)) {
            continue
          }
          target.set(text, value)
          changed = true
          if (++size > maximumCopies) {
            this.limited = true
            return
          }
        }
      }
      if (!changed) {
        return
      }
    }
    this.limited = true
  }
}

class Assessment {
  level: ConfigImportClassification = "safe"
  importable = true
  readonly reasons = new Set<ConfigImportRisk>()
  readonly effects: Array<ConfigImportEffect> = []
  readonly dependencies: Array<ConfigImportDependency> = []

  block(risk: ConfigImportRisk): void {
    this.add(risk, "blocked", false)
  }

  add(risk: ConfigImportRisk, level: ConfigImportClassification = "needsOk", importable = true): void {
    this.reasons.add(risk)
    this.#raise(level)
    this.importable &&= importable
  }

  merge(child: Assessment): void {
    for (const reason of child.reasons) {
      this.reasons.add(reason)
    }
    this.#raise(child.level)
    this.importable &&= child.importable
    this.effects.push(...child.effects)
    this.dependencies.push(...child.dependencies)
  }

  #raise(level: ConfigImportClassification): void {
    if (importLevels.indexOf(level) > importLevels.indexOf(this.level)) {
      this.level = level
    }
  }
}

interface Scope {
  readonly document: ConfigDocument
  readonly location: ConfigImportLocation
  /** The variables, binds and files being followed, to notice a loop. */
  readonly stack: ReadonlyArray<string>
  readonly detectCycles: boolean
  /** A line of the import itself, rather than text stored for later. */
  readonly root: boolean
  /** Shared by everything one line leads to. */
  readonly budget: { left: number }
}

const chatCommands: ReadonlySet<string> = new Set([
  "say",
  "say_team",
  "tell",
  "cmd",
  "callvote",
  "vote",
  "voicechat",
  "voiceteamchat",
])
const fileCommands: ReadonlySet<string> = new Set([
  "writeconfig",
  "writedefaults",
  "condump",
  "record",
  "screenshot",
  "screenshotjpeg",
])
const menuCommands: ReadonlySet<string> = new Set(["openscriptmenu", "match", "mr"])
const connectCommands: ReadonlySet<string> = new Set(["connect", "reconnect", "disconnect"])
const mutations: ReadonlySet<string> = new Set([
  "toggle",
  "togglep",
  "reset",
  "increase",
  "decrease",
  "setfromdvar",
])
const safeActions: ReadonlySet<string> = new Set([
  "weapnext",
  "weapprev",
  "weaponslot",
  "toggleads",
  "togglescores",
  "gocrouch",
  "goprone",
  "gostand",
  "togglecrouch",
  "toggleprone",
  "centerview",
  "togglemenu",
  "openmenu",
  "closemenu",
  "toggleconsole",
  "chatmodepublic",
  "chatmodeteam",
  "clear",
])
const inertNames: ReadonlySet<string> = new Set([
  "cl_timenudge",
  "r_vsync",
  "cl_run",
  "pmove_fixed",
  "cvarlist",
  "r_primitives",
  "r_smp",
  "handicap",
  "head",
  "cg_stereoseparation",
  "cg_laserlight",
  "r_dof_enable",
  "ragdoll_enable",
])
const sessionSettings: ReadonlySet<string> = new Set([
  "activeaction",
  "com_writeconfig",
  "cl_avidemo",
  "developer",
  "developer_script",
  "logfile",
  "g_log",
  "r_logfile",
])

const isInert = (name: string): boolean =>
  inertNames.has(name) || /^(cg_sprintmeter|cg_scoresping_|compass|r_texfilter|b_)/.test(name)
const isNetwork = (name: string): boolean =>
  /download|redirect|upload|www|^net_|^server|^cl_master/.test(name)
const isPathName = (name: string): boolean =>
  /^(fs_|sys_)|path|directory/.test(name) || name === "com_playerprofile" || name === "g_log"

function isPathValue(value: string): boolean {
  const text = value.trim()
  return !/^https?:\/\//i.test(text) && (/^(~|file:)/i.test(text) || /[/\\]/.test(text))
}

/** Whether the game reads back the same value after writing it to its config. */
function survivesSaving(
  value: Uint8Array,
  command: "bind" | "seta",
  name: string,
  dialect: ConfigDialect
): boolean {
  const written = command === "bind" ? [...value].flatMap((byte) => (byte === 34 ? [92, 34] : [byte])) : value
  const parsed = new ConfigDocument(
    concatBytes(utf8Bytes(`${command} ${name} "`), written, [34, 10]),
    dialect
  )
  const saved = parsed.commands[0]
  if (
    parsed.ignoredSuffix ||
    parsed.commands.length !== 1 ||
    !saved ||
    saved.splitAtLimit ||
    saved.failure ||
    saved.tokens.length !== 3
  ) {
    return false
  }
  const [verb, target, stored] = saved.tokens
  return (
    saved.tokens.every((token) => token.closed) &&
    verb.text === command &&
    target.text === name &&
    sameBytes(stored.value, value)
  )
}

class Reviewer {
  readonly #names: ConfigNames
  readonly #graph: ImportGraph
  readonly #files: ReadonlyMap<string, ConfigImportFile>
  readonly #maximumDepth: number

  constructor(
    names: ConfigNames,
    graph: ImportGraph,
    files: ReadonlyMap<string, ConfigImportFile>,
    maximumDepth: number
  ) {
    this.#names = names
    this.#graph = graph
    this.#files = files
    this.#maximumDepth = maximumDepth
  }

  assess(command: ConfigCommand, scope: Scope): Assessment {
    const result = new Assessment()
    const { document, budget, stack } = scope
    if (budget.left <= 0 || stack.length > this.#maximumDepth) {
      result.block("limit")
      return result
    }
    budget.left--
    const { tokens, name } = command
    if (
      document.ignoredSuffix ||
      command.splitAtLimit ||
      command.failure ||
      tokens.some((token) => !token.closed)
    ) {
      result.block("malformed")
    }
    if (tokens.length === 0) {
      result.importable = false
      return result
    }

    const assignment = commandAssignment(command, document, this.#names, (known) =>
      this.#graph.values.has(known)
    )
    if (assignment) {
      this.#assessSetting(assignment.name, assignment.value, document.dialect, result)
      if (this.#graph.credentialSources.has(assignment.name)) {
        result.block("credential")
      }
      if (name === "sets" || name === "setu") {
        result.add("network")
      }
      if (
        this.#graph.referenced.has(assignment.name) ||
        looksExecutable(assignment.value, document.dialect)
      ) {
        result.add("script")
        // Text stored from inside other stored text runs later, if at all. Only a line of the import is followed for loops.
        const follow = scope.detectCycles && scope.root
        const key = `variable:${assignment.name}`
        this.#expand(
          assignment.value,
          key,
          { ...scope, stack: follow ? [key] : stack, detectCycles: follow },
          result
        )
      }
      return result
    }
    if (command.kind === "setting") {
      result.block("malformed")
      return result
    }

    const words = tokens.slice(1).map((token) => token.text.toLowerCase())
    if (name === "bind") {
      this.#assessBinding(command, scope, result)
    } else if (name === "unbind") {
      if (tokens.length !== 2 || keyNumber(tokens[1].text, false) === null) {
        result.add("malformed", "needsOk", false)
      }
    } else if (name === "unbindall") {
      result.add("unbindAll")
    } else if (name === "exec") {
      this.#assessExec(tokens, scope, result)
    } else if (name === "vstr") {
      this.#assessVariable(tokens, scope, result)
    } else if (mutations.has(name)) {
      this.#assessMutation(name, tokens, scope, result)
    } else if (name === "wait") {
      if (tokens.length === 2 && words[0].trim().startsWith("-")) {
        result.block("negativeWait")
      } else {
        result.add("sideEffect")
      }
    } else if (connectCommands.has(name)) {
      result.add("connect")
    } else if (name === "quit") {
      result.add("quit")
    } else if (name === "rcon") {
      if (words.some((word) => isCredentialName(word) || word.split(" ").includes("login"))) {
        result.block("credential")
      } else {
        result.add("remoteConsole")
      }
    } else if (menuCommands.has(name)) {
      if (words.some((word) => word.includes("login") || word.includes("password"))) {
        result.block("credential")
      } else {
        result.add("chat")
      }
    } else if (name === "name") {
      result.add("identity")
    } else if (chatCommands.has(name)) {
      result.add("chat")
    } else if (fileCommands.has(name)) {
      result.add("fileWrite")
      if (words.some(isPathValue)) {
        result.block("filesystemPath")
      }
      // mp_quickmessage only opens the game's own menu. Nothing is said until the player picks a line there.
    } else if (name !== "mp_quickmessage") {
      this.#assessOther(name, document.dialect, result)
    }
    return result
  }

  #assessBinding(command: ConfigCommand, scope: Scope, result: Assessment): void {
    const { document, location } = scope
    const { dialect } = document
    const spelling = command.tokens[1]?.text ?? ""
    const key = keyNumber(spelling)
    const binding = commandBinding(command, document)
    if (key === null || !binding) {
      result.block("malformed")
      return
    }
    if (bindingWasTruncated(command)) {
      result.block("limit")
    }
    if (!survivesSaving(binding, "bind", keySpelling(key), dialect)) {
      result.block("malformed")
    }
    if (binding[0] === 43) {
      if (binding.includes(59)) {
        result.add("keyRelease")
      }
      // The game adds the key and the time to a held action when the key goes down and up.
      const event = new ConfigDocument(
        concatBytes(binding, utf8Bytes(` ${key} 1\n`)).subarray(0, 1023),
        dialect
      )
      for (const generated of event.commands) {
        if (generated.tokens.length === 0 || generated.tokens[0].span.start < binding.length) {
          continue
        }
        result.add("unknownForwardedCommand", "needsOk", false)
        result.effects.push({
          location: {
            file: location.file,
            context: [...location.context, "key event (illustrative time)"],
            span: generated.span,
          },
          command: generated,
          classification: "needsOk",
          reasons: ["unknownForwardedCommand"],
          details: latin1(event.commandBytes(generated)),
        })
      }
    }
    this.#expand(
      binding,
      `bind:${spelling}`,
      { ...scope, detectCycles: scope.detectCycles && scope.root },
      result
    )
  }

  #assessExec(tokens: ReadonlyArray<ConfigToken>, scope: Scope, result: Assessment): void {
    result.importable = false
    result.add("script")
    const path = tokens.length === 2 ? execPath(tokens[1].value) : null
    const target = path === null ? undefined : this.#files.get(path)
    if (path !== null) {
      result.dependencies.push({ kind: "exec", name: path, resolved: target !== undefined, locations: [] })
    }
    if (path === null || !target) {
      result.add("unresolvedExec")
      return
    }
    const key = `file:${path}`
    if (scope.stack.includes(key)) {
      if (scope.detectCycles) {
        result.block("cycle")
      }
      return
    }
    const location = { file: path, context: [], span: { start: 0, end: 0 } }
    this.#expand(target.document.bytes, null, { ...scope, location, stack: [...scope.stack, key] }, result)
  }

  #assessVariable(tokens: ReadonlyArray<ConfigToken>, scope: Scope, result: Assessment): void {
    if (tokens.length !== 2) {
      result.add("malformed", "needsOk", false)
      return
    }
    const variable = tokens[1].text.toLowerCase()
    const key = `variable:${variable}`
    const values = this.#sortedValues(variable)
    result.dependencies.push({
      kind: "vstr",
      name: variable,
      resolved: values.length > 0,
      locations: this.#graph.origins.get(variable) ?? [],
    })
    if (scope.stack.includes(key)) {
      if (scope.detectCycles) {
        result.block("cycle")
      }
      return
    }
    if (values.length === 0) {
      result.add("unresolvedVariable", "needsOk", false)
      return
    }
    for (const value of values) {
      if (value.length > 1022) {
        result.block("limit")
      } else {
        this.#expand(value, key, { ...scope, stack: [...scope.stack, key] }, result)
      }
      if (scope.budget.left <= 0) {
        result.block("limit")
        break
      }
    }
  }

  #assessMutation(name: string, tokens: ReadonlyArray<ConfigToken>, scope: Scope, result: Assessment): void {
    const { dialect } = scope.document
    if ((name === "increase" || name === "decrease") && this.#names.command(name, dialect) === null) {
      result.add("unknownForwardedCommand", "needsOk", false)
      return
    }
    if (tokens.length < 2) {
      result.add("malformed", "needsOk", false)
      return
    }
    const destination = tokens[1].text.toLowerCase()
    const later = { ...scope, detectCycles: false }
    const values = tokens.length > 2 ? tokens.slice(2).map((token) => token.value) : [new Uint8Array()]
    for (const value of values) {
      this.#assessSetting(destination, value, dialect, result)
      if (name === "setfromdvar" || !looksExecutable(value, dialect)) {
        continue
      }
      result.add("script")
      this.#expand(value, `value:${destination}`, later, result)
    }
    if (name !== "setfromdvar") {
      return
    }
    if (tokens.length !== 3) {
      result.add("malformed", "needsOk", false)
      return
    }

    const source = tokens[2].text.toLowerCase()
    const copied = this.#sortedValues(source)
    if (copied.length === 0) {
      result.add("unresolvedVariable", "needsOk", false)
    }
    for (const value of copied) {
      this.#assessSetting(destination, value, dialect, result)
      if (looksExecutable(value, dialect) || this.#graph.referenced.has(destination)) {
        result.add("script")
        this.#expand(value, `copied:${source}`, later, result)
      }
      if (scope.budget.left <= 0) {
        result.block("limit")
        break
      }
    }
    if (isCredentialName(source)) {
      result.block("credential")
    }
  }

  #assessOther(name: string, dialect: ConfigDialect, result: Assessment): void {
    const command = this.#names.command(name, dialect)
    if (isCredentialName(name) || name.includes("login")) {
      result.block("credential")
    } else if (isPathName(name)) {
      result.block("filesystemPath")
    } else if (isInert(name)) {
      result.add("inertName", "needsOk", false)
      result.add("unknownForwardedCommand", "needsOk", false)
    } else if (command) {
      if (!command.bindable || !(/^[+-]/.test(name) || safeActions.has(name))) {
        result.add("sideEffect")
      }
    } else if (this.#names.setting(name, dialect)) {
      result.importable = false
    } else {
      result.add("unknownForwardedCommand", "needsOk", false)
    }
  }

  #assessSetting(name: string, value: Uint8Array, dialect: ConfigDialect, result: Assessment): void {
    const info = this.#names.setting(name, dialect)
    if (
      (this.#graph.archivedNames.has(name) || info?.archived) &&
      !survivesSaving(value, "seta", name, dialect)
    ) {
      result.block("malformed")
    }
    const text = latin1(value)
    if (isCredentialName(name) || hasCredentialUrl(text)) {
      result.block("credential")
    }
    if (isPathName(name) || isPathValue(text)) {
      result.block("filesystemPath")
    }
    if (name.startsWith("cg_fov")) {
      result.block("protectedSetting")
    }
    if (info) {
      if (info.inert) {
        result.add("inertName")
      }
      if (info.cheatProtected || info.readOnly || info.writeProtected) {
        result.block("protectedSetting")
      } else if (!info.inert && !info.archived) {
        result.add("sideEffect")
      }
    } else {
      result.add(isInert(name) ? "inertName" : "unknownSetting")
    }
    if (name === "name" || name === "cl_anonymous") {
      result.add("identity")
    }
    if (isNetwork(name)) {
      result.add("network")
    }
    if (sessionSettings.has(name)) {
      result.add("sideEffect")
    }
  }

  /** Reviews stored text as if it ran here. `label` says where the text is stored. */
  #expand(bytes: Uint8Array, label: string | null, scope: Scope, result: Assessment): void {
    const document = new ConfigDocument(bytes, scope.document.dialect)
    const context = label === null ? [] : [...scope.location.context, label]
    const stack = label?.startsWith("bind:") ? [...scope.stack, label] : scope.stack
    for (const command of document.commands) {
      if (command.tokens.length === 0 && !command.failure && !command.splitAtLimit) {
        continue
      }
      if (scope.budget.left <= 0) {
        result.block("limit")
        break
      }
      const location = { file: scope.location.file, context, span: command.span }
      const child = this.assess(command, { ...scope, document, location, stack, root: false })
      child.effects.unshift({
        location,
        command,
        classification: child.level,
        reasons: [...child.reasons],
        details: details(child, command, document),
      })
      result.merge(child)
    }
  }

  #sortedValues(name: string): Array<Uint8Array> {
    const values = [...(this.#graph.values.get(name) ?? [])]
    return values.sort(([left], [right]) => compareText(left, right)).map(([, value]) => value)
  }
}

const details = (result: Assessment, command: ConfigCommand, document: ConfigDocument): string =>
  result.reasons.has("credential") ? hidden : latin1(document.commandBytes(command))

export function reviewImport(
  bundle: ConfigImportBundle,
  names: ConfigNames,
  { maximumEffects = 4096, maximumDepth = 32 } = {}
): ConfigImportReview {
  const files = new Map<string, ConfigImportFile>()
  for (const file of bundle.files) {
    if (!files.has(file.path)) {
      files.set(file.path, file)
    }
  }
  const tooLarge =
    bundle.files.length > importLimits.maximumFiles ||
    bundle.files.reduce((size, file) => size + file.document.bytes.length, 0) >
      importLimits.maximumTotalBytes ||
    bundle.files.some((file) => file.document.bytes.length > maxConfigBytes)
  const graph = new ImportGraph(bundle.files, names)
  const reviewer = new Reviewer(names, graph, files, maximumDepth)
  const candidates = bundle.files.flatMap(({ path, document }) =>
    document.commands
      .filter(({ span }) => span.end > span.start)
      .map((command): ConfigImportCandidate => {
        const location = { file: path, context: [], span: command.span }
        const budget = { left: maximumEffects }
        const result = reviewer.assess(command, {
          document,
          location,
          stack: [],
          detectCycles: true,
          root: true,
          budget,
        })
        if (tooLarge || graph.limited) {
          result.block("limit")
        }
        return {
          id: `${path}:${command.span.start}`,
          location,
          command,
          classification: result.level,
          importable: result.importable,
          selectedByDefault: result.level === "safe" && result.importable,
          reasons: [...result.reasons],
          effects: result.effects,
          dependencies: result.dependencies,
          details: details(result, command, document),
        }
      })
  )
  return { bundle, candidates }
}
