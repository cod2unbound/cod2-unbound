import { cn } from "cn"
import { CircleAlertIcon, RefreshCwIcon } from "lucide-react"
import { useEffect, useEffectEvent, useMemo, useRef, useState } from "react"

import { Button } from "@/components/ui/button"
import { latin1 } from "@/core/bytes"
import type { ConfigCatalog } from "@/core/config-catalog"
import type { ConfigDocument } from "@/core/config-document"
import { checkConfigText } from "@/core/text-check"
import { setText } from "@/lib/configs-settings"
import type { Change } from "@/lib/configs-settings"
import { configLines, TextDraft } from "@/lib/configs-text"

/* The whole loadout as text. What is typed is saved when the typing stops, as long as the game can read it. */

const pause = 1200

export function TextEditor({
  profileId,
  saving,
  document,
  catalog,
  disabled,
  changed,
  broken,
  onChange,
}: {
  profileId: string
  saving: boolean
  document: ConfigDocument
  catalog: ConfigCatalog
  disabled: boolean
  /** Settings that differ from the game's defaults, and those that break the rules, by name in lower case. */
  changed: ReadonlySet<string>
  broken: ReadonlySet<string>
  onChange: (change: Change) => Promise<void | null>
}) {
  const saved = useMemo(() => plain(document), [document])
  const [{ draft, failed }, setEdit] = useState<{ draft: TextDraft | null; failed: boolean }>({
    draft: null,
    failed: false,
  })
  const setDraft = (next: TextDraft | null) => setEdit({ draft: next, failed: false })
  const timer = useRef<ReturnType<typeof setTimeout>>(undefined)
  const text = draft?.text ?? saved
  const review = useMemo(
    () => checkConfigText(text, document.dialect, catalog),
    [text, document.dialect, catalog]
  )
  const lines = useMemo(() => configLines(text, review, changed, broken), [text, review, changed, broken])
  const problem = review.issues.find((issue) => issue.blocking) ?? null

  const conflict = draft !== null && !saving && !draft.matches(document)
  const save = async (revision = draft) => {
    clearTimeout(timer.current)
    if (!revision || disabled || !review.canApply || !review.document || (revision === draft && conflict)) {
      return
    }
    const next = review.document
    const written = await revision.save(next, (base) => onChange(setText(next, base, profileId)))
    // A newer revision may be on screen already. Check its base again
    // after the controller publishes the result of this write.
    setEdit((now) =>
      now.draft === revision ? { draft: written ? null : revision, failed: !written } : { ...now }
    )
  }
  const saveLatest = useEffectEvent(save)
  useEffect(() => {
    if (draft === null) {
      return
    }
    timer.current = setTimeout(() => void saveLatest(), pause)
    return () => clearTimeout(timer.current)
  }, [draft])
  // Leaving the page or the text saves what is there.
  useEffect(() => () => void saveLatest(), [])

  return (
    <>
      <div className="grid min-h-0 flex-1 grid-cols-text overflow-auto rounded-well border border-input bg-sunken py-2.5 font-mono text-control leading-6 has-focus-visible:outline-3 has-focus-visible:outline-ring/75 @max-xl/page:min-h-60">
        <ol
          aria-hidden
          className="sticky inset-s-0 z-1 m-0 list-none bg-ground p-0 text-end text-xs leading-6 text-tertiary tabular-nums"
        >
          {lines.map(({ mark }, index) => (
            <li key={index} className="flex h-6 items-center justify-end gap-2 ps-3">
              {index + 1}
              <span className="flex w-3 justify-center">
                {mark === "broken" ? (
                  <CircleAlertIcon className="size-3 text-negative" />
                ) : (
                  mark === "changed" && <span className="size-1.5 rounded-full bg-brand" />
                )}
              </span>
            </li>
          ))}
        </ol>
        <div className="relative w-max min-w-full">
          <pre aria-hidden className="m-0 min-h-6 ps-1 pe-4 font-mono">
            {lines.map(({ runs }, index) => (
              <span key={index} className="block h-6">
                {runs.map(({ text: part, tone, wrong }, place) => (
                  <span
                    key={place}
                    className={cn(
                      tones[tone],
                      wrong && "underline decoration-negative decoration-wavy underline-offset-3"
                    )}
                  >
                    {part}
                  </span>
                ))}
              </span>
            ))}
          </pre>
          <textarea
            aria-label="This loadout as text"
            aria-describedby="config-text-state"
            wrap="off"
            autoCapitalize="off"
            autoComplete="off"
            spellCheck={false}
            readOnly={disabled}
            value={text}
            onChange={(event) => setDraft(new TextDraft(event.target.value, draft ?? document))}
            onBlur={() => void save()}
            className="absolute inset-0 size-full resize-none overflow-hidden border-0 bg-transparent py-0 ps-1 pe-4 font-mono text-control leading-6 whitespace-pre text-transparent caret-foreground outline-none selection:bg-selection-stroke"
          />
        </div>
      </div>
      <div id="config-text-state" role="status" className="m-0 flex shrink-0 items-start gap-2 px-1.5 t-help">
        {conflict ? (
          <div className="flex flex-wrap items-center gap-2">
            <span className="text-negative">
              This loadout changed elsewhere. Your text hasn’t been saved.
            </span>
            <Button onClick={() => setDraft(null)}>Use saved version</Button>
            <Button
              disabled={disabled || !review.canApply}
              onClick={() => {
                const replacement = new TextDraft(text, document)
                setDraft(replacement)
                void save(replacement)
              }}
            >
              Replace saved version
            </Button>
            {problem && (
              <span className="text-negative">
                Line {problem.line}: {problem.message}
              </span>
            )}
          </div>
        ) : problem ? (
          <>
            <CircleAlertIcon aria-hidden className="size-3.5 shrink-0 text-negative" />
            <span>
              <span className="text-negative">
                Not saved. Line {problem.line}: {problem.message}
              </span>{" "}
              Correct it, and the rest is saved with it.
            </span>
          </>
        ) : draft && failed ? (
          <span className="text-negative">Not saved. Leave the text field to try again.</span>
        ) : (
          <>
            <RefreshCwIcon aria-hidden className="size-3.5 shrink-0 text-positive" />
            In sync with the controls as you type. Lines the game won’t accept are underlined.
          </>
        )}
      </div>
    </>
  )
}

const tones = {
  word: "text-foreground",
  quiet: "text-muted-foreground",
  value: "text-brand",
  comment: "text-tertiary italic",
}

/** A text field only knows one kind of line end. */
const plain = ({ bytes }: ConfigDocument): string => latin1(bytes).replaceAll(/\r\n?/g, "\n")
