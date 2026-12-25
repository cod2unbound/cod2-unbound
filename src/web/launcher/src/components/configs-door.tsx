import type { Launcher } from "@/app-state"
import { pageDoor } from "@/components/page-door"

export const ConfigsDoor = pageDoor<{ launcher: Launcher }>({
  name: "Configs",
  safe: "Your loadouts are safe in this browser.",
  load: async () => (await import("@/components/configs")).openConfigs(),
})
