import type { ConfigCatalog } from "../core/config-catalog.ts"
import { keyNumber } from "../core/config-document.ts"
import { catalogNames, commandAssignment } from "../core/config-script.ts"
import { displaySetting, settingSpec } from "../core/config-values.ts"
import type { ConfigSettingSpec } from "../core/config-values.ts"
import { ConfigDirectoryError } from "../core/directory.ts"
import { ConfigImportError } from "../core/import-review.ts"
import type { ConfigImportRisk } from "../core/import-review.ts"
import { ConfigImportSessionError, platformNotes } from "../core/import-session.ts"
import type { ConfigImportRow, ConfigImportSession } from "../core/import-session.ts"
import { ConfigProfileError } from "../core/profile.ts"
import { keyName } from "./configs-binds.ts"
import { wordsOf } from "./storage-words.ts"

// How the lines of an import read on screen. What a line may do and whether it can be taken is decided in core.

export type ReviewSection =
  | { readonly kind: "change"; readonly group: string }
  | { readonly kind: "needsOk" | "protected" | "device" | "never" }

export interface ReviewItem {
  readonly id: string
  readonly section: ReviewSection
  readonly title: string
  readonly detail: string | null
  /** The line itself. A password, key or login in it is already hidden. */
  readonly exact: string
  /** The loadout's own line for the same setting or key. */
  readonly previous: string | null
  readonly kind: "setting" | "bind" | "other"
  /** The setting it writes, by console name. */
  readonly setting: string | null
  readonly selectable: boolean
  readonly selected: boolean
  readonly risky: boolean
  readonly inert: boolean
  /** The loadout has this value already. */
  readonly unchanged: boolean
  readonly risks: ReadonlyArray<string>
}

const riskWords: Readonly<Record<ConfigImportRisk, string>> = {
  connect: "Joins a server you didn’t choose",
  quit: "Closes the game",
  remoteConsole: "Sends an administrator command to a server",
  identity: "Changes your name in game",
  chat: "Sends chat to other players",
  fileWrite: "Writes files into the game’s folder",
  unbindAll: "Clears all your key bindings first",
  network: "Changes what the game downloads or where it connects",
  sideEffect: "Changes the game session or restarts part of the game",
  unresolvedExec: "Runs another file that wasn’t included",
  unresolvedVariable: "Runs commands that can’t be known in advance",
  cycle: "Repeats itself, which can freeze the game",
  limit: "Too long for the game, or for this review, to read safely",
  malformed: "The game can’t read this line reliably",
  negativeWait: "Can stall the game",
  script: "Stores or runs a chain of commands",
  keyRelease: "Also runs commands when you release the key",
  credential: "Contains a password, key or login",
  filesystemPath: "Points at a file or folder on a computer",
  protectedSetting: "The game protects this setting, so a config can’t change it",
  inertName: "Has no effect in CoD2",
  unknownSetting: "Creates a helper setting the game doesn’t have",
  unknownForwardedCommand: "An unknown command the game may send to the server",
}

const bindsGroup = "Key bindings"
const othersGroup = "Other commands"
const groupTitle = (catalog: ConfigCatalog, id: string): string =>
  catalog.data.groups.find((group) => group.id === id)?.title ?? id
/** The groups of an import in the order of the settings pages, then the keys and the rest. */
export const reviewGroups = (catalog: ConfigCatalog): Array<string> => [
  ...catalog.data.groups.map(({ title }) => title),
  bindsGroup,
  othersGroup,
]

const sentence = (parts: ReadonlyArray<string | null>): string | null =>
  parts.filter((part) => part !== null).join(". ") || null

/** What a key runs, in words: the name of one action, or that it is a chain. */
function actionWords(text: string | null, catalog: ConfigCatalog): string | null {
  if (text === null) {
    return null
  }
  const command = text.trim()
  if (command === "") {
    return "Nothing"
  }
  const known = /[; ]/.test(command) ? null : catalog.command(command)
  return known ? (known.menuLabel ?? known.title) : "A chain of commands"
}

export function reviewItems(
  session: ConfigImportSession,
  catalog: ConfigCatalog,
  mac: boolean
): Array<ReviewItem> {
  const names = catalogNames(catalog)
  const documents = new Map(session.review.bundle.files.map((file) => [file.path, file.document]))
  const describe = ({ candidate, oldValue, newValue }: ConfigImportRow) => {
    const { command, reasons, location } = candidate
    const secret = reasons.includes("credential") ? "Hidden, because it holds a password or key" : null
    const [first] = reasons
    const other = {
      kind: "other",
      title: first ? riskWords[first] : "A config command",
      detail: null,
      group: othersGroup,
      setting: null,
      before: null,
      after: null,
      previous: null,
    } as const
    const document = documents.get(location.file)
    const assignment = document ? commandAssignment(command, document, names, () => false) : null
    if (assignment) {
      const setting = catalog.setting(assignment.name)
      const spec = setting && settingSpec(setting, session.dialect)
      const show = (value: string | null): string | null =>
        value === null || !spec ? value : displaySetting(spec, value)
      const [before, after] = [show(oldValue), show(newValue)]
      return {
        kind: "setting",
        setting: assignment.name,
        before,
        after,
        title: setting
          ? setting.title
          : reasons.includes("inertName")
            ? "A setting from another game"
            : "A helper setting the config creates",
        group: setting ? groupTitle(catalog, setting.group) : othersGroup,
        detail:
          secret ??
          (after === null
            ? null
            : before === null
              ? `Set to ${after}`
              : before === after
                ? `Already ${after}`
                : `${before} → ${after}`),
        previous: secret || oldValue === null ? null : `${assignment.name} "${oldValue}"`,
      } as const
    }
    const spelling = command.kind === "bind" ? command.tokens[1]?.text : undefined
    if (spelling === undefined) {
      return other
    }
    const number = keyNumber(spelling)
    const key = number === null ? spelling : keyName(number, mac)
    const before = actionWords(oldValue, catalog)
    return {
      kind: "bind",
      setting: null,
      before,
      after: actionWords(newValue, catalog),
      group: bindsGroup,
      title: secret ? `${key} key` : `${key}: ${actionWords(newValue, catalog) ?? "A chain of commands"}`,
      detail:
        secret ??
        (session.target.kind === "newLoadout"
          ? null
          : before === null
            ? "Not bound before"
            : `Was ${before}`),
      previous: secret || oldValue === null ? null : `bind ${spelling} "${oldValue}"`,
    } as const
  }

  return session.rows.flatMap((row): Array<ReviewItem> => {
    const { candidate, lockedNames, platformNote, canSelect, oldValue, newValue } = row
    if (candidate.command.tokens.length === 0) {
      return []
    }
    const said = describe(row)
    const risks = candidate.reasons.map((reason) => riskWords[reason])
    const consequences = risks.filter((text) => text !== said.title)
    const needsOk = candidate.classification === "needsOk"
    let { title, detail }: { title: string; detail: string | null } = said
    let section: ReviewSection = { kind: "change", group: said.group }
    if (lockedNames.length > 0) {
      section = { kind: "protected" }
      if (said.kind === "setting" && said.before !== null) {
        title = `${title} stays ${said.before}`
        detail =
          said.after === null
            ? "Locked by you"
            : `They use ${said.after}. Unlock it in Settings if you want theirs`
      } else {
        title = `${said.kind === "bind" ? title.split(":")[0] : title} stays as it is`
        detail = "Locked by you, so this import leaves it alone"
      }
    } else if (platformNote) {
      section = { kind: "device" }
      detail = platformNotes[platformNote].replace(/\.$/, "")
    } else if (!canSelect) {
      section = { kind: "never" }
      detail = sentence([detail, ...consequences])
    } else if (needsOk) {
      section = { kind: "needsOk" }
      detail = sentence([detail, ...consequences])
    }
    return [
      {
        id: row.id,
        section,
        title,
        detail: detail === null ? null : `${detail}.`,
        exact: candidate.details,
        previous: said.previous,
        kind: said.kind,
        setting: said.setting,
        selectable: canSelect,
        selected: session.selected.has(row.id),
        risky: needsOk,
        inert: candidate.reasons.includes("inertName"),
        risks,
        unchanged:
          oldValue !== null &&
          newValue !== null &&
          said.before === said.after &&
          (said.kind === "setting" || oldValue === newValue),
      },
    ]
  })
}

const plural = (count: number, one: string, many: string): string => `${count} ${count === 1 ? one : many}`
const inSection = (items: ReadonlyArray<ReviewItem>, kind: ReviewSection["kind"]): Array<ReviewItem> =>
  items.filter(({ section }) => section.kind === kind)

/** "10 changes, grouped by what they do. 1 setting is locked, so it stays yours." */
export function reviewSummary(items: ReadonlyArray<ReviewItem>): string {
  const lines = [...inSection(items, "change"), ...inSection(items, "needsOk")]
  const same = lines.filter(({ unchanged }) => unchanged).length
  const kept = inSection(items, "protected").length
  const never = inSection(items, "never").length
  return [
    `${plural(lines.length - same, "change", "changes")}, grouped by what they do.`,
    same > 0 ? `${plural(same, "line matches", "lines match")} what you have already.` : "",
    kept > 0
      ? kept === 1
        ? "1 setting is locked, so it stays yours."
        : `${kept} settings are locked, so they stay yours.`
      : "",
    never > 0 ? `${plural(never, "line is", "lines are")} never imported.` : "",
  ]
    .filter(Boolean)
    .join(" ")
}

const takenRisks = (items: ReadonlyArray<ReviewItem>): Array<ReviewItem> =>
  items.filter(({ selected, risky }) => selected && risky)

/** What the ticked lines that need an OK would do, each once. */
export function consequencesOf(items: ReadonlyArray<ReviewItem>): Array<string> {
  return [
    ...new Set(
      takenRisks(items).flatMap(({ title, inert, risks }) => {
        const others = risks.filter((text) => text !== riskWords.inertName)
        return others.length > 0 ? others : inert ? [`${title} has no effect in CoD2`] : [title]
      })
    ),
  ]
}

export function applyWords(items: ReadonlyArray<ReviewItem>, everything: boolean): string {
  const count = items.filter(({ selected }) => selected).length
  const risky = takenRisks(items).length
  const including = risky > 0 ? `, Including ${risky} Risky` : ""
  if (count === 0) {
    return "Apply Nothing"
  }
  return everything
    ? `Import All ${count}${including}`
    : `Apply ${plural(count, "Change", "Changes")}${including}`
}

/** The question before lines that need an OK go in, or null when nothing has to be asked. */
export function confirmWords(
  items: ReadonlyArray<ReviewItem>,
  everything: boolean,
  into: { readonly name: string; readonly isNew: boolean }
): { title: string; body: string } | null {
  const count = items.filter(({ selected }) => selected).length
  const risky = takenRisks(items).length
  if (!everything && risky === 0) {
    return null
  }
  return {
    title: `Import ${plural(count, "change", "changes")}${risky > 0 ? `, including ${risky} that need${risky === 1 ? "s" : ""} your OK` : ""}?`,
    body: [
      ...consequencesOf(items),
      into.isNew
        ? `They go into a new loadout, ${into.name}`
        : `This changes ${into.name}. History keeps the version from before`,
    ]
      .map((text) => `${text}.`)
      .join(" "),
  }
}

/** What went wrong with an import, for the player. */
export function importProblem(error: unknown): string {
  if (error instanceof ConfigProfileError) {
    if (error.failure === "gameRunning") {
      return "Configs are read-only while Call of Duty 2 is running. Close the game, then import."
    }
    if (error.failure === "conflict") {
      return "This loadout changed while you were reviewing. Close the review and start the import again."
    }
  }
  if (error instanceof ConfigImportSessionError) {
    if (error.failure === "emptySelection") {
      return "Tick at least one change to import."
    }
    if (error.failure === "unsafeComposition") {
      return "These lines can’t be combined safely with this loadout. Leave out the ones that run commands, or import into a new loadout."
    }
    if (error.failure === "alreadyApplied") {
      return "This import is already done."
    }
  }
  if (error instanceof ConfigImportError) {
    if (error.failure === "nonText") {
      return "That isn’t config text. Choose a .cfg file or plain text, not a web page or a binary file."
    }
    if (error.failure === "tooLarge") {
      return "This config is longer than the 65,535 characters the game reads."
    }
    if (error.failure === "httpStatus") {
      return `The server answered with error ${error.status}. Check the link and try again.`
    }
    if (error.failure === "missingEntry") {
      return "The file couldn’t be read. Choose it again."
    }
  }
  if (
    error instanceof ConfigDirectoryError &&
    (error.failure === "profileMismatch" || error.failure === "identityMismatch")
  ) {
    return "The downloaded setup doesn’t match its signed catalogue entry, so it wasn’t opened."
  }
  if (isSilence(error)) {
    return isOffline()
      ? "You’re offline. Connect to the internet and try again."
      : "The server didn’t answer. Try again in a moment."
  }
  return wordsOf(error, "This config can’t be read.")
}

/** No answer that the page may read: no connection, or a server that keeps other web pages out. A browser doesn't say which. */
export const isSilence = (error: unknown): boolean =>
  error instanceof TypeError || (error instanceof DOMException && error.name === "TimeoutError")

export const isOffline = (): boolean => navigator.onLine === false

// What a setup changes for the player

export interface SetupChange {
  readonly id: string
  readonly title: string
  readonly detail: string
  readonly kept: boolean
}

export interface SetupSummary {
  /** The loadout it is compared with: the one the next game uses. */
  readonly comparedWith: string | null
  readonly changes: ReadonlyArray<SetupChange>
  readonly more: number
  readonly settings: number
  readonly keys: number
  readonly needsOk: number
  readonly never: number
  /** Their values by console name, for Compare. */
  readonly values: ReadonlyMap<string, string>
}

const shownChanges = 6

/** Reads a session whose target is the player's own loadout. Nothing is written. */
export function setupSummary(
  session: ConfigImportSession,
  catalog: ConfigCatalog,
  mac: boolean
): SetupSummary {
  const items = new Map(reviewItems(session, catalog, mac).map((item) => [item.id, item]))
  const read = session.target.kind === "existing" ? session.target.read : null
  const values = new Map<string, string>()
  const lines = new Map<string, { item: ReviewItem; spec: ConfigSettingSpec; row: ConfigImportRow }>()
  for (const row of session.rows) {
    const item = items.get(row.id)
    const kept = row.lockedNames.length > 0
    if (
      !item?.setting ||
      row.newValue === null ||
      !(kept || (row.canSelect && row.candidate.selectedByDefault))
    ) {
      continue
    }
    const name = item.setting.toLowerCase()
    values.set(name, row.newValue)
    const setting = catalog.setting(name)
    const spec = setting && settingSpec(setting, session.dialect)
    // The last line of a setting wins, so it is told once.
    lines.delete(name)
    if (spec) {
      lines.set(name, { item, spec, row })
    }
  }
  const all = [...lines.values()].flatMap(({ item, spec, row }): Array<SetupChange & { guided: boolean }> => {
    const theirs = displaySetting(spec, row.newValue)
    const mine =
      read && displaySetting(spec, read.document.effectiveSetting(spec.setting.name) ?? spec.defaultText)
    const { title, guided } = spec.setting
    if (mine === theirs) {
      return []
    }
    return row.lockedNames.length > 0
      ? [
          {
            id: item.id,
            guided,
            kept: true,
            title: `${title} stays ${mine ?? "as it is"}`,
            detail: `They use ${theirs}, but you locked yours, so it won’t change.`,
          },
        ]
      : [
          {
            id: item.id,
            guided,
            kept: false,
            title: `${title}: ${theirs}`,
            detail: mine === null ? "Set to their value." : `Yours is ${mine}.`,
          },
        ]
  })
  const kept = all.filter((change) => change.kept)
  const open = all.filter((change) => !change.kept)
  const ordered = [...open.filter(({ guided }) => guided), ...open.filter(({ guided }) => !guided)]
  const room = Math.max(0, shownChanges - kept.length)
  const selectable = [...items.values()].filter((item) => item.selectable)
  const keys = selectable.filter((item) => item.kind === "bind" && item.section.kind !== "needsOk").length
  const binds: SetupChange =
    keys === 0
      ? {
          id: "binds",
          title: "Your binds stay yours",
          detail: "This setup doesn’t include any keys.",
          kept: true,
        }
      : {
          id: "binds",
          title: plural(keys, "key binding changes", "key bindings change"),
          detail: "You choose which ones to keep when you review the setup.",
          kept: false,
        }
  const listed = [...items.values()]
  return {
    comparedWith: read?.metadata.displayName ?? null,
    changes: [...ordered.slice(0, room), ...kept, binds],
    more: Math.max(0, ordered.length - room),
    settings: selectable.filter((item) => item.kind === "setting").length,
    keys,
    needsOk: inSection(listed, "needsOk").length,
    never: inSection(listed, "never").length + inSection(listed, "device").length,
    values,
  }
}
