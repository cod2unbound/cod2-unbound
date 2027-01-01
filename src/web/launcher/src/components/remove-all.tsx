import { CircleCheckIcon, InfoIcon, KeyRoundIcon, Trash2Icon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useState } from "react"

import type { Launcher } from "@/app-state"
import { useConfirm } from "@/components/confirm"
import { switchLook } from "@/components/controls"
import { Banner, Group, Row } from "@/components/parts"
import { size } from "@/components/settings-data"
import { Sheet, SheetButton } from "@/components/sheet"
import { Progress } from "@/components/ui/progress"
import { Switch } from "@/components/ui/switch"
import { removeEverything, storedItems } from "@/lib/remove-all.ts"
import type { Removal, StoredItems } from "@/lib/remove-all.ts"
import { saveAll } from "@/lib/save-files.ts"
import { loadPart } from "@/lib/load-part.ts"
import { useStore } from "@/lib/use-store"
import { wordsOf } from "@/lib/storage-words.ts"

/** Setups the player shared from this browser, which only its records can take back. `count` is null when they can't be read. */
interface Shared {
  readonly count: number | null
  readonly said: ReadonlyArray<string>
  readonly busy: boolean
}

type Step =
  | { at: "ask" }
  | { at: "removing"; share: number }
  | { at: "done"; result: Removal; withKey: boolean }

const sharedWords = (count: number | null): string =>
  count === null
    ? "What you shared from this browser couldn’t be read. If a setup of yours is in Player Setups, you can’t take it back from here after this."
    : count === 1
      ? "You have 1 setup in Player Setups. After this you can’t take it back from here."
      : `You have ${count} setups in Player Setups. After this you can’t take them back from here.`

const list = (items: ReadonlyArray<string>): string =>
  new Intl.ListFormat("en", { type: "conjunction" }).format(items)

/* Settings › Advanced › Remove Everything…: what this browser keeps, with sizes, and what happened to it. Nothing here
   is gold until all is done, because every action removes something. */
export function RemoveAllSheet({
  launcher,
  onClose,
  onSetup,
}: {
  launcher: Launcher
  onClose: () => void
  onSetup: () => void
}) {
  const { lastFour } = useStore(launcher.playerKey)
  const { running } = useStore(launcher.gameTab)
  const { servers: hosted } = useStore(launcher.hosting)
  const server = launcher.hosting.running()
  const [items, setItems] = useState<StoredItems | null>(null)
  const [step, setStep] = useState<Step>({ at: "ask" })
  const [withKey, setWithKey] = useState(false)
  const [saving, setSaving] = useState(false)
  const [problem, setProblem] = useState("")
  const [shared, setShared] = useState<Shared | null>(null)
  const confirm = useConfirm()
  useEffect(() => {
    void launcher.gameTab.look()
    storedItems().then(setItems, () =>
      setProblem(
        "This browser didn’t let the page look at its files. Close other tabs of this site, then try again."
      )
    )
    // Without the part that knows the records, the sheet can only say that it doesn't know.
    void loadPart(() => import("@/components/configs"))
      .then(({ sharedSetups }) => sharedSetups())
      .catch(() => null)
      .then((count) => setShared({ count, said: [], busy: false }))
  }, [launcher])

  const stopSharing = async () => {
    const sure = await confirm({
      title: shared?.count === 1 ? "Stop sharing your setup?" : `Stop sharing your ${shared?.count} setups?`,
      body: `${shared?.count === 1 ? "It is" : "They are"} taken off Player Setups for everyone. Copies other players already imported stay with them.`,
      action: "Stop Sharing",
    })
    if (!sure || !shared) {
      return
    }
    setShared({ ...shared, said: [], busy: true })
    try {
      const { takeBackSetups } = await loadPart(() => import("@/components/configs"))
      const { left, said } = await takeBackSetups()
      launcher.page.set({ recordsChanged: launcher.page.state.recordsChanged + 1 })
      setShared({ count: left, said, busy: false })
    } catch {
      setShared({
        ...shared,
        said: ["Couldn’t stop sharing. Check your connection and try again."],
        busy: false,
      })
    }
  }

  const remove = async () => {
    setProblem("")
    setStep({ at: "removing", share: 0 })
    try {
      const result = await removeEverything(withKey, (share) => setStep({ at: "removing", share }))
      if (result) {
        launcher.startOver()
        setItems(await storedItems().catch(() => items))
        return setStep({ at: "done", result, withKey })
      }
      setProblem(
        "The game or a server is running in another tab, or files are being copied. Close that tab, then try again."
      )
    } catch (error) {
      setProblem(wordsOf(error, "Nothing could be removed. Close other tabs of this site, then try again."))
    }
    setStep({ at: "ask" })
  }
  const save = async () => {
    setSaving(true)
    setProblem("")
    try {
      await saveAll(["media"])
    } catch (error) {
      setProblem(wordsOf(error, "Couldn’t save the files."))
    } finally {
      setSaving(false)
    }
  }

  if (step.at === "removing") {
    return (
      <Sheet
        open
        overDialog
        closable={false}
        onClose={onClose}
        className="w-140"
        icon={<Trash2Icon aria-hidden />}
        title="Removing…"
        text="Keep this page open. This takes a few seconds."
      >
        <Progress aria-label="Removing" value={Math.round(step.share * 100)} />
      </Sheet>
    )
  }
  if (step.at === "done") {
    const {
      result: { freed, failed },
      withKey: keyAsked,
    } = step
    const whole = failed.length === 0
    const key = lastFour
      ? "Your CD key is still in this browser, encrypted."
      : keyAsked && whole
        ? "Your CD key is gone too."
        : ""
    return (
      <Sheet
        open
        overDialog
        onClose={onClose}
        className="w-140"
        icon={whole ? <CircleCheckIcon aria-hidden /> : <TriangleAlertIcon aria-hidden />}
        iconClass={whole ? "text-positive" : undefined}
        title={whole ? "Everything was removed" : "Not everything could be removed"}
        text={
          whole
            ? [
                freed > 0 ? `This freed ${size(freed)}.` : "",
                key,
                "To play again, start setup and choose your game folder.",
              ]
                .filter(Boolean)
                .join(" ")
            : [
                freed > 0 ? `This freed ${size(freed)}.` : "",
                `Still in this browser: ${list(failed)}. Close other tabs of this site, then try again.`,
              ]
                .filter(Boolean)
                .join(" ")
        }
        footer={
          <>
            <SheetButton onClick={onClose}>Close</SheetButton>
            {whole ? (
              <SheetButton variant="prominent" autoFocus onClick={onSetup}>
                Start Setup
              </SheetButton>
            ) : (
              <SheetButton autoFocus onClick={() => void remove()}>
                Try Again
              </SheetButton>
            )}
          </>
        }
      />
    )
  }

  const rows: ReadonlyArray<{ title: string; value: string; there: boolean; save?: boolean }> = items
    ? [
        { title: "Game files", value: size(items.game), there: items.game > 0 },
        {
          title: "Loadouts and settings",
          value: items.loadouts > 0 ? size(items.loadouts) : "",
          there: true,
        },
        { title: "Recordings and screenshots", value: size(items.media), there: items.media > 0, save: true },
        {
          title:
            hosted.length === 1
              ? "1 hosted server and its files"
              : `${hosted.length} hosted servers and their files`,
          value: items.hosting > 0 ? size(items.hosting) : "",
          there: hosted.length > 0 || items.hosting > 0,
        },
        { title: "Server downloads and logs", value: size(items.rest), there: items.rest > 0 },
        { title: "Saved server passwords", value: String(items.passwords), there: items.passwords > 0 },
      ]
    : []
  return (
    <Sheet
      open
      overDialog
      onClose={onClose}
      className="w-140"
      icon={<Trash2Icon aria-hidden />}
      title="Remove everything stored in this browser?"
      text="CoD2 Unbound keeps these files in this browser, on this computer. They are deleted for good. Your own game folder isn’t touched."
      footer={
        <>
          <SheetButton autoFocus onClick={onClose}>
            Cancel
          </SheetButton>
          <SheetButton
            variant="danger"
            disabled={!items || !shared || shared.busy || running || !!server || saving}
            onClick={() => void remove()}
          >
            Remove Everything
          </SheetButton>
        </>
      }
    >
      {running && (
        <Banner role="status" icon={<InfoIcon aria-hidden />}>
          The game is running in another tab. Quit it there first.
        </Banner>
      )}
      {server && (
        <Banner
          role="status"
          icon={<InfoIcon aria-hidden />}
        >{`“${server.name}” is running. Stop it first.`}</Banner>
      )}
      <Group inGlass>
        {items === null && !problem && (
          <p role="status" className="m-0 px-4 py-2.5 t-sub">
            Looking at what is stored…
          </p>
        )}
        {rows.map(
          ({ there, title, value, save: canSave }) =>
            there && (
              <div key={title} className="flex min-h-9 items-center gap-3.5 px-4 py-1.5 text-control">
                <span className="flex-1">{title}</span>
                <span className="text-muted-foreground tabular-nums">{value}</span>
                {canSave && (
                  <SheetButton size="sm" disabled={saving} onClick={() => void save()}>
                    {saving ? "Saving…" : "Save to Computer…"}
                  </SheetButton>
                )}
              </div>
            )
        )}
      </Group>
      {lastFour && (
        <Group inGlass>
          <Row
            tight
            icon={<KeyRoundIcon aria-hidden />}
            title="Remove my CD key too"
            detail={
              withKey
                ? `The key ending in ${lastFour} is deleted with the rest. You need it to play online again.`
                : `The key ending in ${lastFour} stays, encrypted, for the next time you set up.`
            }
          >
            <Switch
              className={switchLook}
              aria-label="Remove my CD key too"
              checked={withKey}
              onCheckedChange={setWithKey}
            />
          </Row>
        </Group>
      )}
      {shared && (shared.count !== 0 || shared.said.length > 0) && (
        <Banner
          role="status"
          tone={shared.count === 0 ? "ok" : "bad"}
          icon={shared.count === 0 ? <CircleCheckIcon aria-hidden /> : <TriangleAlertIcon aria-hidden />}
          className="items-center"
        >
          <span className="flex items-center gap-3">
            <span className="flex flex-1 flex-col gap-1 wrap-anywhere">
              {shared.count !== 0 && <span>{sharedWords(shared.count)}</span>}
              {shared.said.map((line) => (
                <span key={line}>{line}</span>
              ))}
            </span>
            {shared.count !== null && shared.count > 0 && (
              <SheetButton size="sm" disabled={shared.busy} onClick={() => void stopSharing()}>
                {shared.busy ? "Stopping…" : "Stop Sharing"}
              </SheetButton>
            )}
          </span>
        </Banner>
      )}
      {problem && (
        <p role="alert" className="m-0 px-1.5 t-help text-negative">
          {problem}
        </p>
      )}
    </Sheet>
  )
}
