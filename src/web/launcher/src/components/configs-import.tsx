import { Checkbox } from "@base-ui/react/checkbox"
import { Radio } from "@base-ui/react/radio"
import { RadioGroup } from "@base-ui/react/radio-group"
import { cn } from "cn"
import {
  CheckIcon,
  ChevronDownIcon,
  ClipboardIcon,
  DownloadIcon,
  ExternalLinkIcon,
  FileTextIcon,
  FolderIcon,
  HistoryIcon,
  LinkIcon,
  LoaderCircleIcon,
  LockIcon,
  MonitorIcon,
  ShieldCheckIcon,
  SlashIcon,
  TriangleAlertIcon,
  UserIcon,
  UsersIcon,
} from "lucide-react"
import type { LucideIcon } from "lucide-react"
import { useEffect, useEffectEvent, useRef, useState } from "react"
import type * as React from "react"

import { PopUp, Segments } from "@/components/configs-parts"
import { useConfirm } from "@/components/confirm"
import {
  capsuleInput,
  checkLook,
  dialogPanel,
  dialogTitle,
  sheetHead,
  sheetPanel,
  sheetSymbol,
} from "@/components/controls"
import { FolderWord } from "@/components/folder-word"
import { Banner, Empty, Group, Status } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { Badge } from "@/components/ui/badge"
import { Button, buttonVariants } from "@/components/ui/button"
import { Dialog, DialogContent, DialogDescription, DialogTitle } from "@/components/ui/dialog"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuGroup,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuSeparator,
  DropdownMenuShortcut,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import type { ConfigCatalog } from "@/core/config-catalog"
import type { Configs } from "@/lib/configs"
import { findProfiles, handleFolder, listedFolder } from "@/lib/configs-folder"
import type { FolderLook, FoundProfile } from "@/lib/configs-folder"
import type { Importer, ImportFrom, ImportReview, LinkStep } from "@/lib/configs-import"
import { applyWords, confirmWords, consequencesOf, reviewGroups, reviewSummary } from "@/lib/configs-review"
import type { ReviewItem } from "@/lib/configs-review"
import { sendToLibrary } from "@/lib/library-door"
import { keyIsTaken } from "@/lib/shortcuts"
import { useStore } from "@/lib/use-store"

/* Bringing in a config: the menu with the places it can come from, the two questions some of them need, a drop on the
   page, and the review that everything ends in. Text from outside is only ever drawn as text. */

const accepted = ".cfg,.bak,.txt,text/plain"

/** What the Add a Config menus can start. `chooseFile` opens the browser's own file window. */
export interface AddActions {
  readonly chooseFile: () => void
  readonly paste: () => void
}

/** The file field and the clipboard behind every Add a Config, once for the page. */
export function useAdd(
  configs: Configs,
  importer: Importer
): { actions: AddActions; field: React.ReactNode } {
  const picker = useRef<HTMLInputElement>(null)
  const paste = async () => {
    let text: string
    try {
      text = await navigator.clipboard.readText()
    } catch {
      return configs.tell(
        "Your browser didn’t let the page read the clipboard. Press ⌘V or Ctrl+V on this page instead."
      )
    }
    if (text.trim() === "") {
      configs.tell("The clipboard has no text. Copy a config first.")
    } else {
      void importer.text(text)
    }
  }
  const actions = { chooseFile: () => picker.current?.click(), paste: () => void paste() }
  const press = useEffectEvent((event: KeyboardEvent) => {
    if (
      event.key.toLowerCase() !== "o" ||
      event.metaKey ||
      event.ctrlKey ||
      event.altKey ||
      event.shiftKey ||
      event.repeat ||
      keyIsTaken(event.target, document)
    ) {
      return
    }
    if (!configs.state.running) {
      actions.chooseFile()
    }
  })
  useEffect(() => {
    const listen = (event: KeyboardEvent) => press(event)
    addEventListener("keydown", listen)
    return () => removeEventListener("keydown", listen)
  }, [])
  const field = (
    <input
      ref={picker}
      type="file"
      accept={accepted}
      aria-label="Config file to add"
      tabIndex={-1}
      className="sr-only"
      onChange={(event) => {
        const file = event.target.files?.[0]
        event.target.value = ""
        if (file) {
          void importer.file(file)
        }
      }}
    />
  )
  return { actions, field }
}

export function AddMenu({
  importer,
  actions,
  trigger,
}: {
  importer: Importer
  actions: AddActions
  trigger: React.ReactElement
}) {
  return (
    <DropdownMenu>
      <DropdownMenuTrigger render={trigger} />
      <DropdownMenuContent className="w-75">
        <DropdownMenuGroup>
          <DropdownMenuLabel>Bring in a config</DropdownMenuLabel>
          <DropdownMenuItem onClick={actions.chooseFile}>
            From a File…<DropdownMenuShortcut>O</DropdownMenuShortcut>
          </DropdownMenuItem>
          <DropdownMenuItem onClick={() => importer.askLink()}>From a Link or GitHub…</DropdownMenuItem>
          <DropdownMenuItem onClick={() => importer.askFolder()}>From Your Windows Install…</DropdownMenuItem>
          <DropdownMenuSeparator />
          <DropdownMenuItem onClick={actions.paste}>Paste Config</DropdownMenuItem>
        </DropdownMenuGroup>
        <p className="m-0 px-2.5 pbs-2 pbe-1 text-caption leading-help text-pretty text-tertiary">
          Everything you add is reviewed first. Nothing changes until you choose Import.
        </p>
      </DropdownMenuContent>
    </DropdownMenu>
  )
}

export function AddButton({
  importer,
  actions,
  disabled,
}: {
  importer: Importer
  actions: AddActions
  disabled: boolean
}) {
  return (
    <AddMenu
      importer={importer}
      actions={actions}
      trigger={
        <Button size="md" disabled={disabled}>
          Add a Config
          <ChevronDownIcon aria-hidden className="size-3" />
        </Button>
      }
    />
  )
}

/** Takes a config that is dropped anywhere on the page or pasted into it, and says so while it is held over it. */
export function DropArea({ importer, disabled }: { importer: Importer; disabled: boolean }) {
  const [over, setOver] = useState(false)
  const busy = useStore(importer).step !== null || disabled
  // Something picked up on the page itself, such as a link, is not an import.
  const own = useRef(false)
  // A place on the page that takes the event itself has already answered it.
  const paste = useEffectEvent((event: ClipboardEvent) => {
    const text = event.clipboardData?.getData("text/plain") ?? ""
    if (event.defaultPrevented || busy || text.trim() === "" || keyIsTaken(event.target, document)) {
      return
    }
    event.preventDefault()
    void importer.text(text)
  })
  const drop = useEffectEvent((event: DragEvent) => {
    if (own.current || event.defaultPrevented) {
      return
    }
    event.preventDefault()
    setOver(false)
    if (busy) {
      return
    }
    const files = [...(event.dataTransfer?.files ?? [])]
    if (sendToLibrary(files)) {
      return
    }
    const file = files[0]
    const text = event.dataTransfer?.getData("text/plain") ?? ""
    if (file) {
      void importer.file(file)
    } else if (text.trim() !== "") {
      void importer.text(text, "drop")
    }
  })
  const hold = useEffectEvent((event: DragEvent) => {
    const { dataTransfer } = event
    if (
      own.current ||
      event.defaultPrevented ||
      !dataTransfer ||
      ![...dataTransfer.types].some((type) => type === "Files" || type === "text/plain")
    ) {
      return
    }
    event.preventDefault()
    dataTransfer.dropEffect = busy ? "none" : "copy"
    if (!busy) {
      setOver(true)
    }
  })
  useEffect(() => {
    const pasted = (event: ClipboardEvent) => paste(event)
    const held = (event: DragEvent) => hold(event)
    const dropped = (event: DragEvent) => drop(event)
    const left = (event: DragEvent) => {
      if (event.relatedTarget === null) {
        setOver(false)
      }
    }
    const began = () => {
      own.current = true
    }
    const ended = () => {
      own.current = false
    }
    addEventListener("dragstart", began)
    addEventListener("dragend", ended)
    addEventListener("paste", pasted)
    addEventListener("dragover", held)
    addEventListener("drop", dropped)
    addEventListener("dragleave", left)
    return () => {
      removeEventListener("dragstart", began)
      removeEventListener("dragend", ended)
      removeEventListener("paste", pasted)
      removeEventListener("dragover", held)
      removeEventListener("drop", dropped)
      removeEventListener("dragleave", left)
    }
  }, [])
  if (!over) {
    return null
  }
  return (
    <div className="pointer-events-none fixed inset-0 z-55 flex items-center justify-center bg-scrim p-6">
      <div
        role="status"
        className="flex w-155 max-w-full flex-col items-center gap-3 rounded-window border-2 border-dashed border-selection-stroke bg-card px-10 py-13.5 text-center"
      >
        <DownloadIcon aria-hidden strokeWidth={1.2} className="size-11 text-brand" />
        <span className="stencil text-page tracking-stencil text-heading">Drop to review</span>
        <p className="t-sub m-0 max-w-105">
          A config opens in the review first. Nothing changes until you choose Import. A recording goes to
          your Library. Files are read in this browser only.
        </p>
      </div>
    </div>
  )
}

export function ImportSheets({
  importer,
  configs,
  catalog,
  actions,
  onDone,
}: {
  importer: Importer
  configs: Configs
  catalog: ConfigCatalog
  actions: AddActions
  onDone: (id: string) => void
}) {
  const { step, link, review } = useStore(importer)
  if (step === "link") {
    return <LinkSheet importer={importer} link={link} chooseFile={actions.chooseFile} />
  }
  if (step === "folder") {
    return <FolderSheet importer={importer} />
  }
  return step === "review" && review ? (
    <ReviewSheet importer={importer} configs={configs} catalog={catalog} review={review} onDone={onDone} />
  ) : null
}

function LinkSheet({
  importer,
  link: { text, phase, problem },
  chooseFile,
}: {
  importer: Importer
  link: LinkStep
  chooseFile: () => void
}) {
  const empty = text.trim() === ""
  const reading = phase === "reading"
  const shut = problem?.kind === "shut"
  return (
    <Sheet
      open
      onClose={() => importer.close()}
      icon={<LinkIcon aria-hidden />}
      title="Add a config from a link"
      text="CoD2 Unbound reads the link as plain text and shows you every line before anything changes."
      footer={
        <>
          {shut && (
            <a
              href={text.trim()}
              target="_blank"
              rel="noopener noreferrer"
              className={buttonVariants({ size: "md", className: "me-auto shadow-none" })}
            >
              Open in a New Tab
              <ExternalLinkIcon aria-hidden />
            </a>
          )}
          {empty && <span className="t-help me-auto">Paste or type a link to review it.</span>}
          <SheetButton onClick={() => importer.close()}>Cancel</SheetButton>
          {shut ? (
            <SheetButton
              variant="prominent"
              onClick={() => {
                importer.close()
                chooseFile()
              }}
            >
              Choose the File…
            </SheetButton>
          ) : (
            <SheetButton
              variant="prominent"
              disabled={empty || reading || problem?.kind === "refused"}
              onClick={() => void importer.openLink()}
            >
              {reading ? "Reading…" : "Review"}
            </SheetButton>
          )}
        </>
      }
    >
      <form
        className="flex flex-col gap-2"
        onSubmit={(event) => {
          event.preventDefault()
          void importer.openLink()
        }}
      >
        <input
          autoFocus
          type="text"
          inputMode="url"
          autoComplete="off"
          spellCheck={false}
          className={cn(
            "border border-input outline-none focus-visible:border-ring",
            capsuleInput,
            problem && "border-negative"
          )}
          aria-label="Config link"
          aria-invalid={problem !== null || undefined}
          aria-describedby={problem ? "config-link-problem" : undefined}
          placeholder="https://"
          disabled={reading}
          value={text}
          onChange={(event) => importer.typeLink(event.target.value)}
        />
        {problem && (
          <span
            id="config-link-problem"
            role="status"
            className="flex items-start gap-1.5 ps-2 text-xs font-semibold text-negative"
          >
            <TriangleAlertIcon aria-hidden className="size-3.75 shrink-0" />
            <span className="wrap-anywhere">{problem.text}</span>
          </span>
        )}
        {shut && (
          <span className="t-help ps-7.25">
            Open the link in a new tab, save the file, then choose it here.
          </span>
        )}
      </form>
      {!shut && (
        <ul className="t-help m-0 flex list-none flex-col gap-1.5 ps-2">
          {[
            "A file on the web, starting with https://",
            "A GitHub file or gist, from github.com or gist.github.com",
          ].map((hint) => (
            <li key={hint} className="flex items-center gap-2">
              <CheckIcon aria-hidden className="size-3.25" />
              {hint}
            </li>
          ))}
        </ul>
      )}
    </Sheet>
  )
}

const canPickFolder = (): boolean => "showDirectoryPicker" in window
const count = (number: number, one: string, many: string): string => `${number} ${number === 1 ? one : many}`

function FolderSheet({ importer }: { importer: Importer }) {
  const field = useRef<HTMLInputElement>(null)
  const [look, setLook] = useState<FolderLook | null>(null)
  const [state, setState] = useState<"asking" | "looking" | "failed">("asking")
  const [chosen, setChosen] = useState<string | null>(null)
  const profile = look?.profiles.find(({ id }) => id === chosen) ?? null

  const search = async (folder: Parameters<typeof findProfiles>[0] | null) => {
    if (!folder) {
      return
    }
    setState("looking")
    try {
      const found = await findProfiles(folder)
      setLook(found)
      setChosen(found.profiles[0]?.id ?? null)
      setState("asking")
    } catch {
      setLook(null)
      setState("failed")
    }
  }
  const choose = async () => {
    if (!canPickFolder()) {
      return field.current?.click()
    }
    try {
      await search(handleFolder(await Cod2Fs.pickDirectory()))
    } catch (error) {
      // Closing the browser's window without a folder is not a failure.
      if (!(error instanceof DOMException && error.name === "AbortError")) {
        setState("failed")
      }
    }
  }
  const review = () => {
    if (profile) {
      void importer.profile(profile.name, profile.file, profile.read)
    }
  }
  return (
    <Sheet
      open
      onClose={() => importer.close()}
      className="w-140"
      icon={<FolderIcon aria-hidden />}
      title="Bring in your Windows setup"
      text="Choose the folder of your Call of Duty 2 install, its players folder, or one profile. A web page can’t look for it by itself. Each profile you import becomes a new loadout, and your own files are never changed."
      footer={
        <>
          <SheetButton
            className="me-auto"
            autoFocus={!look}
            disabled={state === "looking"}
            onClick={() => void choose()}
          >
            Choose Folder…
          </SheetButton>
          <SheetButton onClick={() => importer.close()}>Cancel</SheetButton>
          <SheetButton variant="prominent" disabled={!profile || state === "looking"} onClick={review}>
            Review
          </SheetButton>
        </>
      }
    >
      <input
        ref={field}
        type="file"
        {...{ webkitdirectory: "" }}
        aria-label="Folder with your profiles"
        tabIndex={-1}
        className="sr-only"
        onChange={(event) => {
          const folder = listedFolder(event.target.files ?? [])
          event.target.value = ""
          void search(folder)
        }}
      />
      {!look && state !== "looking" && <FolderWord className="ps-1.5" />}
      {state === "looking" && <Reading>Looking for profiles…</Reading>}
      {state === "failed" && (
        <Banner role="alert" tone="bad" icon={<TriangleAlertIcon aria-hidden />}>
          That folder couldn’t be read. Choose it again, or another one.
        </Banner>
      )}
      {state === "asking" &&
        look &&
        (look.profiles.length > 0 ? (
          <>
            <RadioGroup
              aria-label="Profiles"
              value={chosen}
              onValueChange={(value) => setChosen(value)}
              className="min-h-0 overflow-y-auto"
            >
              <Group inGlass>
                {look.profiles.map((item) => (
                  <ProfileRow key={item.id} profile={item} chosen={item.id === chosen} />
                ))}
              </Group>
            </RadioGroup>
            <span className="t-help ps-1.5 wrap-anywhere">
              Looked in: {look.folder}.
              {look.cut &&
                " The folder is very full, so the search ended early. Choose the profile’s own folder to look there."}
            </span>
          </>
        ) : (
          <Empty title="No profiles found" className="px-5 py-6.5">
            <p className="t-sub m-0 wrap-anywhere">
              There is no player profile in the folder “{look.folder}”. Choose the folder that holds your Call
              of Duty 2 install, its players folder, or one profile.
            </p>
          </Empty>
        ))}
    </Sheet>
  )
}

function ProfileRow({
  profile: { id, name, file, inUse, backup, saved, settings, binds },
  chosen,
}: {
  profile: FoundProfile
  chosen: boolean
}) {
  const day = saved.toLocaleDateString("en-GB", { day: "numeric", month: "short", year: "numeric" })
  const Icon = backup ? HistoryIcon : UserIcon
  return (
    <Radio.Root
      value={id}
      render={<button type="button" />}
      nativeButton
      className={cn(
        "flex min-h-12 w-full cursor-pointer items-center gap-3.5 border-0 bg-transparent px-4 py-2 text-start text-foreground outline-none hover:bg-hover focus-visible:outline-3 focus-visible:-outline-offset-3 focus-visible:outline-ring/75 focus-visible:outline-solid",
        chosen && "bg-selection hover:bg-selection"
      )}
    >
      <Icon aria-hidden className="size-4.25 shrink-0 text-muted-foreground" />
      <span className="flex min-w-0 flex-1 flex-col gap-0.75">
        <span className="truncate text-sm font-semibold">{backup ? `${name}, backup of ${day}` : name}</span>
        <span className={cn("t-help truncate", inUse && !backup && "text-positive")}>
          {backup
            ? `Backup copy · ${file}`
            : inUse
              ? "In use on Windows"
              : `${count(settings, "setting", "settings")} and ${count(binds, "key binding", "key bindings")}`}
        </span>
      </span>
      {chosen && <CheckIcon aria-hidden className="size-4 shrink-0 text-brand" />}
    </Radio.Root>
  )
}

const Reading = ({ children }: { children: React.ReactNode }) => (
  <p role="status" className="t-sub m-0 flex items-center justify-center gap-2.5 py-10">
    <LoaderCircleIcon aria-hidden className="size-4 animate-spin" />
    {children}
  </p>
)

// The review

const fromIcons: Readonly<Record<ImportFrom["kind"], LucideIcon>> = {
  file: FileTextIcon,
  text: ClipboardIcon,
  link: LinkIcon,
  folder: FolderIcon,
  checker: ShieldCheckIcon,
  setup: UsersIcon,
}
const newLoadout = "new"

function reviewTitle({ from, name }: ImportReview): string {
  return from.kind === "setup"
    ? `Review ${name}’s setup`
    : from.kind === "folder"
      ? `Review ${name} from Windows`
      : "Review this config"
}

function Chip({ icon: Icon, children }: { icon: LucideIcon; children: React.ReactNode }) {
  return (
    <span className="inline-flex h-6.5 shrink-0 items-center gap-2 rounded-capsule border border-button-stroke bg-button px-3 text-xs font-medium text-chip-text">
      <Icon aria-hidden className="size-3.5 text-chip-icon" />
      {children}
    </span>
  )
}

/** The review itself. It needs no more of the page around it than the importer, so Setup can show it too. */
/** `onKeep` is for Setup, which writes the import itself when it ends: the sheet then only keeps what is ticked. */
export function ReviewSheet({
  importer,
  configs,
  catalog,
  review,
  onDone,
  onKeep,
}: {
  importer: Importer
  configs: Configs
  catalog: ConfigCatalog
  review: ImportReview
  onDone?: (id: string) => void
  onKeep?: () => void
}) {
  const { loadouts, running } = useStore(configs)
  const confirm = useConfirm()
  const [details, setDetails] = useState(false)
  const { from, name, phase, problem, mode, items, into } = review
  const ready = phase === "ready" || phase === "applying"
  const everything = mode === "everything"
  const chosen = items.filter(({ selected }) => selected).length
  const blocked = running
    ? "Configs are read-only while Call of Duty 2 is running."
    : chosen === 0 && !onKeep
      ? "Tick at least one change to import."
      : null
  const targets = loadouts
    .filter((loadout) => loadout.problem === null)
    .map(({ id, displayName }) => ({ value: `loadout:${id}`, label: displayName }))

  const apply = async () => {
    const question = confirmWords(items, everything, { name: into?.name ?? name, isNew: into === null })
    if (question && !(await confirm({ ...question, action: "Import" }))) {
      return
    }
    if (onKeep) {
      return onKeep()
    }
    const id = await importer.apply()
    if (id !== null) {
      onDone?.(id)
    }
  }
  const close = onKeep ? () => void apply() : () => importer.close()

  return (
    <Dialog
      open
      onOpenChange={(open) => {
        if (!open && phase !== "applying") {
          close()
        }
      }}
    >
      <DialogContent
        showCloseButton={false}
        className={cn(dialogPanel, sheetPanel, "review-sheet w-250 translate-y-0 sm:max-w-dialog")}
      >
        <header className={cn(sheetHead, "shrink-0 max-lg:flex-wrap")}>
          <span aria-hidden className={sheetSymbol}>
            <DownloadIcon />
          </span>
          <div className="flex min-w-0 flex-1 flex-col gap-2">
            <DialogTitle className={cn(dialogTitle, "text-subhead font-panel wrap-anywhere")}>
              {reviewTitle(review)}
            </DialogTitle>
            <DialogDescription
              render={<div />}
              className="flex min-w-0 flex-wrap items-center gap-x-3 gap-y-1.5 text-xs text-tertiary"
            >
              <Chip icon={fromIcons[from.kind]}>{from.source}</Chip>
              {from.signed && <Status icon={<ShieldCheckIcon aria-hidden />}>Signed catalogue entry</Status>}
              {from.windows && from.kind === "setup" && <Chip icon={MonitorIcon}>Made on Windows</Chip>}
              {from.credit !== null ? (
                <span className="min-w-0 truncate">
                  <bdi>Credit: {from.credit}</bdi>
                  {from.publishedBy !== null && (
                    <>
                      {" "}
                      · <bdi>As published by {from.publishedBy}</bdi>
                    </>
                  )}
                </span>
              ) : (
                from.detail !== null && (
                  <bdi className="min-w-0 truncate font-mono text-address" title={from.detail}>
                    {from.detail}
                  </bdi>
                )
              )}
            </DialogDescription>
          </div>
          <div className="flex shrink-0 items-center gap-2">
            <span aria-hidden className="t-sub">
              Into
            </span>
            <PopUp
              label="Import into"
              disabled={phase !== "ready" || running || onKeep !== undefined}
              value={into ? `loadout:${into.id}` : newLoadout}
              options={[{ value: newLoadout, label: `New loadout “${name}”` }, ...targets]}
              onPick={(value) =>
                void importer.into(value === newLoadout ? null : value.slice("loadout:".length))
              }
            />
          </div>
        </header>
        {ready && items.length > 0 && (
          <div className="flex shrink-0 items-center gap-4">
            <Segments
              label="How to import"
              value={mode}
              options={[
                { value: "review", label: "Review" },
                { value: "everything", label: "Import Everything" },
              ]}
              onPick={(value) => importer.setMode(value)}
              disabled={phase === "applying"}
            />
            <p className="t-sub m-0 min-w-0 flex-1">{reviewSummary(items)}</p>
            <Button variant="quiet" aria-pressed={details} onClick={() => setDetails(!details)}>
              {details ? "Hide Details" : "Show Details"}
            </Button>
          </div>
        )}
        <div className="flex min-h-0 flex-1 flex-col gap-4 overflow-y-auto">
          {phase === "loading" && <Reading>Reading and checking every line…</Reading>}
          {phase === "failed" && (
            <Empty title="Couldn’t read it" className="py-12">
              <p role="alert" className="t-sub m-0 max-w-110 wrap-anywhere">
                {problem}
              </p>
            </Empty>
          )}
          {ready && (
            <>
              {everything && items.some(({ selected, risky }) => selected && risky) && (
                <EverythingBanner items={items} />
              )}
              {problem !== null && (
                <Banner role="alert" tone="bad" icon={<TriangleAlertIcon aria-hidden />}>
                  <b className="font-semibold">Nothing was imported.</b> {problem}
                </Banner>
              )}
              {items.length === 0 ? (
                <Empty title="Nothing to import" className="py-12">
                  <p className="t-sub m-0">This config has no settings or key bindings to bring in.</p>
                </Empty>
              ) : (
                <Lines
                  items={items}
                  everything={everything}
                  details={details}
                  groups={reviewGroups(catalog)}
                  disabled={phase === "applying"}
                  onToggle={(id) => importer.toggle(id)}
                />
              )}
            </>
          )}
        </div>
        <footer className="flex shrink-0 items-center gap-2">
          <span role="status" className="t-help me-auto">
            {ready &&
              (blocked ??
                (into
                  ? `This changes ${into.name} itself. A snapshot is saved first, so you can undo it from History.`
                  : onKeep
                    ? "Nothing is written until setup ends."
                    : "Nothing applies until you confirm. You can undo it from History."))}
          </span>
          {!onKeep && (
            <SheetButton disabled={phase === "applying"} onClick={close}>
              {phase === "failed" ? "Close" : "Cancel"}
            </SheetButton>
          )}
          {ready && (
            <SheetButton
              variant="prominent"
              className="tabular-nums"
              disabled={blocked !== null || phase === "applying"}
              onClick={() => void apply()}
            >
              {phase === "applying" ? "Importing…" : onKeep ? "Done" : applyWords(items, everything)}
            </SheetButton>
          )}
        </footer>
      </DialogContent>
    </Dialog>
  )
}

function EverythingBanner({ items }: { items: ReadonlyArray<ReviewItem> }) {
  const risky = items.filter(({ selected, risky: needsOk }) => selected && needsOk).length
  return (
    <Banner role="alert" tone="bad" icon={<TriangleAlertIcon aria-hidden />}>
      <span className="flex flex-col gap-0.5">
        <b className="font-semibold text-heading">
          This imports {risky === 1 ? "1 line that needs" : `${risky} lines that need`} your OK
        </b>
        <span className="text-muted-foreground">
          {consequencesOf(items).join(". ")}. Switch to Review to leave {risky === 1 ? "it" : "them"} out.
        </span>
      </span>
    </Banner>
  )
}

interface Block {
  readonly title: string
  readonly note: string
  readonly items: ReadonlyArray<ReviewItem>
}

function Lines({
  items,
  everything,
  details,
  groups,
  disabled,
  onToggle,
}: {
  items: ReadonlyArray<ReviewItem>
  everything: boolean
  details: boolean
  groups: ReadonlyArray<string>
  disabled: boolean
  onToggle: (id: string) => void
}) {
  const inSection = (kind: ReviewItem["section"]["kind"]) =>
    items.filter(({ section }) => section.kind === kind)
  const risky = inSection("needsOk")
  const ticked = risky.filter(({ selected }) => selected).length
  const kept = inSection("protected")
  const blocks: Array<Block> = groups.flatMap((title) => {
    const own = items.filter(({ section }) => section.kind === "change" && section.group === title)
    return own.length > 0
      ? [{ title, items: own, note: `${own.filter(({ selected }) => selected).length} of ${own.length}` }]
      : []
  })
  if (kept.length > 0) {
    blocks.push({ title: "Protected", note: "Locked by you · never imported", items: kept })
  }
  const wide: Array<Block> = [
    { title: "Choose in this browser", note: "Set in Settings or Binds instead", items: inSection("device") },
    {
      title: "Never imported",
      note: "Passwords, file paths, protected settings, unknown commands",
      items: inSection("never"),
    },
  ].filter((block) => block.items.length > 0)
  const list = (block: Block, exact = details) => (
    <LineGroup key={block.title} {...block} details={exact} disabled={disabled} onToggle={onToggle} />
  )
  return (
    <>
      {risky.length > 0 && (
        <section aria-label="Needs your OK" className="flex flex-col gap-2">
          <div className="flex items-center gap-2 px-1.5">
            <TriangleAlertIcon
              aria-hidden
              className={cn("size-3.75", everything ? "text-negative" : "text-caution")}
            />
            <h3 className="t-sec m-0 flex-1 text-heading">Needs your OK</h3>
            <span className="t-help tabular-nums">
              {ticked === 0 ? "Left out unless you tick them" : `${ticked} of ${risky.length} ticked`}
            </span>
          </div>
          <div className="grid grid-cols-3 gap-3 max-lg:grid-cols-2">
            {risky.map((item) => (
              <label
                key={item.id}
                className={cn(
                  "flex cursor-pointer items-start gap-2.5 rounded-banner border border-input bg-muted px-3.5 py-3",
                  everything && item.selected && "border-negative/55"
                )}
              >
                <Tick item={item} disabled={disabled} onToggle={onToggle} />
                <span className="flex min-w-0 flex-col gap-0.75">
                  <span className="text-sm leading-panel font-semibold text-heading wrap-anywhere">
                    {item.title}
                  </span>
                  {item.detail !== null && <span className="t-help wrap-anywhere">{item.detail}</span>}
                  <Exact item={item} />
                </span>
              </label>
            ))}
          </div>
        </section>
      )}
      <div className="grid grid-cols-2 items-start gap-4 max-lg:grid-cols-1">
        {[0, 1].map((side) => {
          const column = blocks.filter((_, index) => index % 2 === side)
          return (
            column.length > 0 && (
              <div key={side} className="flex min-w-0 flex-col gap-3">
                {column.map((block) => list(block))}
              </div>
            )
          )
        })}
      </div>
      {wide.map((block) => list(block, true))}
    </>
  )
}

function LineGroup({
  title,
  note,
  items,
  details,
  disabled,
  onToggle,
}: Block & { details: boolean; disabled: boolean; onToggle: (id: string) => void }) {
  return (
    <section aria-label={title} className="flex flex-col gap-2">
      <div className="flex justify-between gap-3 px-1.5">
        <h3 className="t-label m-0">{title}</h3>
        <span className="t-help text-end tabular-nums">{note}</span>
      </div>
      <Group inGlass>
        {items.map((item) => {
          const Icon =
            item.section.kind === "protected"
              ? LockIcon
              : item.section.kind === "device"
                ? MonitorIcon
                : SlashIcon
          const Line = item.selectable ? "label" : "div"
          return (
            <Line
              key={item.id}
              className={cn(
                "flex min-h-11 gap-2.5 px-4 py-2.25",
                item.detail === null && !details ? "items-center" : "items-start",
                item.selectable && "cursor-pointer"
              )}
            >
              {item.selectable ? (
                <Tick item={item} disabled={disabled} onToggle={onToggle} />
              ) : (
                <Icon aria-hidden className="mbs-0.5 size-3.75 shrink-0 text-tertiary" />
              )}
              <span className="flex min-w-0 flex-col gap-0.75">
                <span className="flex flex-wrap items-center gap-2 text-sm leading-panel wrap-anywhere">
                  {item.title}
                  {item.inert && <Badge>Has no effect in CoD2</Badge>}
                </span>
                {item.detail !== null && <span className="t-help wrap-anywhere">{item.detail}</span>}
                {details && <Exact item={item} />}
              </span>
            </Line>
          )
        })}
      </Group>
    </section>
  )
}

function Tick({
  item: { id, title, selected },
  disabled,
  onToggle,
}: {
  item: ReviewItem
  disabled: boolean
  onToggle: (id: string) => void
}) {
  return (
    <Checkbox.Root
      className={cn(checkLook, "mbs-0.25")}
      checked={selected}
      disabled={disabled}
      onCheckedChange={() => onToggle(id)}
      aria-label={title}
    >
      <Checkbox.Indicator>
        <CheckIcon aria-hidden strokeWidth={3} />
      </Checkbox.Indicator>
    </Checkbox.Root>
  )
}

/** The line as it is written, with the loadout's own one that it replaces. */
function Exact({ item: { exact, previous, section, risky } }: { item: ReviewItem }) {
  return (
    <bdi className="font-mono text-xs leading-help whitespace-pre-wrap text-muted-foreground wrap-anywhere">
      {previous === null || risky ? (
        exact
      ) : section.kind === "protected" ? (
        <>
          <span className="text-foreground">{previous}</span>
          {`  (theirs: ${exact})`}
        </>
      ) : (
        <>
          <s className="text-tertiary">{previous}</s>
          {" → "}
          <span className="text-foreground">{exact}</span>
        </>
      )}
    </bdi>
  )
}
