import { lookup } from "../core/lookup.ts"
import {
  ChartNoAxesColumnIncreasingIcon,
  CircleEllipsisIcon,
  CrosshairIcon,
  EyeIcon,
  GaugeIcon,
  ImageIcon,
  ScanIcon,
  Volume2Icon,
} from "lucide-react"
import type { LucideIcon } from "lucide-react"

/* The groups of settings: their symbols, and what each is for in one sentence. */

const groups = {
  aim: { icon: CrosshairIcon, blurb: "How the game responds to your mouse or trackpad." },
  net: { icon: ChartNoAxesColumnIncreasingIcon, blurb: "How often you and the server talk." },
  vis: { icon: EyeIcon, blurb: "How bright and clear the picture is." },
  hud: { icon: ScanIcon, blurb: "What stays on screen while you play." },
  audio: { icon: Volume2Icon, blurb: "How loud the game is." },
  gfx: { icon: ImageIcon, blurb: "How the world looks." },
  frame: { icon: GaugeIcon, blurb: "How smoothly the game runs, and how high and far you can jump." },
} as const satisfies Readonly<Record<string, { readonly icon: LucideIcon; readonly blurb: string }>>

export const groupIcon = (id: string): LucideIcon => lookup(groups, id)?.icon ?? CircleEllipsisIcon
export const groupBlurb = (id: string): string =>
  lookup(groups, id)?.blurb ?? "Your name, and what the game may download."
