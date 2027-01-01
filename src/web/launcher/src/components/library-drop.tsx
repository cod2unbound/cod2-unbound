import { DownloadIcon } from "lucide-react"
import { useEffect, useEffectEvent, useState } from "react"

/* Recordings dropped anywhere on the Library are added to it. Without this the browser would open the file instead. */

const holdsFiles = (event: DragEvent): boolean => event.dataTransfer?.types.includes("Files") ?? false
const busy = (): boolean => document.querySelector("[role=dialog], [role=alertdialog]") !== null

export function DropToAdd({ onFiles }: { onFiles: (files: ReadonlyArray<File>) => void }) {
  const [over, setOver] = useState(false)
  const drop = useEffectEvent(onFiles)
  useEffect(() => {
    const drag = (event: DragEvent) => {
      if (!holdsFiles(event)) {
        return
      }
      event.preventDefault()
      if (event.dataTransfer) {
        event.dataTransfer.dropEffect = busy() ? "none" : "copy"
      }
      if (!busy()) {
        setOver(true)
      }
    }
    // The pointer left the window, not only one part of it for another.
    const leave = (event: DragEvent) => {
      if (event.relatedTarget === null) {
        setOver(false)
      }
    }
    const finish = (event: DragEvent) => {
      if (!holdsFiles(event)) {
        return
      }
      event.preventDefault()
      setOver(false)
      if (!busy() && event.dataTransfer) {
        drop([...event.dataTransfer.files])
      }
    }
    addEventListener("dragenter", drag)
    addEventListener("dragover", drag)
    addEventListener("dragleave", leave)
    addEventListener("drop", finish)
    return () => {
      removeEventListener("dragenter", drag)
      removeEventListener("dragover", drag)
      removeEventListener("dragleave", leave)
      removeEventListener("drop", finish)
    }
  }, [])
  if (!over) {
    return null
  }
  return (
    <div className="pointer-events-none fixed inset-0 z-40 flex items-center justify-center bg-scrim">
      <div
        role="status"
        className="flex w-155 flex-col items-center gap-3 rounded-window border-2 border-dashed border-selection-stroke bg-card px-10 py-13.5 text-center max-w-dialog"
      >
        <DownloadIcon aria-hidden className="size-11 text-brand" strokeWidth={1.2} />
        <span className="font-stencil text-page font-extrabold tracking-wider text-heading">DROP TO ADD</span>
        <p className="m-0 max-w-105 t-sub">
          Recordings go to your Library. They are copied into this browser; nothing is uploaded, and your own
          files stay where they are.
        </p>
      </div>
    </div>
  )
}
