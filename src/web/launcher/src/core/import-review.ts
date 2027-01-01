import type { ByteSpan, ConfigCommand, ConfigDocument } from "./config-document.ts"

// What an import brought in, and what the safety review says about every line of it.

export type ConfigImportSourceKind =
  | "file"
  | "folder"
  | "paste"
  | "drop"
  | "https"
  | "github"
  | "gist"
  | "localhost"

const importMessages = {
  missingEntry: "The selected config could not be read.",
  tooLarge: "Config text exceeds the game's 65,535-byte buffer limit.",
  nonText: "Choose plain config text, rather than a web page or binary file.",
  invalidUrl: "Use HTTPS, or HTTP on localhost or 127.0.0.1, without URL credentials.",
  outsideRoot: "A dependency or redirect leaves the selected folder or repository.",
  limits: "This import exceeds the bounded dependency review limits.",
  httpStatus: "The config server returned an error.",
} as const
export type ConfigImportFailure = keyof typeof importMessages

export class ConfigImportError extends Error {
  readonly failure: ConfigImportFailure
  readonly status: number | null
  constructor(failure: ConfigImportFailure, status: number | null = null) {
    super(status === null ? importMessages[failure] : `The config server returned HTTP ${status}.`)
    this.failure = failure
    this.status = status
  }
}

export interface ConfigImportSource {
  readonly kind: ConfigImportSourceKind
  /** What the player gave, and where the text really came from. */
  readonly originalUrl?: string
  readonly rootUrl?: string
  readonly fetchedUrl?: string
}

export interface ConfigImportFile {
  readonly path: string
  readonly document: ConfigDocument
}

export interface ConfigImportUnresolved {
  readonly fromFile: string
  readonly requestedName: string
  readonly failure: ConfigImportFailure
  readonly status: number | null
}

export interface ConfigImportBundle {
  readonly source: ConfigImportSource
  readonly entryPath: string
  readonly files: ReadonlyArray<ConfigImportFile>
  readonly unresolved: ReadonlyArray<ConfigImportUnresolved>
}

export type ConfigImportClassification = "safe" | "needsOk" | "blocked"
export const importLevels: ReadonlyArray<ConfigImportClassification> = ["safe", "needsOk", "blocked"]

export const riskSummaries = {
  unknownForwardedCommand: "Unknown command; the game may send it to the server",
  unknownSetting: "Creates a helper variable or a setting we cannot verify",
  inertName: "Has no effect in CoD2",
  credential: "Contains a password, key or login",
  filesystemPath: "Contains a filesystem path",
  protectedSetting: "Protected by the game; cannot be imported as a setting",
  connect: "Joins or leaves a server you did not choose",
  quit: "Closes the game",
  remoteConsole: "Sends an administrator command to a server",
  identity: "Changes your name or player identity",
  chat: "Sends chat or a response to other players",
  fileWrite: "Writes files into the game’s saved data",
  unbindAll: "Clears all your key bindings",
  network: "Changes downloads, redirects or network destinations",
  sideEffect: "Changes the game session or restarts a subsystem",
  unresolvedExec: "Runs another file that was not included or cannot be safely applied",
  unresolvedVariable: "Runs a variable whose text cannot be determined",
  cycle: "Repeats a script dependency; the game has no loop protection",
  limit: "Exceeds the import or game parser limits",
  malformed: "The game cannot read this command reliably",
  negativeWait: "Can stall the game command buffer",
  script: "Stores or runs a command chain",
  keyRelease: "Extra commands also run when you release the key",
} as const
export type ConfigImportRisk = keyof typeof riskSummaries

export interface ConfigImportLocation {
  readonly file: string
  /** The bind or variable whose stored text holds the command, outermost first. */
  readonly context: ReadonlyArray<string>
  readonly span: ByteSpan
}

export interface ConfigImportDependency {
  readonly kind: "exec" | "vstr"
  readonly name: string
  readonly resolved: boolean
  readonly locations: ReadonlyArray<ConfigImportLocation>
}

export interface ConfigImportEffect {
  readonly location: ConfigImportLocation
  readonly command: ConfigCommand
  readonly classification: ConfigImportClassification
  readonly reasons: ReadonlyArray<ConfigImportRisk>
  /** The command as text, or a placeholder when it holds a password, key or login. */
  readonly details: string
}

export interface ConfigImportCandidate extends ConfigImportEffect {
  readonly id: string
  readonly importable: boolean
  readonly selectedByDefault: boolean
  readonly effects: ReadonlyArray<ConfigImportEffect>
  readonly dependencies: ReadonlyArray<ConfigImportDependency>
}

export interface ConfigImportReview {
  readonly bundle: ConfigImportBundle
  readonly candidates: ReadonlyArray<ConfigImportCandidate>
}
