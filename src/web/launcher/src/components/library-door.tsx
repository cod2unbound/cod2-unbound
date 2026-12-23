import type { Launcher } from "@/app-state"
import { pageDoor } from "@/components/page-door"
import type { WatchedRecording } from "@/lib/env"

export interface LibraryProps {
  readonly launcher: Launcher
  readonly onWatch: (recording: WatchedRecording) => void
}

export const LibraryDoor = pageDoor<LibraryProps>({
  name: "Library",
  safe: "Your recordings and screenshots are safe in this browser.",
  load: async () => (await import("@/components/library")).LibraryPage,
})
