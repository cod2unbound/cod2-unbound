import { LayoutGridIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"

import type { Launcher } from "@/app-state"
import { FolderWord } from "@/components/folder-word"
import { Row, Status } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { cod2xRelease } from "@/core/cod2x-files"
import { cod2xStatus, getCod2xFiles, removeCod2xFiles, takeCod2xFiles } from "@/lib/cod2x-files"
import type { Cod2xStatus } from "@/lib/cod2x-files"
import { useStore } from "@/lib/use-store"
import { wordsOf } from "@/lib/storage-words.ts"

const megabytes = (bytes: number) => (bytes / 1e6).toFixed(1)

/* CoD2x's own menus and icons, which this page can't bring along: fetched or copied only when the player asks. */
export function Cod2xFilesRow({ launcher }: { launcher: Launcher }) {
  const { running } = useStore(launcher.gameTab)
  const [status, setStatus] = useState<Cod2xStatus | null>(null)
  const [work, setWork] = useState("")
  const [said, setSaid] = useState("")
  const task = useRef<AbortController | null>(null)
  const folder = useRef<HTMLInputElement>(null)
  useEffect(() => {
    void launcher.gameTab.look()
    cod2xStatus().then(setStatus, () => setStatus({ installed: false, version: null }))
    // Leaving Settings ends a download, so nothing goes on that can't be seen.
    return () => task.current?.abort()
  }, [launcher])

  const change = async (words: string, action: (signal: AbortSignal) => Promise<void>) => {
    const { signal } = (task.current = new AbortController())
    setWork(words)
    setSaid("")
    try {
      await action(signal)
      launcher.usage.record("setting changed", { setting: "CoD2x menus and icons" })
    } catch (error) {
      setSaid(
        signal.aborted
          ? "Download cancelled. You can try again whenever you’re ready."
          : wordsOf(error, "That didn’t work. Try again.")
      )
    }
    setStatus(await cod2xStatus().catch(() => ({ installed: false, version: null })))
    setWork("")
  }
  const download = () =>
    change("Downloading…", (signal) =>
      getCod2xFiles({
        signal,
        onBytes: (received) =>
          setWork(`Downloading… ${megabytes(received)} of ${megabytes(cod2xRelease.bytes)} MB`),
      })
    )

  return (
    <Row
      icon={<LayoutGridIcon aria-hidden />}
      title="CoD2x menus and icons"
      detail={
        <>
          {COD2_CODX_147
            ? "Get menus, icons, fonts and translations from the CoD2x project ("
            : "CoD2x’s own menus and icons, which can’t ship with this page: download them from the CoD2x project ("}
          {megabytes(cod2xRelease.bytes)} MB) or copy them from a Windows game folder with CoD2x.
          {status && !status.installed && !work && (
            <FolderWord always className="block" lead="Your browser may call the copy an “upload”." />
          )}
          <span role="status" className="block tabular-nums empty:hidden">
            {work ||
              said ||
              (status?.installed
                ? status.version
                  ? `Installed · ${status.version}`
                  : "Installed · from your CoD2x folder"
                : "")}
          </span>
        </>
      }
    >
      <input
        ref={folder}
        type="file"
        {...{ webkitdirectory: "" }}
        hidden
        aria-hidden
        tabIndex={-1}
        onChange={(event) => {
          const files = [...(event.target.files ?? [])]
          event.target.value = ""
          if (files.length > 0) {
            void change("Copying…", () => takeCod2xFiles(files))
          }
        }}
      />
      {work ? (
        work.startsWith("Downloading") && <Button onClick={() => task.current?.abort()}>Cancel</Button>
      ) : status?.installed ? (
        <>
          <Status>Installed</Status>
          <Button disabled={running} onClick={() => void change("Removing…", () => removeCod2xFiles())}>
            Remove
          </Button>
        </>
      ) : (
        status && (
          <>
            <Button disabled={running} onClick={() => folder.current?.click()}>
              Copy From Folder…
            </Button>
            <Button disabled={running} onClick={() => void download()}>
              Download
            </Button>
          </>
        )
      )}
    </Row>
  )
}
