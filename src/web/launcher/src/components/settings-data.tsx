import { cn } from "cn"
import { ChevronDownIcon, CpuIcon, DownloadIcon, FileTextIcon } from "lucide-react"
import { useCallback, useEffect, useRef, useState } from "react"

import type { Launcher } from "@/app-state"
import { useConfirm } from "@/components/confirm"
import { Group, Row, Section, Status } from "@/components/parts"
import { Cod2xFilesRow } from "@/components/settings-cod2x"
import { Sheet, SheetButton } from "@/components/sheet"
import { Badge } from "@/components/ui/badge"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { about, littleRoom, room } from "@/lib/attention.ts"
import type { Room } from "@/lib/attention.ts"
import { clearsAfterWeek } from "@/lib/browser-notes.ts"
import { downloadSize, persistence, reviewDownloads, trimDownloads } from "@/lib/game-data.ts"
import type { DownloadReview, ServerArchive } from "@/lib/game-data.ts"
import { checkFiles } from "@/lib/game-files"
import type { FileStatus } from "@/lib/game-files"
import { hasPage } from "@/lib/pages.ts"
import { storedItems } from "@/lib/remove-all.ts"
import { saveAll } from "@/lib/save-files.ts"
import { downloadLimits, limitName } from "@/lib/settings.ts"
import { wordsOf } from "@/lib/storage-words.ts"

/* Sizes as the boards write them: decimal megabytes and gigabytes. */
export const size = (count: number) =>
  count >= 1e9 ? (count / 1e9).toFixed(2) + " GB" : Math.max(1, Math.round(count / 1e6)) + " MB"
const day = (time: number) => new Date(time).toLocaleDateString("en-GB", { day: "numeric", month: "short" })
const count = (n: number) => n + (n === 1 ? " file" : " files")
const none = "No downloaded maps or mods."

const checkingFiles = {
  text: "Checking saved files…",
  state: "none",
  bytes: 0,
  folderBytes: 0,
  busy: true,
} as const

export function GameData({ launcher, onClose }: { launcher: Launcher; onClose: () => void }) {
  const { settings, paired } = launcher
  const confirm = useConfirm()
  const [files, setFiles] = useState<FileStatus & { busy?: boolean }>(checkingFiles)
  const [kept, setKept] = useState("unknown")
  const [space, setSpace] = useState<Room | null>(null)
  const [own, setOwn] = useState<number | null>(null)
  const [saving, setSaving] = useState(false)
  const [problem, setProblem] = useState("")
  const [downloads, setDownloads] = useState<DownloadReview>({ info: "Checking downloads…", entries: null })
  const [reviewOpen, setReviewOpen] = useState(false)
  const [busy, setBusy] = useState(true)
  const [limit, setLimit] = useState(settings.storedLimit())
  const checking = useRef<object | null>(null)
  const reviewing = useRef<object | null>(null)
  const direct = document.body.dataset.storage === "direct"
  const check = useCallback(
    async (verify: boolean) => {
      const current = (checking.current = {})
      const result = await checkFiles(verify, paired, () => checking.current === current)
      if (result && checking.current === current) {
        setFiles(result)
      }
    },
    [paired]
  )
  const run = (verify: boolean) => {
    setFiles(checkingFiles)
    return check(verify)
  }
  const measure = useCallback(() => {
    void room().then(setSpace)
    storedItems().then(
      ({ loadouts, media }) => setOwn(loadouts + media),
      () => setOwn(null)
    )
  }, [])
  // The downloads list, read when the pane opens and again after a removal.
  const readDownloads = useCallback(
    async (remove?: ServerArchive | Array<ServerArchive>) => {
      const current = (reviewing.current = {})
      const result = await reviewDownloads(remove, () => reviewing.current === current)
      if (reviewing.current !== current) {
        return
      }
      setDownloads(result)
      setBusy(false)
      if (remove) {
        measure()
      }
    },
    [measure]
  )
  const review = (remove?: ServerArchive | Array<ServerArchive>) => {
    setBusy(true)
    return readDownloads(remove)
  }
  useEffect(() => {
    void check(false)
    void readDownloads()
    measure()
    void persistence().then(setKept)
    return () => {
      checking.current = reviewing.current = null
    }
  }, [check, readDownloads, measure])
  const entries = downloads.entries || []
  const total = entries.reduce((sum, entry) => sum + entry.bytes, 0)
  const removeOne = async (entry: ServerArchive) => {
    if (
      await confirm({
        title: `Remove “${entry.path}”?`,
        body: `${downloadSize(entry.bytes)}, for both game versions. A server that needs it downloads it again when you join.`,
        action: "Remove",
        danger: true,
      })
    ) {
      await review(entry)
    }
  }
  const removeAll = async () => {
    if (
      !entries.length ||
      !(await confirm({
        title: `Remove all ${count(entries.length)}?`,
        body: `${downloadSize(total)}, for both game versions. A server that needs one downloads it again when you join.`,
        action: "Remove All",
        danger: true,
      }))
    ) {
      return
    }
    await review(entries)
  }
  const chooseLimit = async (value: number) => {
    if (value === limit) {
      return
    }
    if (value) {
      // Oldest first: what would go now to fit under the new limit.
      let excess = total - value * 1024 * 1024
      const going = entries.filter(
        (entry) => excess > 0 && entry.bytes > 0 && ((excess -= entry.bytes), true)
      )
      const now = going.length
        ? `They take ${downloadSize(total)} now. This removes the ${going.length === 1 ? "oldest" : going.length + " oldest"} now, ${downloadSize(going.reduce((sum, entry) => sum + entry.bytes, 0))}.`
        : `They take ${downloadSize(total)} now, so nothing is removed yet.`
      if (
        !(await confirm({
          title: `Keep server downloads under ${limitName(value)}?`,
          body: `${now} Past ${limitName(value)}, the oldest are removed each time this page opens, and a server you join downloads what it needs again.`,
          action: "Set Limit",
        }))
      ) {
        return
      }
    }
    try {
      settings.save(settings.preferences, undefined, { ...settings.page, downloadLimit: value })
      setProblem("")
    } catch {
      setProblem("Couldn’t save the download limit. Your previous choice still applies.")
      return
    }
    setLimit(value)
    const notice = await trimDownloads(() => settings.storedLimit())
    if (notice) {
      launcher.page.set({ notice })
    }
    await review()
  }
  const removeTitle =
    files && files.bytes > files.folderBytes ? "Remove imported game files" : "Remove the game files"
  const removeDetail =
    files && files.folderBytes > 0
      ? `Frees ${size(files.folderBytes)}. Your loadouts, recordings, screenshots and CD key stay. ` +
        (files.bytes > files.folderBytes
          ? "Game files saved from this site stay too."
          : "To play again, setup asks for the files once more.")
      : ""
  const removeFiles = async () => {
    if (
      !files?.folderBytes ||
      !(await confirm({
        title: removeTitle + " from this browser?",
        body: removeDetail,
        action: "Remove",
        danger: true,
      }))
    ) {
      return
    }
    try {
      await Cod2Fs.clearCache()
      await run(false)
      measure()
    } catch {
      setFiles({
        text: "Could not remove the files. Close the game in other tabs and try again.",
        state: "bad",
        bytes: 0,
        folderBytes: 0,
      })
    }
  }
  const saveOwn = async () => {
    setSaving(true)
    setProblem("")
    try {
      await saveAll(["loadouts", "media"])
    } catch (error) {
      setProblem(wordsOf(error, "Couldn’t save your files."))
    } finally {
      setSaving(false)
    }
  }
  const setUpAgain = async () => {
    if (
      !(await confirm({
        title: "Run setup again?",
        body: "Your game files, loadouts, recordings and screenshots stay, and you can cancel at any step.",
        action: "Set Up Again",
      }))
    ) {
      return
    }
    onClose()
    launcher.setup.open()
  }
  const downloadsDetail = downloads.entries
    ? `${count(entries.length)} · ${downloadSize(total)}, from servers you joined. Both game versions share them.`
    : downloads.info === none
      ? "None yet. Maps and mods from servers you join are kept here, for both game versions."
      : downloads.info
  const low = space !== null && space.left < littleRoom
  return (
    <>
      <Section title="Game files">
        <Group>
          <Row
            title="Call of Duty 2"
            detail={<span role="status">{files?.text ?? "Checking saved files…"}</span>}
          >
            {files?.state === "ok" && <Status>Complete</Status>}
            {files?.state === "bad" && <Status tone="bad">Check</Status>}
            <Button disabled={files?.busy} onClick={() => void run(true)}>
              Check Files
            </Button>
          </Row>
          {!direct && (
            <Row
              title="Kept when space runs low"
              detail={
                kept === "kept"
                  ? "This browser agreed to keep this site’s files. Without that, a browser may clear them when the disk fills up."
                  : kept === "not-kept"
                    ? "This browser may clear the game files when the disk fills up, and setup would then ask for them again. Ask it to keep them."
                    : "This browser does not say whether it keeps this site’s files."
              }
            >
              {kept === "kept" && <Status>Kept</Status>}
              {kept === "not-kept" && <Status tone="warn">Not kept</Status>}
              {kept === "not-kept" && (
                <Button onClick={() => void persistence(true).then(setKept)}>Ask to Keep</Button>
              )}
            </Row>
          )}
          {!direct && clearsAfterWeek(navigator) && (
            <Row
              title="When you stay away for a week"
              detail="Safari can then remove what this site keeps, your game files and CD key included. The game files can be copied in again. Save All to Computer… below saves your loadouts, recordings and screenshots as files."
            />
          )}
          {space && (
            <Row
              title="Space this site uses"
              detail={
                low
                  ? `About ${about(space.used)}, nearly all that this browser allows it. Remove server downloads or the game files to make room.`
                  : `About ${about(space.used)}. This page can’t see how much of your disk is free, but your computer’s storage settings show it.`
              }
            >
              {low && <Status tone="warn">Nearly full</Status>}
            </Row>
          )}
          {!direct && files && files.folderBytes > 0 && (
            <Row title={removeTitle} detail={removeDetail}>
              <Button variant="danger" onClick={() => void removeFiles()}>
                Remove…
              </Button>
            </Row>
          )}
        </Group>
      </Section>
      <Section
        title="Your files"
        foot="During a game, downloads can grow past the limit. They’re trimmed the next time this page opens."
      >
        <Group>
          <Row
            icon={<FileTextIcon aria-hidden />}
            title="Loadouts, recordings and screenshots"
            detail={
              own === 0
                ? "None yet. What you make in the game is kept in this browser."
                : `${own === null ? "Kept" : size(own)} in this browser. Save a copy of anything you want to keep.`
            }
          >
            {hasPage("library") && (
              <Button
                onClick={() => {
                  onClose()
                  launcher.goTo("library")
                }}
              >
                Open Library
              </Button>
            )}
            <Button disabled={!own || saving} onClick={() => void saveOwn()}>
              {saving ? "Saving…" : "Save All to Computer…"}
            </Button>
          </Row>
          <Row
            icon={<DownloadIcon aria-hidden />}
            title="Server downloads"
            detail={<span role="status">{downloadsDetail}</span>}
          >
            <Button
              aria-haspopup="dialog"
              disabled={busy}
              onClick={() => {
                setReviewOpen(true)
                void review()
              }}
            >
              Review…
            </Button>
          </Row>
          <Row
            title="Download storage limit"
            detail="When downloads grow past it, the oldest maps and mods are removed each time this page opens."
          >
            <DropdownMenu>
              <DropdownMenuTrigger
                className={cn(buttonVariants(), "gap-2 pe-2.5")}
                aria-label={`Download storage limit, ${limit ? limitName(limit) : "keep all"}`}
              >
                {limit ? limitName(limit) : "Keep All"}
                <ChevronDownIcon aria-hidden className="size-3 text-muted-foreground" />
              </DropdownMenuTrigger>
              <DropdownMenuContent align="end">
                <DropdownMenuRadioGroup
                  value={String(limit)}
                  onValueChange={(value) => void chooseLimit(Number(value))}
                >
                  <DropdownMenuRadioItem value="0" closeOnClick>
                    Keep All
                  </DropdownMenuRadioItem>
                  {downloadLimits.map((value) => (
                    <DropdownMenuRadioItem key={value} value={String(value)} closeOnClick>
                      {limitName(value)}
                    </DropdownMenuRadioItem>
                  ))}
                </DropdownMenuRadioGroup>
              </DropdownMenuContent>
            </DropdownMenu>
          </Row>
          {paired && (
            <Row
              icon={<CpuIcon aria-hidden />}
              title="Game versions"
              detail="Both come with this page and update with it."
            >
              <Badge variant="accent">CoD2x 1.4.6.8</Badge>
              <Badge>Original 1.3</Badge>
            </Row>
          )}
          {(paired || launcher.extended) && <Cod2xFilesRow launcher={launcher} />}
        </Group>
        {problem && (
          <p role="alert" className="px-1.5 pbs-2 t-help text-negative">
            {problem}
          </p>
        )}
      </Section>
      <Section foot="Clearing this site’s data in your browser’s own settings removes everything on this page, and the CD key.">
        <Group>
          <Row
            title="Set up again"
            detail="Walks through setup once more. Your game files, loadouts, recordings and screenshots stay. You can cancel at any step."
          >
            <Button onClick={() => void setUpAgain()}>Set Up Again…</Button>
          </Row>
        </Group>
      </Section>
      <Sheet
        open={reviewOpen}
        overDialog
        onClose={() => setReviewOpen(false)}
        className="w-160"
        icon={<DownloadIcon aria-hidden />}
        title="Server downloads"
        text="Maps and mods the game downloaded from servers you joined, oldest first. If a server needs one again, the game downloads it again."
        footer={
          <>
            <SheetButton
              variant="danger"
              className="me-auto"
              disabled={!entries.length || busy}
              onClick={() => void removeAll()}
            >
              Remove All…
            </SheetButton>
            <SheetButton variant="prominent" onClick={() => setReviewOpen(false)}>
              Done
            </SheetButton>
          </>
        }
      >
        {downloads.entries ? (
          <div role="table" aria-label="Server downloads" className="flex min-h-0 flex-col">
            <div role="row" className={cn(reviewGrid, "px-4 pbe-2 text-caption font-semibold text-tertiary")}>
              <span role="columnheader">Folder</span>
              <span role="columnheader">Name</span>
              <span role="columnheader" className="text-end">
                Size
              </span>
              <span role="columnheader">Downloaded</span>
              <span role="columnheader" aria-label="Actions" />
            </div>
            <div
              role="rowgroup"
              className="max-h-80 overflow-y-auto rounded-crate border border-input bg-muted"
            >
              {entries.map((entry) => (
                <div
                  key={entry.path}
                  role="row"
                  className={cn(
                    reviewGrid,
                    "min-h-10 border-be border-separator px-4 py-1.5 last:border-be-0"
                  )}
                >
                  <span
                    role="cell"
                    title={entry.folders.join("/")}
                    className="truncate text-control text-muted-foreground"
                  >
                    {entry.folders.join("/")}
                  </span>
                  <span role="cell" title={entry.handle.name} className="truncate text-control">
                    {entry.handle.name}
                  </span>
                  <span role="cell" className="text-end t-help tabular-nums">
                    {downloadSize(entry.bytes)}
                  </span>
                  <span role="cell" className="t-help tabular-nums">
                    {day(entry.time)}
                  </span>
                  <span role="cell" className="text-end">
                    <SheetButton
                      size="sm"
                      aria-haspopup="dialog"
                      aria-label={`Remove ${entry.path}`}
                      disabled={busy}
                      onClick={() => void removeOne(entry)}
                    >
                      Remove…
                    </SheetButton>
                  </span>
                </div>
              ))}
            </div>
          </div>
        ) : (
          <p role="status" className="m-0 px-1.5 t-sub">
            {downloads.info === none ? "No maps or mods downloaded yet." : downloads.info}
          </p>
        )}
        {downloads.entries && (
          <span className="px-1.5 t-help">
            {count(entries.length)}, {downloadSize(total)}. Both game versions share them. Removing one
            deletes it from this browser.
          </span>
        )}
      </Sheet>
    </>
  )
}

const reviewGrid = "grid grid-cols-review items-center gap-3"
