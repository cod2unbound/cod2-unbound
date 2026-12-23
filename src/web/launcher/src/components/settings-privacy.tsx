import { LockIcon } from "lucide-react"
import { useEffect, useState } from "react"

import type { Launcher } from "@/app-state"
import { useConfirm } from "@/components/confirm"
import { switchLook } from "@/components/controls"
import { Banner, Group, Row, Section, Status } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { Switch } from "@/components/ui/switch"
import { deleteMatchesTitle } from "@/core/matches"
import { contacts } from "@/lib/contacts.ts"
import { features } from "@/lib/features.ts"
import { maskKey } from "@/lib/key.ts"
import { deleteSummaries, matchSummaries } from "@/lib/last-match.ts"
import type { PageSettings } from "@/lib/settings.ts"
import { privacyAddress } from "@/lib/sites.ts"
import { useStore } from "@/lib/use-store"

export function Privacy({ launcher }: { launcher: Launcher }) {
  const { settings, playerKey } = launcher
  const confirm = useConfirm()
  const { lastFour } = useStore(playerKey)
  const page = useStore(settings, () => settings.page)
  const { matchSummaries: summariesOn } = useStore(settings, () => settings.preferences)
  const [matches, setMatches] = useState(0)
  const [problem, setProblem] = useState("")
  useEffect(() => { matchSummaries().then(found => setMatches(found.length), () => setMatches(0)) }, [])
  /** Runs a change and says when this browser refused it. */
  const attempt = async (failed: string, change: () => void | Promise<void>) => {
    setProblem("")
    try { await change() }
    catch (error) { setProblem(error instanceof Error && error.message ? error.message : failed) }
  }
  const forget = async () => {
    if (!await confirm({ title: "Forget your CD key?", body: "It’s removed from this browser. The game asks for it again before you play online.", action: "Forget Key", danger: true })) return
    try { await playerKey.forget() }
    catch { setProblem("Could not remove the key from this browser’s storage.") }
  }
  const remove = async () => {
    if (!await confirm({ title: deleteMatchesTitle(matches), body: "Home forgets your last match and starts again from the next one. This can’t be undone.", action: "Delete Summaries", danger: true })) return
    await attempt("Couldn’t delete the summaries.", async () => {
      await deleteSummaries()
      setMatches(0)
      launcher.lookAtMatches()
    })
  }
  const answer = (patch: Partial<PageSettings>) => attempt("Couldn’t save your answer.", () => settings.save(settings.preferences, undefined, { ...settings.page, ...patch }))
  const unsent = "This version sends nothing yet. Your answer is kept in this browser until it can."
  return (
    <>
      <Banner tone="tip" icon={<LockIcon aria-hidden />}>
        CoD2 Unbound has no account. {features.sharing ? "Its crash reports and usage data stay off unless you turn them on." : "This version sends no crash reports and no usage data."} The game and this page contact the services listed below.
      </Banner>
      <Section title="CD key">
        <Group>
          <Row
            title="Your key"
            detail={<span className="font-mono">{lastFour ? maskKey(lastFour) : lastFour === "" ? "No key in this browser. The game asks for it before online play." : "Checking…"}</span>}
          >
            {lastFour && <Status>Verified</Status>}
            <Button onClick={() => launcher.page.set({ sheet: "key" })}>{lastFour ? "Replace…" : "Add…"}</Button>
            {lastFour && <Button variant="danger" onClick={forget}>Forget Key…</Button>}
          </Row>
          <Row
            icon={<LockIcon aria-hidden />}
            title="How it is kept"
            detail="Encrypted in this browser, locked with a key that only this browser on this computer holds. It is never written into your config, a link or a report, and this page never shows it in full again."
          />
        </Group>
      </Section>
      <Section title="Sharing">
        <Group>
          <Row
            title="Send crash reports to CoD2 Unbound"
            detail={features.sharing ? "If the game crashes or freezes: what failed and when, the game version, your browser and its version, your system, and the game’s report. Reports that may contain your CD key stay in this browser." : unsent}
          >
            <Switch className={switchLook} aria-label="Send crash reports to CoD2 Unbound" checked={page.crashReports === "yes"} onCheckedChange={on => answer({ crashReports: on ? "yes" : "no" })} />
          </Row>
          <Row
            title="Send usage data to CoD2 Unbound"
            detail={features.sharing ? "Which pages and features you use, how long games ran and the choices you pick, with your browser, system, versions and country, to PostHog in the EU. Never your name, CD key, servers or configs." : unsent}
          >
            <Switch className={switchLook} aria-label="Send usage data to CoD2 Unbound" checked={page.usageData === "yes"} onCheckedChange={on => answer({ usageData: on ? "yes" : "no" })} />
          </Row>
        </Group>
      </Section>
      {problem && <p role="alert" className="t-help m-0 px-1.5 text-negative">{problem}</p>}
      {features.matchSummaries && (
        <Section title="In this browser">
          <Group>
            <Row title="Match summaries" detail="Notes on how each match ran, such as its ping and connection. Kept in this browser, the last 200 matches.">
              <Button disabled={matches === 0} onClick={remove}>Delete Summaries…</Button>
              <Switch
                className={switchLook}
                aria-label="Match summaries"
                checked={summariesOn}
                onCheckedChange={on => attempt("Couldn’t save your choice.", () => settings.save({ ...settings.preferences, matchSummaries: on }))}
              />
            </Row>
          </Group>
        </Section>
      )}
      <Section title="What CoD2 Unbound contacts">
        <Group>
          {contacts.map(({ who, when }) => (
            <div key={who} className="flex min-h-10 items-center gap-3.5 px-5 py-2.25">
              <span className="w-47.5 shrink-0 text-sm">{who}</span>
              <span className="flex-1 text-control leading-help text-muted-foreground">{when}</span>
            </div>
          ))}
        </Group>
        <a href={privacyAddress} target="_blank" rel="noopener noreferrer" className="mbs-2.5 ms-1.5 inline-block text-control">Read the full privacy notice</a>
      </Section>
    </>
  )
}
