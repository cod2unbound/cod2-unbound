import { pageDoor } from "@/components/page-door"

export const ConfigsDoor = pageDoor({
  name: "Configs",
  safe: "Your loadouts are safe in this browser.",
  load: async () => (await import("@/components/configs")).openConfigs(),
})
