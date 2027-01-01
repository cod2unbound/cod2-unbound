import { useEffect, useRef, useState } from "react"
import { ConfirmDialog } from "@/components/confirm"
import { readRecordingHeader } from "@/core/recording-facts"
import type { Library } from "@/lib/library"
import { recordingHash, tabHash } from "@/lib/library-route"
import { fetchRecording, recordingLink } from "@/lib/recording-link"
import { RecordingReader } from "@/lib/recording-reader"

export function RecordingLink({ hash, library }: { hash: string; library: Library }) {
  const link = recordingLink(hash)
  const request = useRef<AbortController | null>(null)
  const [busy, setBusy] = useState(false)
  const [failed, setFailed] = useState(!link)
  useEffect(() => () => request.current?.abort(), [])
  const close = async (accepted: boolean) => {
    if (!accepted || !link || failed || busy) {
      request.current?.abort()
      location.replace(tabHash("demos"))
      return
    }
    if (request.current) {
      return
    }
    const controller = (request.current = new AbortController())
    const { signal } = controller
    const reader = new RecordingReader()
    signal.addEventListener("abort", () => reader.close(), { once: true })
    setBusy(true)
    try {
      const file = await fetchRecording(hash, signal)
      signal.throwIfAborted()
      const header = readRecordingHeader(await reader.read(file, true))
      if (signal.aborted || location.hash !== hash) {
        return
      }
      if (!header) {
        throw Error("Unreadable recording")
      }
      const [saved] = await library.add([file])
      if (!signal.aborted && location.hash === hash) {
        location.replace(saved ? recordingHash(saved) : tabHash("demos"))
      }
    } catch {
      if (!signal.aborted) {
        setFailed(true)
      }
    } finally {
      reader.close()
      setBusy(false)
    }
  }
  return (
    <ConfirmDialog
      close={(accepted) => void close(accepted)}
      ask={
        failed || !link
          ? {
              title: "Couldn’t open the recording",
              body: "Use a public HTTPS link to a .dm_1 file. If the site doesn’t allow it, download the file and drop it on Library.",
              action: "Close",
              single: true,
            }
          : busy
            ? {
                title: "Opening recording…",
                body: link.host,
                action: "Cancel",
                single: true,
              }
            : {
                title: "Open this recording?",
                body: `Get “${link.name}” from ${link.host}? This site will see your internet address and the launcher’s site. No cookies or recordings are sent.`,
                action: "Open Recording",
                stacked: true,
                focusCancel: true,
              }
      }
    />
  )
}
