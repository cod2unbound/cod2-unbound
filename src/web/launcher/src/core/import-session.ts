import { compareText, concatBytes, latin1, sameBytes } from "./bytes.ts"
import { ConfigDocument, keyNumber, maxConfigBytes } from "./config-document.ts"
import type { ConfigCommand, ConfigDialect } from "./config-document.ts"
import { commandAssignment, commandBinding } from "./config-script.ts"
import type { ConfigNames } from "./config-script.ts"
import { machineSettings } from "./game-settings.ts"
import { ConfigImportError, importLevels, riskSummaries } from "./import-review.ts"
import type { ConfigImportBundle, ConfigImportCandidate, ConfigImportReview } from "./import-review.ts"
import { reviewImport } from "./import-safety.ts"
import { newMetadata } from "./profile.ts"
import type {
  ConfigHistoryEntry,
  ConfigMetadata,
  ConfigOrigin,
  ConfigProfileRead,
  ConfigProfileVersion,
} from "./profile.ts"

// One import on its way into a loadout: which lines the player takes, what they replace, and
// the document that comes out. Lines that are blocked, locked or belong to this device cannot be taken.

const sessionMessages = {
  invalidBundle: "The import files are missing, duplicated or use a different config dialect.",
  unavailableSelection: "This command is blocked, locked or belongs to machine settings.",
  emptySelection: "Select at least one config change.",
  unsafeComposition:
    "These selected commands cannot be safely combined with this loadout. Review their dependencies and scripts.",
  alreadyApplied: "This import has already been applied.",
  applyInProgress: "This import is already being applied.",
} as const
export type ConfigImportSessionFailure = keyof typeof sessionMessages

export class ConfigImportSessionError extends Error {
  readonly failure: ConfigImportSessionFailure
  constructor(failure: ConfigImportSessionFailure) {
    super(sessionMessages[failure])
    this.failure = failure
  }
}

/** Why a line stays with this device and is not taken over from someone else's config. */
export const platformNotes = {
  display: "Resolution and display modes are chosen for this browser. Imported ones are omitted.",
  launcher:
    "This value belongs to this browser’s launcher settings. Choose it there instead of importing a machine-specific value.",
  device: "This Windows input or driver choice does nothing in a browser. Your own device settings stay.",
  key: "This key has no supported mapping here. Choose a key in Binds.",
  commandKey:
    "Command is a Mac key, rather than a verified Windows mapping. Choose the intended key in Binds.",
} as const
export type ConfigPlatformNote = keyof typeof platformNotes

export type ConfigImportPlatform = "native" | "windows"
export type ConfigImportMode = "review" | "everything"
export type ConfigImportTarget =
  | { readonly kind: "newLoadout"; readonly id: string; readonly displayName: string }
  | { readonly kind: "existing"; readonly read: ConfigProfileRead }

export interface ConfigImportRow {
  readonly id: string
  readonly candidate: ConfigImportCandidate
  readonly title: string
  readonly group: "Settings" | "Bindings" | "Commands"
  /** Null when there is none or when it holds a password, key or login. */
  readonly oldValue: string | null
  readonly newValue: string | null
  readonly sourceLine: string | null
  readonly previousLine: string | null
  readonly lockedNames: ReadonlyArray<string>
  readonly platformNote: ConfigPlatformNote | null
  readonly canSelect: boolean
}

export interface ConfigImportWrite {
  readonly profileId: string
  readonly document: ConfigDocument
  readonly metadata: ConfigMetadata
  /** The version the player reviewed against, or null for a new loadout. */
  readonly expected: ConfigProfileVersion | null
  readonly summary: string
  readonly operationId: string
}

export interface ConfigImportReceipt {
  readonly profileId: string
  readonly entry: ConfigHistoryEntry
}

export interface ConfigImportStore {
  readonly dialect: ConfigDialect
  /** Writes it as one change with one history entry. Asked again with the same operation, it answers with the first receipt. */
  commitReviewed(write: ConfigImportWrite): Promise<ConfigImportReceipt>
}

export interface ConfigImportSessionOptions {
  readonly sourcePlatform?: ConfigImportPlatform
  readonly origin?: ConfigOrigin
}

const mutations: ReadonlySet<string> = new Set([
  "toggle",
  "togglep",
  "reset",
  "setfromdvar",
  "increase",
  "decrease",
])
const displaySettings: ReadonlySet<string> = new Set([
  "r_mode",
  "r_customwidth",
  "r_customheight",
  "r_fullscreen",
  "r_borderless",
  "r_displayrefresh",
  "r_aspectratio",
  "r_swapinterval",
])
const windowsDeviceSettings: ReadonlySet<string> = new Set([
  "in_mouse",
  "in_joystick",
  "m_rawinput",
  "cl_mouseaccel_windows",
  "snd_provider",
  "s_provider",
])
const commandKey = 150

const writesSetting = ({ kind, name }: ConfigCommand): boolean => kind === "setting" || mutations.has(name)
const allCommands = ({ command, effects }: ConfigImportCandidate): Array<ConfigCommand> =>
  [command, ...effects.map((effect) => effect.command)].filter(({ tokens }) => tokens.length > 0)
const sameTokens = (left: ConfigCommand, right: ConfigCommand): boolean =>
  left.tokens.length === right.tokens.length &&
  left.tokens.every((token, index) => sameBytes(token.value, right.tokens[index].value))
const boundKey = ({ kind, tokens }: ConfigCommand): number | null =>
  kind === "bind" && tokens.length > 1 ? keyNumber(tokens[1].text) : null

const unsafe = (): never => {
  throw new ConfigImportSessionError("unsafeComposition")
}

type ImportedConfig = { readonly document: ConfigDocument; readonly metadata: ConfigMetadata }

export class ConfigImportSession {
  readonly review: ConfigImportReview
  readonly dialect: ConfigDialect
  readonly origin: ConfigOrigin
  readonly sourcePlatform: ConfigImportPlatform
  readonly #names: ConfigNames
  readonly #documents: ReadonlyMap<string, ConfigDocument>
  readonly #operationId = crypto.randomUUID()
  #target: ConfigImportTarget
  #mode: ConfigImportMode = "review"
  #rows: ReadonlyArray<ConfigImportRow> = []
  #selected: ReadonlySet<string> = new Set()
  #receipt: ConfigImportReceipt | null = null
  #applying = false

  constructor(
    bundle: ConfigImportBundle,
    dialect: ConfigDialect,
    names: ConfigNames,
    displayName: string,
    { sourcePlatform = "native", origin }: ConfigImportSessionOptions = {}
  ) {
    this.#documents = new Map(bundle.files.map((file) => [file.path, file.document]))
    if (
      this.#documents.size !== bundle.files.length ||
      !this.#documents.has(bundle.entryPath) ||
      bundle.files.some((file) => file.document.dialect !== dialect)
    ) {
      throw new ConfigImportSessionError("invalidBundle")
    }
    this.#names = names
    this.dialect = dialect
    this.sourcePlatform = sourcePlatform
    this.origin = origin ?? { kind: "imported", source: bundle.source.kind }
    this.review = reviewImport(bundle, names)
    this.#target = {
      kind: "newLoadout",
      id: `Import-${crypto.randomUUID().slice(0, 24).toUpperCase()}`,
      displayName,
    }
    this.#refresh()
  }

  #document(file: string) {
    const document = this.#documents.get(file)
    if (!document) {
      throw new ConfigImportSessionError("invalidBundle")
    }
    return document
  }

  get target(): ConfigImportTarget {
    return this.#target
  }

  get mode(): ConfigImportMode {
    return this.#mode
  }

  get rows(): ReadonlyArray<ConfigImportRow> {
    return this.#rows
  }

  get selected(): ReadonlySet<string> {
    return this.#selected
  }

  get receipt(): ConfigImportReceipt | null {
    return this.#receipt
  }

  /** Nothing in it is a command the game can read. */
  get isEmpty(): boolean {
    return !this.#rows.some(
      ({ candidate }) => candidate.command.tokens.length > 0 && !candidate.reasons.includes("malformed")
    )
  }

  get needsConfirmation(): boolean {
    return (
      this.#mode === "everything" ||
      this.#rows.some((row) => this.#selected.has(row.id) && row.candidate.classification === "needsOk")
    )
  }

  setTarget(target: ConfigImportTarget): void {
    this.#checkOpen()
    this.#target = target
    this.#refresh()
  }

  /** Names the new loadout without touching what is selected. */
  renameNewTarget(id: string, displayName: string): void {
    this.#checkOpen()
    if (this.#target.kind !== "newLoadout") {
      throw new ConfigImportSessionError("unavailableSelection")
    }
    this.#target = { kind: "newLoadout", id, displayName }
  }

  setMode(mode: ConfigImportMode): void {
    this.#checkOpen()
    this.#mode = mode
    this.#resetSelection()
  }

  select(id: string, selected: boolean): void {
    const ids = new Set(this.#selected)
    if (selected) {
      ids.add(id)
    } else {
      if (!this.#rows.some((row) => row.id === id && row.canSelect)) {
        throw new ConfigImportSessionError("unavailableSelection")
      }
      ids.delete(id)
    }
    const { mode } = this
    this.replaceSelection(ids)
    if (selected) {
      this.#mode = mode
    }
  }

  replaceSelection(ids: Iterable<string>): void {
    this.#checkOpen()
    const replacement = new Set(ids)
    const available = new Set(this.#rows.filter((row) => row.canSelect).map((row) => row.id))
    if ([...replacement].some((id) => !available.has(id))) {
      throw new ConfigImportSessionError("unavailableSelection")
    }
    this.#mode = "review"
    this.#selected = replacement
  }

  /** The loadout as it would be after the import. */
  preview(): ImportedConfig {
    this.#checkOpen()
    const chosen = this.#rows.filter((row) => this.#selected.has(row.id))
    if (chosen.length === 0) {
      throw new ConfigImportSessionError("emptySelection")
    }
    const baseline = this.#baseline
    if (baseline && baseline.document.dialect !== this.dialect) {
      throw new ConfigImportSessionError("unavailableSelection")
    }

    if (baseline && !sameBytes(baseline.version.config, baseline.document.bytes)) {
      unsafe()
    }

    const parts: Array<Uint8Array> = baseline ? [baseline.version.config] : []
    let size = parts[0]?.length ?? 0
    const starts = chosen.map(
      ({
        candidate: {
          location: { file, span },
        },
      }) => {
        if (size > 0) {
          parts.push(Uint8Array.of(10))
          size++
        }
        const start = size
        parts.push(this.#document(file).bytes.subarray(span.start, span.end), Uint8Array.of(10))
        size += span.end - span.start + 1
        if (size > maxConfigBytes) {
          throw new ConfigImportError("tooLarge")
        }
        return start
      }
    )

    // The loadout's own commands and every chosen one must read the same in the finished text as they do alone.
    const document = new ConfigDocument(concatBytes(...parts), this.dialect)
    const commands = new Map(document.commands.map((command) => [command.span.start, command]))
    for (const command of baseline?.document.commands ?? []) {
      if (command.tokens.length === 0) {
        continue
      }
      const actual = commands.get(command.span.start)
      if (!actual || !sameTokens(command, actual)) {
        unsafe()
      }
    }
    const reviewed = new Map(
      this.#reviewDocument(document).map((candidate) => [candidate.location.span.start, candidate])
    )
    chosen.forEach(({ candidate }, index) => {
      const actual = reviewed.get(starts[index])
      if (
        !actual ||
        !sameTokens(candidate.command, actual.command) ||
        !actual.importable ||
        importLevels.indexOf(actual.classification) > importLevels.indexOf(candidate.classification) ||
        this.#lockedNames(actual, this.#reviewBaseline()).length > 0 ||
        this.#platformNote(actual)
      ) {
        unsafe()
      }
    })

    const metadata =
      baseline?.metadata ??
      newMetadata(this.#target.kind === "newLoadout" ? this.#target.displayName : "", { origin: this.origin })
    const lastImportedValues = new Map(metadata.lastImportedValues)
    for (const { candidate } of chosen) {
      const assignment = this.#assignment(candidate.command, this.#document(candidate.location.file))
      if (assignment) {
        lastImportedValues.set(assignment.name, latin1(assignment.value))
      }
    }
    return { document, metadata: { ...metadata, lastImportedValues } }
  }

  async apply(store: ConfigImportStore): Promise<ConfigImportReceipt> {
    this.#checkOpen()
    if (store.dialect !== this.dialect) {
      throw new ConfigImportSessionError("invalidBundle")
    }
    const { document, metadata } = this.preview()
    this.#applying = true
    try {
      return (this.#receipt = await store.commitReviewed({
        profileId: this.#target.kind === "newLoadout" ? this.#target.id : this.#target.read.profile.id,
        document,
        metadata,
        expected: this.#baseline?.version ?? null,
        summary: "Imported reviewed config",
        operationId: this.#operationId,
      }))
    } finally {
      this.#applying = false
    }
  }

  get #baseline(): ConfigProfileRead | null {
    return this.#target.kind === "existing" ? this.#target.read : null
  }

  #checkOpen(): void {
    if (this.#receipt) {
      throw new ConfigImportSessionError("alreadyApplied")
    }
    if (this.#applying) {
      throw new ConfigImportSessionError("applyInProgress")
    }
  }

  #refresh(): void {
    const prior = this.#reviewBaseline()
    this.#rows = this.review.candidates.map((candidate) => this.#row(candidate, prior))
    this.#resetSelection()
  }

  #resetSelection(): void {
    this.#selected = new Set(
      this.#rows
        .filter((row) => row.canSelect && (this.#mode === "everything" || row.candidate.selectedByDefault))
        .map((row) => row.id)
    )
  }

  #reviewDocument(document: ConfigDocument): ReadonlyArray<ConfigImportCandidate> {
    const path = "composed.cfg"
    return reviewImport(
      { source: { kind: "paste" }, entryPath: path, files: [{ path, document }], unresolved: [] },
      this.#names
    ).candidates
  }

  #reviewBaseline(): ReadonlyArray<ConfigImportCandidate> {
    const baseline = this.#baseline
    return baseline ? this.#reviewDocument(new ConfigDocument(baseline.version.config, this.dialect)) : []
  }

  #assignment(command: ConfigCommand, document: ConfigDocument) {
    return commandAssignment(command, document, this.#names, () => false)
  }

  #row(candidate: ConfigImportCandidate, prior: ReadonlyArray<ConfigImportCandidate>): ConfigImportRow {
    const baseline = this.#baseline
    const {
      command,
      location: { file, span },
      reasons,
    } = candidate
    const document = this.#document(file)
    const secret = reasons.includes("credential")
    const assignment = this.#assignment(command, document)
    const binding = command.kind === "bind" ? commandBinding(command, document) : null

    let title = reasons[0] ? riskSummaries[reasons[0]] : "Config command"
    let group: ConfigImportRow["group"] = "Commands"
    let oldValue: string | null = null
    let previous: ReadonlyArray<ConfigImportCandidate> = []
    if (assignment) {
      title = `Set ${assignment.name}`
      group = "Settings"
      if (baseline) {
        previous = prior.filter(
          (item) => this.#assignment(item.command, baseline.document)?.name === assignment.name
        )
        oldValue = secret ? null : baseline.document.effectiveSetting(assignment.name)
      }
    } else if (binding) {
      const spelling = command.tokens[1].text
      title = `Bind ${spelling}`
      group = "Bindings"
      previous = prior.filter(
        (item) =>
          item.command.kind === "bind" &&
          item.command.tokens.length > 1 &&
          boundKey(item.command) === boundKey(command)
      )
      oldValue = baseline?.document.effectiveBind(spelling) ?? null
    }
    // One password in the old lines hides them all: which of them is in force is not worth a mistake.
    if (previous.some((item) => item.reasons.includes("credential"))) {
      oldValue = null
    }
    const replaced = oldValue === null ? null : (previous.at(-1)?.location.span ?? null)
    const lockedNames = this.#lockedNames(candidate, prior)
    const platformNote = this.#platformNote(candidate)
    const value = assignment?.value ?? binding
    return {
      id: candidate.id,
      candidate,
      title,
      group,
      oldValue,
      lockedNames,
      platformNote,
      newValue: secret || !value ? null : latin1(value),
      sourceLine: secret ? null : latin1(document.bytes.subarray(span.start, span.end)),
      previousLine:
        replaced && baseline ? latin1(baseline.version.config.subarray(replaced.start, replaced.end)) : null,
      canSelect:
        candidate.importable &&
        candidate.classification !== "blocked" &&
        lockedNames.length === 0 &&
        !platformNote &&
        command.tokens.length > 0,
    }
  }

  #platformNote(candidate: ConfigImportCandidate): ConfigPlatformNote | null {
    const windows = this.sourcePlatform === "windows"
    for (const command of allCommands(candidate)) {
      const { tokens, kind } = command
      const name = writesSetting(command) && tokens.length > 1 ? tokens[1].text.toLowerCase() : command.name
      if (displaySettings.has(name)) {
        return "display"
      }
      if (machineSettings.has(name) || name === "r_rendererpreference") {
        return "launcher"
      }
      if (windows && windowsDeviceSettings.has(name)) {
        return "device"
      }
      if (kind === "bind" || (kind === "unbind" && tokens.length > 1)) {
        const key = tokens.length > 1 ? keyNumber(tokens[1].text) : null
        if (key === null || key <= 0) {
          return "key"
        }
        if (windows && key === commandKey) {
          return "commandKey"
        }
      }
    }
    return null
  }

  #lockedNames(
    candidate: ConfigImportCandidate,
    prior: ReadonlyArray<ConfigImportCandidate>
  ): ReadonlyArray<string> {
    const baseline = this.#baseline
    if (!baseline || baseline.metadata.locks.length === 0) {
      return []
    }
    const touched = new Set<string>()
    const keys = new Set<number>()
    let allBinds = false
    for (const command of allCommands(candidate)) {
      const { tokens, kind, name } = command
      touched.add(name)
      if (writesSetting(command) && tokens.length > 1) {
        touched.add(tokens[1].text.toLowerCase())
      }
      allBinds ||= kind === "unbindall"
      const key =
        (kind === "bind" || kind === "unbind") && tokens.length > 1 ? keyNumber(tokens[1].text) : null
      if (key === null) {
        continue
      }
      keys.add(key)
      const old = baseline.document.effectiveBindBytes(tokens[1].text)
      if (old) {
        for (const { name: action, tokens: words } of new ConfigDocument(old, this.dialect).commands) {
          if (words.length > 0) {
            touched.add(action)
          }
        }
      }
    }

    // A locked action also stays as it is when the import would change a variable that its bind runs.
    for (const { command, dependencies, effects } of prior) {
      const key = boundKey(command)
      if (
        key === null ||
        (!keys.has(key) &&
          !dependencies.some(({ kind, name }) => kind === "vstr" && touched.has(name.toLowerCase())))
      ) {
        continue
      }
      keys.add(key)
      for (const effect of effects) {
        if (effect.command.tokens.length > 0) {
          touched.add(effect.command.name)
        }
      }
    }
    for (const name of touched) {
      if (name.startsWith("-")) {
        touched.add(`+${name.slice(1)}`)
      }
    }

    return [...baseline.metadata.locks].sort(compareText).filter((lock) => {
      const name = lock.toLowerCase()
      const key = name.startsWith("bind:") ? keyNumber(name.slice(5)) : null
      if (key !== null) {
        return allBinds || keys.has(key)
      }
      const isAction = name.startsWith("action:")
      const action = isAction ? name.slice(7) : name
      return (
        touched.has(action) || (allBinds && (isAction || this.#names.command(action, this.dialect) !== null))
      )
    })
  }
}
