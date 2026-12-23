import { pageDoor } from "@/components/page-door"

export const LibraryDoor = pageDoor({
  name: "Library",
  safe: "Your recordings and screenshots are safe in this browser.",
  load: async () => (await import("@/components/library")).LibraryPage,
})
