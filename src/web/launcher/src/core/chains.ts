import { compareText, concatBytes, hex, sameBytes, utf8Bytes } from "./bytes.ts"
import { ConfigChainMachine, blocksCompilation } from "./chain-machine.ts"
import type { ConfigChainIssue, ConfigChainTrace } from "./chain-machine.ts"
import {
  ConfigDocument,
  ConfigEditError,
  encodeConfigText,
  keyNumber,
  keySpelling,
  maxConfigBytes,
  validSettingName,
} from "./config-document.ts"
import type { ConfigDialect, ConfigToken } from "./config-document.ts"
import { sameKey } from "./config-script.ts"
import { isJsonArray, member, parseJson } from "./json.ts"
import type { JsonValue } from "./json.ts"
import { ConfigProfileError, encodeMetadata, isProfileId, sameVersion } from "./profile.ts"
import type { ConfigMetadata, ConfigProfileRead, ConfigProfileVersion } from "./profile.ts"
import { sha256 } from "./sha256.ts"

// Advanced binds: several commands on one press, a setting that changes on each press, or
// steps that follow each other. Steps live in helper variables in a file of the loadout's own.

export type ConfigChainBehavior =
  | { readonly kind: "commands"; readonly steps: ReadonlyArray<string> }
  | { readonly kind: "settingCycle"; readonly setting: string; readonly values: ReadonlyArray<string> }
  | { readonly kind: "commandCycle"; readonly states: ReadonlyArray<ReadonlyArray<string>> }

export interface ConfigChain {
  readonly id: string
  readonly key: string
  readonly behavior: ConfigChainBehavior
  readonly name?: string
}

const chainMessages = {
  invalidIdentity: "Use a unique chain identifier with ASCII letters, numbers and underscores.",
  duplicateKey: "Two chains use the same game key. Choose a different key.",
  invalidCommands: "Each step needs a complete command within the game's line and token limits.",
  unsafeQuotes:
    "The game's quote rules change this script. Remove embedded quotes or use a direct multi-command bind. Windows export cannot preserve quotes inside archived helper values.",
  heldActionInCycle:
    "A vstr cycle cannot release a held + action. Use a direct bind starting with that action.",
  helperTooLong:
    "This step exceeds the game's 1,022-byte executable command limit. Split it into shorter steps.",
  unsafeExecution:
    "This chain repeats without another keypress, or exceeds the preview's execution limits. Remove the recursive exec/vstr call.",
  opaqueOwnedFile:
    "This chain file or its saved definitions changed outside Config Studio. Preserve it and review the text before replacing it.",
  conflictNeedsReview: "This key already has a different binding. Review and confirm replacing it.",
  locked: "Unlock this bind before changing this chain.",
  portableDependency:
    "This loadout requires an exec file, an unresolved variable, or an unarchived script helper. Include and review those commands in the loadout before exporting for Windows.",
  portablePreviewLimit:
    "This imported script has more states than the 128-press export preview can verify. Simplify the cycle or review and export its dependencies separately.",
} as const

export type ConfigChainFailure = keyof typeof chainMessages

export class ConfigChainError extends Error {
  readonly failure: ConfigChainFailure
  constructor(failure: ConfigChainFailure, setting?: string) {
    super(setting === undefined ? chainMessages[failure] : `Unlock ${setting} before changing this chain.`)
    this.failure = failure
  }
}

export type ConfigChainKind = "empty" | "direct" | "multiCommand" | "settingCycle" | "opaque"
export interface ConfigChainInspection {
  readonly kind: ConfigChainKind
  readonly binding: Uint8Array | null
  readonly press: ConfigChainTrace
  readonly release: ConfigChainTrace
}

export interface ConfigChainEdit {
  readonly profileId: string
  readonly before: ConfigProfileVersion
  readonly document: ConfigDocument
  readonly metadata: ConfigMetadata
  readonly script: Uint8Array
  readonly runtimeVariables: ReadonlyArray<string>
  readonly issues: ReadonlyArray<ConfigChainIssue>
  readonly conflictingKeys: ReadonlyArray<string>
  readonly chains: ReadonlyArray<ConfigChain>
}

interface Compilation {
  readonly script: Uint8Array
  /** By key name, in the order of those names. */
  readonly bindings: ReadonlyMap<string, Uint8Array>
  readonly variables: ReadonlyArray<string>
  readonly issues: ReadonlyMap<string, ConfigChainIssue>
}

const previewTurns = 128
const maxLine = 4094
const settingCommands: ReadonlySet<string> = new Set([
  "set",
  "seta",
  "sets",
  "setu",
  "toggle",
  "togglep",
  "reset",
  "setfromdvar",
])
const forbiddenBytes = [0, 10, 13]
const fail = (failure: ConfigChainFailure): never => {
  throw new ConfigChainError(failure)
}

const digestName = (text: string): string => hex(sha256(utf8Bytes(text.toLowerCase())).subarray(0, 20))

/** The helper file of a loadout, beside the game's other configs. */
export function chainFileName(profileId: string): string {
  if (!isProfileId(profileId)) {
    throw new ConfigProfileError("invalidIdentifier")
  }
  return `cs_${digestName(profileId)}.cfg`
}

const waitModes = (dialect: ConfigDialect): ReadonlyArray<boolean> =>
  dialect === "cod2x" ? [false, true] : [false]
const issueKey = ({ problem, name }: ConfigChainIssue): string => `${problem}:${name ?? ""}`

const parsedCommands = (value: Uint8Array, dialect: ConfigDialect): Array<ReadonlyArray<ConfigToken>> =>
  new ConfigDocument(value, dialect).commands
    .map(({ tokens }) => tokens)
    .filter((tokens) => tokens.length > 0)

export function inspectBinding(
  key: string,
  document: ConfigDocument,
  options: { files?: ReadonlyMap<string, Uint8Array>; waitDisabled?: boolean } = {}
): ConfigChainInspection {
  const binding = document.effectiveBindBytes(key)
  const bytes = binding ?? new Uint8Array()
  const machine = new ConfigChainMachine(document.dialect, options)
  machine.execute(document.bytes)
  const number = keyNumber(key) ?? 0
  const press = machine.keyEvent(bytes, number, true, 100)
  const release = machine.keyEvent(bytes, number, false, 200)
  return { kind: bindingKind(new ConfigDocument(bytes, document.dialect)), binding, press, release }
}

const opaqueKinds: ReadonlySet<string> = new Set(["vstr", "exec", "setting", "bind", "unbind", "unbindall"])
function bindingKind(parsed: ConfigDocument): ConfigChainKind {
  if (parsed.bytes.length === 0) {
    return "empty"
  }
  const live = parsed.commands.filter(({ tokens }) => tokens.length > 0)
  if (
    parsed.diagnostics.length > 0 ||
    parsed.commands.some(({ comments }) => comments.length > 0) ||
    live.some(({ kind }) => opaqueKinds.has(kind))
  ) {
    return "opaque"
  }
  if (live.length === 1 && live[0].name === "toggle" && live[0].tokens.length >= 4) {
    return "settingCycle"
  }
  return live.length > 1 ? "multiCommand" : "direct"
}

/** The loadout's own advanced binds. Throws when its helper file is not the one they produce. */
export function ownedChains(read: ConfigProfileRead): ReadonlyArray<ConfigChain> {
  const { chainDefinitions } = read.metadata
  if (!chainDefinitions) {
    return read.version.chain === null ? [] : fail("opaqueOwnedFile")
  }
  const chains = decodeChains(chainDefinitions)
  const { script } = compile(chains, read.profile.id, read.document.dialect)
  return sameBytes(read.version.chain, script.length === 0 ? null : script) ? chains : fail("opaqueOwnedFile")
}

/** The edit that gives a loadout exactly these advanced binds. Throws when it would break a rule or a lock. */
export function prepareChains(chains: ReadonlyArray<ConfigChain>, read: ConfigProfileRead): ConfigChainEdit {
  const { dialect } = read.document
  const previous = ownedChains(read)
  const old = compile(previous, read.profile.id, dialect)
  const next = compile(chains, read.profile.id, dialect)
  const issues = new Map(next.issues)
  const conflictingKeys: Array<string> = []
  let { document } = read
  for (const [key, binding] of old.bindings) {
    if (next.bindings.has(key) || !sameBytes(document.effectiveBindBytes(key), binding)) {
      continue
    }
    checkExistingLocks(key, binding, read)
    document = document.removeBind(key)
  }
  for (const [key, binding] of next.bindings) {
    const existing = document.effectiveBindBytes(key)
    if (sameBytes(existing, binding)) {
      continue
    }
    checkLocks(key, parsedCommands(binding, dialect), read)
    if (existing && existing.length > 0) {
      checkExistingLocks(key, existing, read)
      if (!sameBytes(existing, old.bindings.get(key) ?? null)) {
        conflictingKeys.push(key)
      }
    }
    document = document.setBind(key, binding)
  }

  const definitions = chains.length === 0 ? null : encodeChains(chains)
  const changed = !sameBytes(previous.length === 0 ? null : encodeChains(previous), definitions)
  if (changed) {
    for (const chain of [...previous, ...chains]) {
      checkLocks(
        chain.key,
        behaviorTexts(chain.behavior).flatMap((text) => parsedCommands(encodeConfigText(text), dialect)),
        read
      )
    }
  }

  const ownNames = new Set(next.variables)
  if (
    read.document.commands.some(
      ({ kind, tokens }) =>
        kind === "setting" && tokens.length > 1 && ownNames.has(tokens[1].text.toLowerCase())
    )
  ) {
    fail("opaqueOwnedFile")
  }

  for (const waitDisabled of waitModes(dialect)) {
    const machine = new ConfigChainMachine(dialect, { waitDisabled })
    machine.execute(document.bytes)
    machine.execute(next.script)
    for (const [key, binding] of next.bindings) {
      previewUntilRepeat(
        machine,
        key,
        binding,
        (trace) => {
          if (trace.issues.some(blocksCompilation)) {
            fail("unsafeExecution")
          }
          if (changed) {
            checkLocks(key, trace.commands, read)
          }
          for (const issue of trace.issues) {
            issues.set(issueKey(issue), issue)
          }
        },
        changed && read.metadata.locks.length > 0 ? "unsafeExecution" : null
      )
    }
  }
  return {
    profileId: read.profile.id,
    before: read.version,
    document,
    metadata: { ...read.metadata, chainDefinitions: definitions },
    script: next.script,
    runtimeVariables: next.variables,
    issues: [...issues.values()],
    conflictingKeys,
    chains,
  }
}

export const chainEditVersion = (edit: ConfigChainEdit): ConfigProfileVersion => ({
  config: edit.document.bytes,
  metadata: encodeMetadata(edit.metadata),
  chain: edit.script.length === 0 ? null : edit.script,
})

/** Prepares an edit again for the loadout as it is now. Throws when it changed or a key needs an answer. */
export function confirmChains(
  edit: ConfigChainEdit,
  current: ConfigProfileRead,
  replaceConflicts = false
): ConfigChainEdit {
  if (!sameVersion(edit.before, current.version) || current.document.dialect !== edit.document.dialect) {
    throw new ConfigProfileError("conflict")
  }
  const verified = prepareChains(edit.chains, current)
  if (verified.conflictingKeys.length > 0 && !replaceConflicts) {
    fail("conflictNeedsReview")
  }
  return verified
}

/** One config file that also works in the original game on Windows, with its helpers inside. */
export function windowsExport(read: ConfigProfileRead): Uint8Array {
  const { dialect } = read.document
  const portable = compile(ownedChains(read), read.profile.id, dialect, true)
  const last = read.document.bytes.at(-1)
  const bytes = concatBytes(
    read.document.bytes,
    last === undefined || last === 10 || last === 13 ? [] : [10],
    portable.script
  )
  if (bytes.length > maxConfigBytes) {
    throw new ConfigEditError("commandBufferOverflow")
  }
  const parsed = new ConfigDocument(bytes, dialect)
  if (parsed.diagnostics.length > 0) {
    fail("unsafeQuotes")
  }

  const archived = new Set<string>()
  for (const command of parsed.commands) {
    if (command.name !== "seta" || command.tokens.length < 3) {
      continue
    }
    const name = command.tokens[1].text
    const value = new ConfigDocument(parsed.commandBytes(command), dialect).effectiveSettingBytes(name)
    if (value && (value.includes(34) || value.at(-1) === 92)) {
      fail("unsafeQuotes")
    }
    archived.add(name.toLowerCase())
  }
  const machine = new ConfigChainMachine(dialect)
  const check = (trace: ConfigChainTrace) => {
    if (!trace.complete) {
      fail("portableDependency")
    }
    if (machine.unsafeArchivedVariables.size > 0) {
      fail("unsafeQuotes")
    }
  }
  check(machine.execute(bytes))
  for (const key of everyKey()) {
    const binding = parsed.effectiveBindBytes(key)
    if (binding) {
      previewUntilRepeat(machine, key, binding, check, "portablePreviewLimit")
    }
  }
  if (![...machine.referencedVariables].every((name) => archived.has(name))) {
    fail("portableDependency")
  }
  return bytes
}

function triggerNumber(key: string) {
  const number = keyNumber(key)
  if (number === null) {
    throw new ConfigEditError("invalidKey")
  }
  return number
}

/** Every key the game knows once, by the name it writes. */
function everyKey(): Array<string> {
  const keys = new Map<string, string>()
  for (let number = 0; number < 256; number++) {
    const spelling = keySpelling(number)
    if (keyNumber(spelling) !== null && !keys.has(spelling.toLowerCase())) {
      keys.set(spelling.toLowerCase(), spelling)
    }
  }
  return [...keys.values()]
}

function compile(
  chains: ReadonlyArray<ConfigChain>,
  profileId: string,
  dialect: ConfigDialect,
  portable = false
): Compilation {
  if (!isProfileId(profileId)) {
    throw new ConfigProfileError("invalidIdentifier")
  }
  const ids = new Set<string>()
  const triggers = new Map<string, Uint8Array>()
  const variables: Array<string> = []
  const lines: Array<Uint8Array> = []
  let presses = 3
  for (const { id, key, behavior } of chains) {
    if (id.length > 40 || !validSettingName(id) || ids.has(id.toLowerCase())) {
      fail("invalidIdentity")
    }
    ids.add(id.toLowerCase())
    const number = triggerNumber(key)
    if (number === 96 || number === 126) {
      throw new ConfigEditError("invalidKey")
    }
    const spelling = keySpelling(number)
    if (triggers.has(spelling)) {
      fail("duplicateKey")
    }
    let trigger: Uint8Array
    if (behavior.kind === "commands") {
      trigger = joinCommands(behavior.steps, dialect)
    } else if (behavior.kind === "settingCycle") {
      trigger = settingCycle(behavior.setting, behavior.values, dialect)
    } else {
      const cycle = commandCycle(id, behavior.states, dialect, portable)
      trigger = cycle.trigger
      variables.push(...cycle.variables)
      lines.push(...cycle.lines)
      if (lines.reduce((size, line) => size + line.length, 0) > maxConfigBytes) {
        throw new ConfigEditError("commandBufferOverflow")
      }
      presses = Math.max(presses, behavior.states.length)
    }
    // A held action gets the key and the time added when the key goes down and up.
    if (trigger.length > 1023 || (trigger[0] === 43 && trigger.length + " 255 -2147483648\n".length > 1023)) {
      throw new ConfigEditError("bindTooLong")
    }
    new ConfigDocument(new Uint8Array(), dialect).setBind(spelling, trigger)
    triggers.set(spelling, trigger)
  }

  const script = concatBytes(...lines)
  const bindings = new Map([...triggers].sort(([left], [right]) => compareText(left, right)))
  const issues = new Map<string, ConfigChainIssue>()
  const observe = (trace: ConfigChainTrace) => {
    if (trace.issues.some(blocksCompilation)) {
      fail("unsafeExecution")
    }
    for (const issue of trace.issues) {
      issues.set(issueKey(issue), issue)
    }
  }
  for (const waitDisabled of waitModes(dialect)) {
    const machine = new ConfigChainMachine(dialect, { waitDisabled })
    observe(machine.execute(script))
    for (const [key, trigger] of bindings) {
      const number = triggerNumber(key)
      for (let press = 0; press < presses; press++) {
        observe(machine.keyEvent(trigger, number, true, 100))
        observe(machine.keyEvent(trigger, number, false, 200))
      }
    }
  }
  return { script, bindings, variables, issues }
}

function settingCycle(setting: string, values: ReadonlyArray<string>, dialect: ConfigDialect): Uint8Array {
  if (!validSettingName(setting) || values.length < 2) {
    fail("invalidCommands")
  }
  const words = values.map((value) => {
    encodeConfigText(value)
    if (/[\0\n\r"]/.test(value) || value.endsWith("\\")) {
      fail("unsafeQuotes")
    }
    return /^[0-9+.-]+$/.test(value) ? value : `"${value}"`
  })
  const trigger = encodeConfigText(`toggle ${setting} ${words.join(" ")}`)
  validCommands(trigger, dialect)
  return trigger
}

function commandCycle(
  id: string,
  states: ReadonlyArray<ReadonlyArray<string>>,
  dialect: ConfigDialect,
  portable: boolean
) {
  if (states.length < 2 || states.length > previewTurns) {
    fail("invalidCommands")
  }
  const prefix = `cs_b2_${digestName(id)}`
  const pointer = `${prefix}_next`
  const names = states.map((_, index) => `${prefix}_s${index}`)
  const verb = portable ? "seta" : "set"
  const helper = (name: string, value: Uint8Array): Uint8Array => {
    if (value.length > 1022) {
      fail("helperTooLong")
    }
    if ((portable && value.includes(34)) || value.at(-1) === 92) {
      fail("unsafeQuotes")
    }
    const escaped = [...value].flatMap((byte) => (byte === 34 ? [92, 34] : [byte]))
    const line = concatBytes(encodeConfigText(`${verb} ${name} "`), escaped, [34])
    const { commands } = validCommands(line, dialect)
    const [first, second, third, ...rest] = commands[0]?.tokens ?? []
    if (
      commands.length !== 1 ||
      first?.text !== verb ||
      second?.text !== name ||
      !third ||
      rest.length > 0 ||
      !sameBytes(third.value, value)
    ) {
      fail("unsafeQuotes")
    }
    return concatBytes(line, [10])
  }
  const lines = states.map((state, index) => {
    const body = joinCommands(state, dialect)
    if (parsedCommands(body, dialect).some((tokens) => tokens[0].value[0] === 43)) {
      fail("heldActionInCycle")
    }
    return helper(
      names[index],
      concatBytes(body, encodeConfigText(`; ${verb} ${pointer} vstr ${names[(index + 1) % names.length]}`))
    )
  })
  lines.push(helper(pointer, encodeConfigText(`vstr ${names[0]}`)))
  return { trigger: encodeConfigText(`vstr ${pointer}`), variables: [...names, pointer], lines }
}

/** Joins complete commands and makes sure the game still reads each of them as it was typed. */
function joinCommands(commands: ReadonlyArray<string>, dialect: ConfigDialect): Uint8Array {
  if (commands.length === 0) {
    fail("invalidCommands")
  }
  const expected: Array<ReadonlyArray<ConfigToken>> = []
  for (const text of commands) {
    const parsed = validCommands(encodeConfigText(text), dialect).commands
    const only = parsed[0]
    if (parsed.length !== 1 || !only || only.tokens.length === 0 || only.comments.length > 0) {
      return fail("invalidCommands")
    }
    expected.push(only.tokens)
  }
  const joined = encodeConfigText(commands.join("; "))
  const actual = validCommands(joined, dialect).commands
  const same =
    actual.length === expected.length &&
    actual.every(
      ({ tokens }, index) =>
        tokens.length === expected[index].length &&
        tokens.every((token, position) => sameBytes(token.value, expected[index][position].value))
    )
  return same ? joined : fail("unsafeQuotes")
}

function validCommands(bytes: Uint8Array, dialect: ConfigDialect): ConfigDocument {
  if (bytes.length > maxLine || forbiddenBytes.some((byte) => bytes.includes(byte))) {
    fail("invalidCommands")
  }
  const parsed = new ConfigDocument(bytes, dialect)
  if (parsed.diagnostics.length > 0) {
    fail("invalidCommands")
  }
  // Outside quotes the game takes a byte above 127 for a space.
  const quoted = parsed.commands.flatMap(({ tokens }) => tokens).filter((token) => token.kind === "quoted")
  if (
    bytes.some(
      (byte, index) => byte >= 128 && !quoted.some(({ span }) => index >= span.start && index < span.end)
    )
  ) {
    fail("invalidCommands")
  }
  return parsed
}

export function behaviorTexts(behavior: ConfigChainBehavior): ReadonlyArray<string> {
  if (behavior.kind === "commands") {
    return behavior.steps
  }
  return behavior.kind === "commandCycle" ? behavior.states.flat() : [`toggle ${behavior.setting}`]
}

function checkExistingLocks(key: string, binding: Uint8Array, read: ConfigProfileRead): void {
  if (read.metadata.locks.length === 0) {
    return
  }
  checkLocks(key, parsedCommands(binding, read.document.dialect), read)
  const machine = new ConfigChainMachine(read.document.dialect)
  machine.execute(read.document.bytes)
  if (read.version.chain) {
    machine.execute(read.version.chain)
  }
  previewUntilRepeat(
    machine,
    key,
    binding,
    (trace) => {
      if (trace.issues.some(blocksCompilation)) {
        fail("unsafeExecution")
      }
      checkLocks(key, trace.commands, read)
    },
    "unsafeExecution"
  )
}

function checkLocks(
  key: string,
  commands: ReadonlyArray<ReadonlyArray<ConfigToken>>,
  read: ConfigProfileRead
): void {
  if (read.metadata.locks.length === 0) {
    return
  }
  const names = new Set<string>()
  for (const tokens of commands) {
    const name = tokens[0].text.toLowerCase()
    names.add(name)
    if (tokens.length > 1 && settingCommands.has(name)) {
      names.add(tokens[1].text.toLowerCase())
    }
  }
  for (const lock of [...read.metadata.locks].sort(compareText)) {
    const name = lock.toLowerCase()
    if (
      (name.startsWith("bind:") && sameKey(name.slice(5), key)) ||
      names.has(name.startsWith("action:") ? name.slice(7) : name)
    ) {
      throw new ConfigChainError("locked", lock)
    }
  }
}

/** Presses and releases a key until the variables are back in a state seen before. */
function previewUntilRepeat(
  machine: ConfigChainMachine,
  key: string,
  binding: Uint8Array,
  observe: (trace: ConfigChainTrace) => void,
  failure: ConfigChainFailure | null
): void {
  const number = triggerNumber(key)
  const seen = new Set<string>()
  for (let turn = 0; turn <= previewTurns; turn++) {
    const state = machine.state(true)
    if (seen.has(state)) {
      return
    }
    seen.add(state)
    if (turn === previewTurns) {
      break
    }
    observe(machine.keyEvent(binding, number, true, 100))
    observe(machine.keyEvent(binding, number, false, 200))
  }
  if (failure) {
    fail(failure)
  }
}

// The shape every launcher writes, with its members in alphabetical order.
function encodeChains(chains: ReadonlyArray<ConfigChain>): Uint8Array {
  return utf8Bytes(
    JSON.stringify(
      chains.map(({ behavior, id, key, name }) => {
        let tagged: JsonValue
        if (behavior.kind === "commands") {
          tagged = { commands: { _0: behavior.steps } }
        } else if (behavior.kind === "commandCycle") {
          tagged = { commandCycle: { steps: behavior.states } }
        } else {
          tagged = { settingCycle: { name: behavior.setting, values: behavior.values } }
        }
        return { behavior: tagged, id, key, name }
      })
    )
  )
}

const list = (value: JsonValue | undefined): ReadonlyArray<JsonValue> =>
  isJsonArray(value) ? value : fail("opaqueOwnedFile")

const text = (value: JsonValue | undefined): string =>
  typeof value === "string" ? value : fail("opaqueOwnedFile")

function decodeChains(bytes: Uint8Array): ReadonlyArray<ConfigChain> {
  const texts = (value: JsonValue | undefined): ReadonlyArray<string> => list(value).map(text)
  let root: JsonValue
  try {
    root = parseJson(bytes)
  } catch {
    return fail("opaqueOwnedFile")
  }
  return list(root).map((item) => {
    const tagged = member(item, "behavior")
    const tags = Object.keys(tagged ?? {})
    const value = member(tagged, tags[0] ?? "")
    let behavior: ConfigChainBehavior
    if (tags.length !== 1) {
      return fail("opaqueOwnedFile")
    }
    if (tags[0] === "commands") {
      behavior = { kind: "commands", steps: texts(member(value, "_0")) }
    } else if (tags[0] === "settingCycle") {
      behavior = {
        kind: "settingCycle",
        setting: text(member(value, "name")),
        values: texts(member(value, "values")),
      }
    } else if (tags[0] === "commandCycle") {
      behavior = { kind: "commandCycle", states: list(member(value, "steps")).map(texts) }
    } else {
      return fail("opaqueOwnedFile")
    }
    const name = member(item, "name")
    return {
      id: text(member(item, "id")),
      key: text(member(item, "key")),
      behavior,
      ...(name !== undefined && name !== null && { name: text(name) }),
    }
  })
}
