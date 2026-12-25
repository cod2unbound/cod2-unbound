import { cn } from "cn"
import { KeyRoundIcon } from "lucide-react"
import { useState } from "react"

import type { Launcher } from "@/app-state"
import { Status } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { groupKey, normalizeKey, validKey } from "@/lib/key.ts"
import { useStore } from "@/lib/use-store"
import { wordsOf } from "@/lib/storage-words.ts"

/* Replace your CD key, from the player card, Settings › Privacy and a game that lacked it. The key is only in this form until it is stored. */
export function KeySheet({ launcher, onStored, onClose }: { launcher: Launcher; onStored: () => void; onClose: () => void }) {
  const { lastFour } = useStore(launcher.playerKey)
  const [typed, setTyped] = useState("")
  const [problem, setProblem] = useState("")
  const [saving, setSaving] = useState(false)
  const whole = normalizeKey(typed).length === 20
  const good = validKey(typed)
  const wrong = problem || (whole && !good ? "That isn’t a valid Call of Duty 2 key. Check each character and try again." : "")
  const save = async () => {
    if (!good || saving) return
    setSaving(true)
    try {
      await launcher.playerKey.replace(typed)
      onStored()
      onClose()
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
      title={replacing ? "Replace your CD key" : "Add your CD key"}
      text={replacing ? "The key you have now keeps working until you press Replace." : "The 20-character key that came with your game. Official and CoD2x servers ask for it."}
      footer={
        <>
          <span className="t-help me-auto">Kept encrypted, in this browser only.</span>
          <SheetButton onClick={onClose}>Cancel</SheetButton>
          <SheetButton variant="prominent" disabled={!good || saving} onClick={save}>{replacing ? "Replace Key" : "Add Key"}</SheetButton>
        </>
      }
    >
      <form className="flex flex-col gap-4" onSubmit={event => { event.preventDefault(); save() }}>
        <input
          autoFocus
          value={groupKey(typed)}
          onChange={event => { setTyped(event.target.value); setProblem("") }}
          placeholder="XXXX XXXX XXXX XXXX XXXX"
          aria-label="CD key, twenty characters"
          aria-invalid={wrong !== "" || undefined}
          autoComplete="off"
          spellCheck={false}
          className={cn(
            "h-14 w-full min-w-0 rounded-capsule border bg-muted px-6 font-mono text-dialog font-bold tracking-empty text-heading uppercase outline-none placeholder:text-tertiary focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75",
            good ? "border-positive" : wrong ? "border-negative" : "border-input"
          )}
        />
        {good && !problem ? <Status className="ps-2">Checksum verified.</Status>
          : wrong ? <span role="alert" className="t-help ps-2 text-negative">{wrong}</span>
            : <span className="t-help ps-2">Spaces and dashes are fine.</span>}
      </form>
    </Sheet>
  )
}
