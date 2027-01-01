import { sharesTranslations, shareTranslations } from "@/lib/translations"
import { LockIcon } from "lucide-react"
import { useEffect, useState } from "react"

import type { Launcher } from "@/app-state"
import { useConfirm } from "@/components/confirm"
import { switchLook } from "@/components/controls"
import { Banner, Group, Row, Section, Status } from "@/components/parts"
import { SeeWhatsSent } from "@/components/questions"
import { Button } from "@/components/ui/button"
import { Switch } from "@/components/ui/switch"
import { deleteMatchesTitle } from "@/core/matches"
import { recordingSites } from "@/lib/recording-link"
import { contacts } from "@/lib/contacts.ts"
import { features } from "@/lib/features.ts"
import { keyDecided, keyLooksRight } from "@/lib/key-words.ts"
import { maskKey } from "@/lib/key.ts"
import { deleteSummaries, matchSummaries } from "@/lib/last-match.ts"
import type { Question } from "@/lib/setup.ts"
import { reportsKept } from "@/lib/session-log.ts"
import { privacyAddress } from "@/lib/sites.ts"
import { useStore } from "@/lib/use-store"
import { savingWords } from "@/lib/storage-words.ts"

function TranslationChoice({ privacyProblem }: { privacyProblem: string }) {
  const [yes, setYes] = useState(() => sharesTranslations())
  const [problem, setProblem] = useState("")
  const change = (on: boolean) => {
    try {
      shareTranslations(on)
      setProblem("")
    } catch {
      setProblem("Couldn’t save your choice. Check your browser storage and try again.")
    }
    setYes(sharesTranslations())
  }
  return (
    <Section title="CoD2x">
      <Group>
        <Row
          title="Share game translations with CoD2x"
          detail="CoD2x receives your game and browser languages, the CoD2x version, an ID for this installation and an ID for this browser. It also receives the names of your language archives and files. If CoD2x requests missing translations or fonts, this browser sends those files to help support your language. You can turn sharing off at any time. This choice is separate from crash reports."
        >
          <Switch
            className={switchLook}
            aria-label="Share game translations with CoD2x"
            checked={yes}
            onCheckedChange={change}
          />
        </Row>
      </Group>
      {(problem || privacyProblem) && (
        <p role="alert" className="m-0 px-1.5 t-help text-negative">
          {problem || privacyProblem}
        </p>
      )}
    </Section>
  )
}

export function Privacy({ launcher }: { launcher: Launcher }) {
  const { settings, playerKey, usage, crashes } = launcher
  const { visitor } = useStore(usage)
  const sends = { crash: crashes.service !== null, usage: usage.service !== null }
  const confirm = useConfirm()
  const { lastFour } = useStore(playerKey)
  const page = useStore(settings, () => settings.page)
  const { matchSummaries: summariesOn } = useStore(settings, () => settings.preferences)
  const [matches, setMatches] = useState(0)
  const [problem, setProblem] = useState("")
  useEffect(() => {
    matchSummaries().then(
      (found) => setMatches(found.length),
      () => setMatches(0)
    )
  }, [])
  /** Runs a change and says when this browser refused it. */
  const attempt = async (failed: string, change: () => void | Promise<void>) => {
    setProblem("")
    try {
      await change()
    } catch (error) {
      setProblem(await savingWords(error, failed))
    }
  }
  const forget = async () => {
    if (
      !(await confirm({
        title: "Forget your CD key?",
        body: "It’s removed from this browser. You’re asked for it again when you join a server.",
        action: "Forget Key",
        danger: true,
      }))
    ) {
      return
    }
    try {
      await playerKey.forget()
    } catch {
      setProblem("Could not remove the key from this browser’s storage.")
    }
  }
  const remove = async () => {
    if (
      !(await confirm({
        title: deleteMatchesTitle(matches),
        body: "Home forgets your last match and starts again from the next one. This can’t be undone.",
        action: "Delete Summaries",
        danger: true,
      }))
    ) {
      return
    }
    await attempt("Couldn’t delete the summaries.", async () => {
      await deleteSummaries()
      setMatches(0)
      void launcher.lookAtMatches()
    })
  }
  const answer = (question: Question, yes: boolean) =>
    setProblem(
      launcher.answer(question, yes, "settings")
        ? ""
        : "Couldn’t save your answer, so nothing is sent. Check your browser storage and try again."
    )
  const unsent = "This version has no service to send to, so nothing is sent."
  return (
    <>
      <Banner tone="tip" icon={<LockIcon aria-hidden />}>
        CoD2 Unbound has no account.{" "}
        {sends.crash || sends.usage
          ? "Its crash reports and usage data stay off unless you turn them on."
          : "This version sends no crash reports and no usage data."}{" "}
        The game and this page also contact the services listed below.
      </Banner>
      <Section title="CD key">
        <Group>
          <Row
            title="Your key"
            detail={
              <>
                <span className="font-mono">
                  {lastFour
                    ? maskKey(lastFour)
                    : lastFour === ""
                      ? "No key in this browser. You’re asked for it when you join a server."
                      : "Checking…"}
                </span>
                {lastFour && <span className="block">{keyDecided}</span>}
              </>
            }
          >
            {lastFour && <Status>{keyLooksRight}</Status>}
            <Button onClick={() => launcher.page.set({ sheet: "key" })}>
              {lastFour ? "Replace…" : "Add…"}
            </Button>
            {lastFour && (
              <Button variant="danger" onClick={() => void forget()}>
                Forget Key…
              </Button>
            )}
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
            detail={
              sends.crash
                ? "If the game crashes: what failed and when, the game version, your browser and its version, your system, and where in the program it stopped. Reports that may contain your CD key stay in this browser."
                : unsent
            }
          >
            {sends.crash && <SeeWhatsSent launcher={launcher} question="crash" />}
            <Switch
              className={switchLook}
              aria-label="Send crash reports to CoD2 Unbound"
              disabled={!sends.crash}
              checked={sends.crash && page.crashReports === "yes"}
              onCheckedChange={(on) => answer("crash", on)}
            />
          </Row>
          <Row
            title="Send usage data to CoD2 Unbound"
            detail={
              sends.usage
                ? "Which pages and features you use, how long games ran and the choices you pick, with your browser, system, versions and country, to PostHog in the EU. Never your name, CD key, servers or configs."
                : unsent
            }
          >
            {sends.usage && <SeeWhatsSent launcher={launcher} question="usage" />}
            <Switch
              className={switchLook}
              aria-label="Send usage data to CoD2 Unbound"
              disabled={!sends.usage}
              checked={sends.usage && page.usageData === "yes"}
              onCheckedChange={(on) => answer("usage", on)}
            />
          </Row>
          {visitor && (
            <Row
              title="Visitor number"
              detail="Made at random in this browser, it links your usage data from one visit to the next. Reset starts a new one; turning usage data off forgets it."
            >
              <span className="font-mono text-xs text-address" title={visitor}>
                {visitor.slice(0, 8)}…
              </span>
              <Button
                onClick={() =>
                  setProblem(
                    usage.resetNumber()
                      ? ""
                      : "Couldn’t make a new number. Check your browser storage and try again."
                  )
                }
              >
                Reset Number
              </Button>
            </Row>
          )}
        </Group>
      </Section>
      {COD2_CODX_147 ? (
        <TranslationChoice privacyProblem={problem} />
      ) : (
        problem && (
          <p role="alert" className="m-0 px-1.5 t-help text-negative">
            {problem}
          </p>
        )
      )}
      <Section
        title="In this browser"
        foot={`This page keeps the log of the last game, up to 4 MB, what led up to the game’s last ${reportsKept} errors or crashes, and the last ${reportsKept} crash reports. Passwords and CD keys are removed. Find the log in Advanced › Logs.`}
      >
        {features.matchSummaries && (
          <Group>
            <Row
              title="Match summaries"
              detail="Notes on how each match ran, such as its ping and connection. Kept in this browser, the last 200 matches."
            >
              <Button disabled={matches === 0} onClick={() => void remove()}>
                Delete Summaries…
              </Button>
              <Switch
                className={switchLook}
                aria-label="Match summaries"
                checked={summariesOn}
                onCheckedChange={(on) =>
                  void attempt("Couldn’t save your choice.", () =>
                    settings.save({ ...settings.preferences, matchSummaries: on })
                  )
                }
              />
            </Row>
          </Group>
        )}
      </Section>
      <Section title="What CoD2 Unbound contacts">
        <Group>
          <Row
            title="Recording links"
            detail={`Only when you choose Open Recording. The site sees your internet address and the launcher’s site. No cookies or recordings are sent. Sites asked in this tab: ${recordingSites().join(", ") || "none"}.`}
          />
          {contacts({ ...sends, steam: features.steamDownload }).map(({ who, when }) => (
            <div key={who} className="flex min-h-10 items-center gap-3.5 px-5 py-2.25">
              <span className="w-47.5 shrink-0 text-sm">{who}</span>
              <span className="flex-1 text-control leading-help text-muted-foreground">{when}</span>
            </div>
          ))}
        </Group>
        <a
          href={privacyAddress}
          target="_blank"
          rel="noopener noreferrer"
          className="ms-1.5 mbs-2.5 inline-block text-control"
        >
          Read the full privacy notice
        </a>
      </Section>
    </>
  )
}
