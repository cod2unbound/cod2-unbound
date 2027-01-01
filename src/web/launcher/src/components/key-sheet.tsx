import { cn } from "cn"
import { KeyRoundIcon, PlayIcon } from "lucide-react"
import { useState } from "react"

import type { Launcher } from "@/app-state"
import { KeyLooksRight } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { groupKey, normalizeKey, validKey } from "@/lib/key.ts"
import { useStore } from "@/lib/use-store"
import { wordsOf } from "@/lib/storage-words.ts"

/* Replace your CD key, from the player card, Settings › Privacy and a game that lacked it, and the key that a join waits for. The key is
   only in this form until it is stored. */
export function KeySheet({
  launcher,
  joining,
  onStored,
  onClose,
}: {
  launcher: Launcher
  /** The server that the game goes on to. */
  joining?: string
  onStored: () => void
  onClose: () => void
}) {
  const { lastFour } = useStore(launcher.playerKey)
  const [typed, setTyped] = useState("")
  const [problem, setProblem] = useState("")
  const [saving, setSaving] = useState(false)
  const whole = normalizeKey(typed).length === 20
  const good = validKey(typed)
  const wrong =
    problem ||
    (whole && !good ? "That isn’t a valid Call of Duty 2 key. Check each character and try again." : "")
  const save = async () => {
    if (!good || saving) {
      return
    }
    setSaving(true)
    try {
      await launcher.playerKey.replace(typed)
      onStored()
      if (joining === undefined) {
        onClose()
      }
    } catch (error) {
      setProblem(wordsOf(error, "This browser couldn’t store the key."))
      setSaving(false)
    }
  }
  const replacing = !!lastFour
  return (
    <Sheet
      open
      onClose={onClose}
      icon={<KeyRoundIcon aria-hidden />}
      title={
        joining !== undefined
          ? "Add your CD key to join"
          : replacing
            ? "Replace your CD key"
            : "Add your CD key"
      }
      text={
        joining !== undefined
          ? `Joining a server needs the 20-character key that came with your game. After this, the game goes on to ${joining}.`
          : replacing
            ? "The key you have now keeps working until you press Replace."
            : "The 20-character key that came with your game. Official and CoD2x servers ask for it."
      }
      footer={
        <>
          <span className="me-auto t-help">Kept encrypted, in this browser only.</span>
          <SheetButton onClick={onClose}>Cancel</SheetButton>
          <SheetButton variant="prominent" disabled={!good || saving} onClick={() => void save()}>
            {joining !== undefined ? (
              <>
                <PlayIcon aria-hidden fill="currentColor" className="size-3.25" />
                Save and Join
              </>
            ) : replacing ? (
              "Replace Key"
            ) : (
              "Add Key"
            )}
          </SheetButton>
        </>
      }
    >
      <form
        className="flex flex-col gap-4"
        onSubmit={(event) => {
          event.preventDefault()
          void save()
        }}
      >
        <input
          autoFocus
          value={groupKey(typed)}
          onChange={(event) => {
            setTyped(event.target.value)
            setProblem("")
          }}
          placeholder="XXXX XXXX XXXX XXXX XXXX"
          aria-label="CD key, twenty characters"
          aria-invalid={wrong !== "" || undefined}
          autoComplete="off"
          spellCheck={false}
          className={cn(
            "h-14 w-full min-w-0 rounded-capsule border bg-muted px-6 font-mono text-dialog font-bold tracking-empty text-heading uppercase outline-none placeholder:text-tertiary focus-visible:outline-3 focus-visible:outline-offset-2 focus-visible:outline-ring/75 focus-visible:outline-solid",
            good ? "border-positive" : wrong ? "border-negative" : "border-input"
          )}
        />
        {good && !problem ? (
          <KeyLooksRight />
        ) : wrong ? (
          <span role="alert" className="ps-2 t-help text-negative">
            {wrong}
          </span>
        ) : (
          <span className="ps-2 t-help">
            Spaces and dashes are fine.
            {joining !== undefined &&
              " Find it on the manual, the disc sleeve, or in Steam under Manage › CD keys."}
          </span>
        )}
      </form>
    </Sheet>
  )
}
