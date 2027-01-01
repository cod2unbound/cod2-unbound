import { cn } from "cn"
import {
  CheckIcon,
  CircleCheckIcon,
  CircleMinusIcon,
  EyeIcon,
  FileTextIcon,
  LockIcon,
  TriangleAlertIcon,
  Undo2Icon,
} from "lucide-react"
import { useEffect, useId, useState } from "react"

import { Segments } from "@/components/configs-parts"
import { Banner, Empty, Status } from "@/components/parts"
import { Badge } from "@/components/ui/badge"
import { Button } from "@/components/ui/button"
import type { ConfigCheckupSuggestion } from "@/core/checkup"
import type { ConfigProfileRead } from "@/core/profile"
import {
  changeText,
  chosenMatch,
  evidenceOf,
  matchTitle,
  matchWhen,
  plain,
  standing,
  tunes,
} from "@/lib/configs-checkup"
import type { Checkup, Dial, Tone } from "@/lib/configs-checkup"
import type { ConfigsData } from "@/lib/configs-data"
import { checkerHash, loadoutHash } from "@/lib/configs-route"
import { rulesetTitle } from "@/lib/configs-settings"
import type { ConfigsView } from "@/lib/configs-view"
import { useStore } from "@/lib/use-store"

/* Check-up of a loadout: four dials, then what could change, each with its reason and what the player would notice. */

const card = "flex shrink-0 flex-col gap-2 rounded-panel border bg-card px-5 py-4"
const icons: Readonly<Record<Tone, React.ReactNode>> = {
  ok: <CircleCheckIcon aria-hidden />,
  warn: <TriangleAlertIcon aria-hidden />,
  bad: <TriangleAlertIcon aria-hidden />,
  none: <CircleMinusIcon aria-hidden />,
}
const fills: Readonly<Record<Tone, string>> = {
  ok: "fill-positive",
  warn: "fill-caution",
  bad: "fill-negative",
  none: "fill-tertiary",
}

export function TuneSwitch({ checkup }: { checkup: Checkup }) {
  const { tune } = useStore(checkup)
  const id = useId()
  return (
    <div className="flex items-center gap-3">
      <span id={id} className="t-sub max-xl:hidden">
        Tune for
      </span>
      <Segments label="Tune for" value={tune} options={tunes} onPick={(value) => checkup.tuneFor(value)} />
    </div>
  )
}

export function CheckupPage({
  checkup,
  view,
  data,
  current,
  running,
  match: asked,
  summariesOn,
  onTurnOn,
}: {
  checkup: Checkup
  view: ConfigsView
  data: ConfigsData
  current: ConfigProfileRead
  running: boolean
  /** The match in the address, or null for the last one. */
  match: string | null
  summariesOn: boolean
  onTurnOn: () => void
}) {
  const { matches, unread } = useStore(checkup)
  const { rules } = useStore(view)
  // A game that ends has written another match.
  useEffect(() => void checkup.readMatches(), [checkup, running])
  const ruleset = rules[current.document.dialect]
  const { match, missing } = chosenMatch(matches, asked)
  const report = checkup.report(current, ruleset, match)
  const found = ruleset === null ? null : data.rules.ruleset(ruleset)
  const title = found ? rulesetTitle(found.title) : ""
  const { status, more, empty } = standing(report, title)
  const applied = checkup.appliedTo(current)
  const hidden = checkup.hiddenIn(current, ruleset).size
  const isLast = match === matches?.[0]
  return (
    <div className="-mx-1 flex min-h-0 flex-1 flex-col gap-3 overflow-y-auto px-1">
      <div className="grid shrink-0 grid-cols-4 gap-3 max-xl:grid-cols-2">
        {checkup.dials(report, current, match, summariesOn).map((dial) => (
          <DialCard key={dial.area} {...dial} />
        ))}
      </div>
      <div className="flex shrink-0 flex-wrap items-center gap-x-5 gap-y-1 px-1 pbe-1 t-help">
        {status && (
          <span className="flex items-center gap-2">
            <Status tone={status.tone} icon={icons[status.tone]} circle={false}>
              {status.title}
            </Status>
            {more && <a href={checkerHash}>Check a Config lists them</a>}
          </span>
        )}
        {unread && (
          <span role="alert">
            Your match summaries couldn’t be read, so nothing here is shown as measured.
          </span>
        )}
        {match && (
          <span className="flex items-center gap-2">
            {missing && "The match you opened is gone, so this is your last one. "}
            Measured in {isLast ? "your last match" : "one match"}: {matchTitle(match)} {matchWhen(match)}. It
            may have used another loadout.
            {!isLast && <a href={loadoutHash(current.profile.id, "checkup")}>Show Last Match</a>}
          </span>
        )}
      </div>

      {!summariesOn && (
        <section aria-label="Match summaries are off" className={cn(card, "flex-row items-center gap-4")}>
          <FileTextIcon aria-hidden className="size-5.5 shrink-0 text-primary" />
          <div className="flex min-w-0 flex-1 flex-col gap-1">
            <h2 className="m-0 text-intro font-panel text-heading">See how your own games ran</h2>
            <p className="t-sub m-0">
              Match summaries record how each game ran: smoothness, ping and pauses. They stay in this
              browser.{" "}
              {match
                ? "They are off, so new matches aren’t added."
                : "Until then, Check-up goes by your settings and the rules alone."}
            </p>
          </div>
          <Button size="md" variant="prominent" onClick={onTurnOn}>
            Turn On Match Summaries
          </Button>
        </section>
      )}
      {report.unresolvedScripts && (
        <Banner icon={<TriangleAlertIcon aria-hidden />} className="shrink-0">
          <b className="font-semibold">Check-up can’t suggest changes for this loadout.</b> Some lines run
          other files or commands that only the game can follow, or can’t be read. Edit as Text in Settings
          shows them.
        </Banner>
      )}

      {applied.map(({ suggestion: { id, title: name }, canUndo }) => (
        <div key={id} role="status" className={cn(card, "flex-row items-center gap-3")}>
          <CheckIcon aria-hidden className="size-4.5 shrink-0 text-positive" />
          <span className="min-w-0 flex-1 text-sm">
            <b className="font-semibold">Applied:</b> {name}. Saved to History.
          </span>
          {canUndo && (
            <Button size="md" disabled={running} onClick={() => void checkup.undo(id)}>
              <Undo2Icon aria-hidden />
              Undo
            </Button>
          )}
        </div>
      ))}
      {report.suggestions.map((suggestion, index) => (
        <SuggestionCard
          key={suggestion.id}
          suggestion={suggestion}
          source={title}
          top={index === 0}
          gold={index === 0 && summariesOn}
          changes={suggestion.changes.map((change) => changeText(change, data, current))}
          running={running}
          onLater={() => checkup.hide(suggestion.id, current, ruleset)}
          onApply={() => void checkup.apply(report, suggestion)}
        />
      ))}
      {report.suggestions.length === 0 && applied.length === 0 && !report.unresolvedScripts && (
        <Empty title={hidden > 0 ? "Nothing else to suggest" : empty.title} className="py-8">
          {hidden === 0 && <p className="t-sub m-0 max-w-120">{empty.text}</p>}
        </Empty>
      )}
      {hidden > 0 && (
        <div className="t-sub flex shrink-0 items-center gap-3 px-1">
          {hidden === 1 ? "1 suggestion" : `${hidden} suggestions`} set aside for now.
          <Button onClick={() => checkup.showAgain(current, ruleset)}>Show Again</Button>
        </div>
      )}

      <footer className="t-help mbs-auto flex shrink-0 flex-wrap items-center gap-x-5 gap-y-1 px-1 pbs-2">
        <span className="flex items-center gap-2">
          <LockIcon aria-hidden className="size-3.25" />
          Locked settings are never suggested.
        </span>
        <span className="flex items-center gap-2">
          <Undo2Icon aria-hidden className="size-3.25" />
          <span>
            Every change can be undone in <a href={loadoutHash(current.profile.id, "history")}>History</a>.
          </span>
        </span>
        <span>
          Want the exact settings?{" "}
          <a href={loadoutHash(current.profile.id)} onClick={() => view.set({ level: "expert" })}>
            Expert
          </a>{" "}
          shows them behind each suggestion.
        </span>
      </footer>
    </div>
  )
}

function DialCard({ label, value, status, tone, text, share }: Dial) {
  return (
    <section aria-label={label} className={card}>
      <h2 className="m-0 text-control font-semibold text-muted-foreground">{label}</h2>
      <span className="text-subhead leading-none font-panel text-heading tabular-nums">
        {value === "—" ? <span aria-label="No value">—</span> : value}
      </span>
      <Status tone={tone} icon={icons[tone]} circle={false}>
        {status}
      </Status>
      <p className="t-help m-0 min-h-8.5 flex-1">{text}</p>
      <svg aria-hidden className="h-2 w-full rounded-sm bg-track">
        {share !== null && <rect width={`${share}%`} height="100%" className={fills[tone]} />}
      </svg>
    </section>
  )
}

function SuggestionCard({
  suggestion,
  source,
  top,
  gold,
  changes,
  running,
  onLater,
  onApply,
}: {
  suggestion: ConfigCheckupSuggestion
  source: string
  top: boolean
  /** Whether its Apply is the one gold button of the page. */
  gold: boolean
  changes: ReadonlyArray<string>
  running: boolean
  onLater: () => void
  onApply: () => void
}) {
  const [showing, setShowing] = useState(false)
  const { title, why, notice } = suggestion
  return (
    <article aria-label={title} className={cn(card, top && "border-selection-stroke")}>
      <div className="flex flex-wrap items-center gap-2">
        <div className="flex min-w-0 flex-1 items-center gap-3">
          <h3 className="t-panel m-0">{title}</h3>
          {top && <Badge variant="accent">Top suggestion</Badge>}
        </div>
        <Button variant="quiet" onClick={onLater}>
          Not Now
        </Button>
        <Button variant="quiet" aria-expanded={showing} onClick={() => setShowing(!showing)}>
          {showing ? "Hide" : "Show Me"}
        </Button>
        <Button size="md" variant={gold ? "prominent" : "default"} disabled={running} onClick={onApply}>
          Apply
        </Button>
      </div>
      <p className="t-sub m-0">{plain(why)}</p>
      <p className="m-0 flex items-start gap-2 text-control leading-help">
        <EyeIcon aria-hidden className="mbs-0.5 size-3.75 shrink-0 text-primary" />
        <span>
          <b className="font-semibold">You’ll notice:</b> {plain(notice)}
        </span>
      </p>
      {showing && (
        <ul
          aria-label="What would change"
          className="m-0 my-1 flex list-disc flex-col gap-1 rounded-control border border-well-stroke bg-well py-3 ps-8 pe-4 text-control tabular-nums"
        >
          {changes.map((change) => (
            <li key={change}>{change}</li>
          ))}
        </ul>
      )}
      <span className="t-help">
        {evidenceOf(suggestion)}
        {source && ` · ${source}`}
      </span>
    </article>
  )
}
