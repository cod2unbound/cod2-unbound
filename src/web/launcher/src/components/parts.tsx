import { cn } from "cn"
import { CheckIcon, CircleCheckIcon, TriangleAlertIcon } from "lucide-react"
import { useId } from "react"
import type * as React from "react"

import { keyDecided, keyLooksRight } from "@/lib/key-words.ts"

/* The launcher's own building blocks, drawn as the design system's boards draw them. Each is a thin wrapper over
   Tailwind utilities so every page uses the same row, group, banner and status. */

/** A group of rows: an opaque panel on the page, a well inside glass. */
export function Group({
  className,
  inGlass = false,
  ...props
}: React.ComponentProps<"div"> & { inGlass?: boolean }) {
  return (
    <div
      className={cn(
        "overflow-hidden border [&>*+*]:row-divider",
        inGlass ? "rounded-crate border-input bg-muted" : "rounded-panel border-border bg-card",
        className
      )}
      {...props}
    />
  )
}

/** A row whose words need its whole width: the title beside its controls, everything else under both. */
export function WideRow({
  title,
  controls,
  children,
}: {
  title: string
  controls: React.ReactNode
  children: React.ReactNode
}) {
  return (
    <div className="flex flex-col gap-1.5 px-5 py-2.25">
      <div className="flex flex-wrap items-center justify-between gap-x-3 gap-y-1.5">
        <span className="text-sm text-foreground">{title}</span>
        <span className="flex shrink-0 items-center gap-2">{controls}</span>
      </div>
      {children}
    </div>
  )
}

/** One row: an optional symbol, a title with help under it, and the row's controls at the end. */
export function Row({
  className,
  icon,
  title,
  detail,
  children,
  strong = false,
  tight = false,
  wraps = false,
  ...props
}: Omit<React.ComponentProps<"div">, "title"> & {
  icon?: React.ReactNode
  title?: React.ReactNode
  detail?: React.ReactNode
  strong?: boolean
  tight?: boolean
  /** Puts the control under the words where the row has no room for both. */
  wraps?: boolean
}) {
  return (
    <div
      className={cn(
        "flex min-h-13 items-center gap-3.5 py-2.25",
        wraps && "flex-wrap",
        tight ? "px-4" : "px-5",
        className
      )}
      {...props}
    >
      {icon && (
        <span className="flex size-7.5 shrink-0 items-center justify-center rounded-tile bg-selection text-brand [&_svg]:size-4.25">
          {icon}
        </span>
      )}
      {(title || detail) && (
        <div className={cn("flex min-w-0 flex-1 flex-col gap-0.75", wraps && "basis-56")}>
          {title && <span className={cn("text-sm text-foreground", strong && "font-semibold")}>{title}</span>}
          {detail && <span className="t-help">{detail}</span>}
        </div>
      )}
      {children}
    </div>
  )
}

/** A section of a settings pane: a sentence-case title, its group, and an optional line under it. */
export function Section({
  title,
  heading: Heading = "h3",
  foot,
  children,
  className,
}: {
  title?: string
  /** A pane of a sheet is under its title (h2). A section right under a page's own title is one step higher. */
  heading?: "h2" | "h3"
  foot?: React.ReactNode
  children: React.ReactNode
  className?: string
}) {
  return (
    <section className={className}>
      {title && (
        <Heading className="px-1.5 pbe-2 text-control font-semibold text-muted-foreground">{title}</Heading>
      )}
      {children}
      {foot && <p className="t-help px-1.5 pbs-2">{foot}</p>}
    </section>
  )
}

/** A short state at the end of a row: Complete, Kept, Missing. */
/** Under a typed CD key that is well formed. */
export function KeyLooksRight() {
  return (
    <span role="status" className="flex flex-col gap-1 ps-2">
      <Status>{keyLooksRight}.</Status>
      <span className="t-help">{keyDecided}</span>
    </span>
  )
}

export function Status({
  tone = "ok",
  children,
  className,
  icon = true,
  circle = true,
}: {
  tone?: "ok" | "bad" | "warn" | "none"
  children: React.ReactNode
  className?: string
  icon?: boolean | React.ReactNode
  circle?: boolean
}) {
  const colour = {
    ok: "text-positive",
    bad: "text-negative",
    warn: "text-caution",
    none: "text-muted-foreground",
  }[tone]
  return (
    <span
      className={cn(
        "inline-flex items-center gap-1.5 text-xs font-semibold whitespace-nowrap",
        colour,
        className
      )}
    >
      {icon === true &&
        tone === "ok" &&
        (circle ? (
          <CircleCheckIcon className="size-3.5" aria-hidden />
        ) : (
          <CheckIcon className="size-3.75" strokeWidth={2} aria-hidden />
        ))}
      {icon === true && (tone === "bad" || tone === "warn") && (
        <TriangleAlertIcon className="size-3.75" aria-hidden />
      )}
      {icon !== true && icon !== false && <span className="flex [&_svg]:size-3.5">{icon}</span>}
      {children}
    </span>
  )
}

/** A banner: a tip in gold, or a problem in red. */
export function Banner({
  tone = "plain",
  icon,
  children,
  className,
  ...props
}: React.ComponentProps<"div"> & { tone?: "plain" | "tip" | "bad" | "ok"; icon?: React.ReactNode }) {
  return (
    <div
      className={cn(
        "flex items-start gap-2.5 rounded-banner border px-3.5 py-3 text-control leading-help text-foreground",
        tone === "plain" && "border-input bg-muted",
        tone === "tip" && "border-selection-stroke bg-selection",
        tone === "bad" && "border-negative/55 bg-muted",
        tone === "ok" && "border-positive/45 bg-muted",
        className
      )}
      {...props}
    >
      {icon && (
        <span
          className={cn(
            "mbs-0.25 flex [&_svg]:size-4",
            tone === "tip"
              ? "text-brand"
              : tone === "bad"
                ? "text-negative"
                : tone === "ok"
                  ? "text-positive"
                  : "text-muted-foreground"
          )}
        >
          {icon}
        </span>
      )}
      <div className="min-w-0 flex-1">{children}</div>
    </div>
  )
}

/** An empty state: a stencil heading, a sentence and an action. */
export function Empty({
  title,
  children,
  className,
}: {
  title?: string
  children?: React.ReactNode
  className?: string
}) {
  return (
    <div className={cn("flex flex-col items-center gap-2.5 px-5 py-17.5 text-center", className)}>
      {title && (
        <span className="font-stencil text-empty font-extrabold tracking-empty text-chip-icon uppercase">
          {title}
        </span>
      )}
      {children}
    </div>
  )
}

/** The app mark, with the drop shadow the boards give it. */
const markShadows = {
  24: "",
  44: "drop-shadow-start",
  52: "drop-shadow-about",
  56: "drop-shadow-dialog",
  96: "drop-shadow-phone",
  112: "drop-shadow-settings",
  124: "drop-shadow-welcome",
}

export function Mark({ size, className }: { size: 24 | 44 | 52 | 56 | 96 | 112 | 124; className?: string }) {
  return (
    <img
      src="mark.svg"
      width={size}
      height={size}
      alt=""
      className={cn("block shrink-0", markShadows[size], className)}
    />
  )
}

const kinds = {
  desert: {
    sky1: "#1e2a2c",
    sky2: "#c58a4c",
    sun: "#f2c67a",
    sunOpacity: 0.9,
    ground: "#3e3121",
    ink: "#17130d",
    skyline:
      "M0 90 H14 V78 H26 V84 H38 V72 H52 V82 H60 V68 H63 V52 H67 V68 H70 V80 H86 V74 H100 V86 H112 V76 H128 V84 H144 V78 H160 V120 H0Z",
  },
  village: {
    sky1: "#3c4a52",
    sky2: "#9aa69f",
    sun: "#e8e4d6",
    sunOpacity: 0.35,
    ground: "#33402a",
    ink: "#1a1e16",
    skyline:
      "M0 86 L10 78 L20 86 V84 H24 L34 74 L44 84 H50 V72 L56 64 L62 72 V84 H70 L72 62 L74 44 L76 62 L78 84 H90 L100 76 L110 84 H120 L128 78 L136 84 H160 V120 H0Z",
  },
  winter: {
    sky1: "#5d6873",
    sky2: "#c9cdd0",
    sun: "#ffffff",
    sunOpacity: 0.25,
    ground: "#d6dade",
    ink: "#23272b",
    skyline:
      "M0 88 H10 V72 L14 76 L18 70 V88 H28 V66 H34 L36 70 L40 64 V88 H52 V76 H60 V70 L64 74 V88 H78 V62 L82 66 L86 60 V88 H100 V74 H112 V88 H124 V68 L128 72 V88 H140 V78 H160 V120 H0Z",
  },
} as const

const heroes = {
  dusk: {
    s0: "#0a1214",
    s1: "#1b2826",
    s2: "#4c3f27",
    s3: "#9c6733",
    s4: "#c88846",
    sun: "#f6cf86",
    disc: "#f1c47d",
    dune1: "#3a2f1f",
    dune2: "#251e14",
    ink: "#15120c",
    lamp: "#e9b45f",
    front: "#0a0907",
  },
  day: {
    s0: "#b9c7c2",
    s1: "#d2d6c2",
    s2: "#e6d7ae",
    s3: "#ecc98c",
    s4: "#e9bd78",
    sun: "#fff3cf",
    disc: "#fff0c4",
    dune1: "#c9ab72",
    dune2: "#b0935f",
    ink: "#5a4a2c",
    lamp: "#7a6233",
    front: "#8f7648",
  },
} as const

export type SceneKind = keyof typeof kinds

/** A drawn stand-in for a map's loading screen, filled to its frame from the centre. */
export function Scene({ kind, className }: { kind: SceneKind; className?: string }) {
  const id = useId()
  const c = kinds[kind] ?? kinds.desert
  return (
    <svg
      viewBox="0 0 160 120"
      preserveAspectRatio="xMidYMid slice"
      aria-hidden
      className={cn("block size-full", className)}
    >
      <defs>
        <linearGradient id={id + "g"} x1="0" y1="0" x2="0" y2="1">
          <stop offset="0" stopColor={c.sky1} />
          <stop offset="1" stopColor={c.sky2} />
        </linearGradient>
        <radialGradient id={id + "s"} cx="0.5" cy="0.5" r="0.5">
          <stop offset="0" stopColor={c.sun} stopOpacity="0.6" />
          <stop offset="1" stopColor={c.sun} stopOpacity="0" />
        </radialGradient>
      </defs>
      <rect width="160" height="120" fill={`url(#${CSS.escape(id)}g)`} />
      <circle cx="118" cy="56" r="30" fill={`url(#${CSS.escape(id)}s)`} />
      <circle cx="118" cy="56" r="9" fill={c.sun} opacity={c.sunOpacity} />
      <rect y="86" width="160" height="34" fill={c.ground} />
      <path d={c.skyline} fill={c.ink} />
    </svg>
  )
}

/** The wide hero picture behind Home and setup: dusk in the dark theme, day in the light one. */
export function HeroScene({ tone, className }: { tone: "dusk" | "day"; className?: string }) {
  const id = useId()
  const ref = (suffix: string) => `url(#${CSS.escape(id)}${suffix})`
  const h = heroes[tone]
  return (
    <svg
      viewBox="0 0 1440 620"
      preserveAspectRatio="xMidYMid slice"
      aria-hidden
      className={cn("block size-full", className)}
    >
      <defs>
        <linearGradient id={id + "g"} x1="0" y1="0" x2="0" y2="1">
          <stop offset="0" stopColor={h.s0} />
          <stop offset="0.34" stopColor={h.s1} />
          <stop offset="0.6" stopColor={h.s2} />
          <stop offset="0.78" stopColor={h.s3} />
          <stop offset="0.9" stopColor={h.s4} />
        </linearGradient>
        <radialGradient id={id + "s"} cx="0.5" cy="0.5" r="0.5">
          <stop offset="0" stopColor={h.sun} stopOpacity="0.75" />
          <stop offset="1" stopColor={h.sun} stopOpacity="0" />
        </radialGradient>
        <filter id={id + "f"} x="0" y="0" width="100%" height="100%">
          <feTurbulence type="fractalNoise" baseFrequency="0.9" numOctaves={2} stitchTiles="stitch" />
          <feColorMatrix type="saturate" values="0" />
        </filter>
      </defs>
      <rect width="1440" height="620" fill={ref("g")} />
      <circle cx="1252" cy="262" r="170" fill={ref("s")} />
      <circle cx="1252" cy="262" r="40" fill={h.disc} opacity="0.92" />
      <path d="M0 438 Q 210 400 430 424 T 870 408 T 1440 420 V620 H0Z" fill={h.dune1} opacity="0.6" />
      <path d="M0 476 Q 270 450 540 466 T 1060 452 T 1440 462 V620 H0Z" fill={h.dune2} opacity="0.85" />
      <g fill={h.ink}>
        <rect x="610" y="444" width="72" height="80" />
        <rect x="682" y="420" width="58" height="104" />
        <rect x="740" y="434" width="92" height="90" />
        <rect x="832" y="404" width="50" height="120" />
        <rect x="882" y="428" width="112" height="96" />
        <rect x="994" y="398" width="66" height="126" />
        <rect x="1060" y="304" width="22" height="220" />
        <rect x="1054" y="296" width="34" height="9" />
        <circle cx="1071" cy="288" r="10" />
        <rect x="1070" y="268" width="2" height="12" />
        <rect x="1082" y="422" width="80" height="102" />
        <rect x="1162" y="390" width="58" height="134" />
        <rect x="1220" y="416" width="96" height="108" />
        <rect x="1316" y="400" width="60" height="124" />
        <rect x="1376" y="432" width="64" height="92" />
        <path d="M760 434 a14 14 0 0 1 28 0 Z" />
        <path d="M1236 416 a16 16 0 0 1 32 0 Z" />
      </g>
      <g fill={h.lamp} opacity="0.85">
        <rect x="704" y="444" width="6" height="9" />
        <rect x="772" y="456" width="6" height="9" />
        <rect x="904" y="446" width="6" height="9" />
        <rect x="1012" y="414" width="6" height="9" />
        <rect x="1100" y="440" width="6" height="9" />
        <rect x="1180" y="406" width="6" height="9" />
        <rect x="1250" y="440" width="6" height="9" />
        <rect x="1334" y="416" width="6" height="9" />
      </g>
      <path
        d="M583 478 C 578 430 584 392 598 352"
        stroke={h.ink}
        strokeWidth="7"
        fill="none"
        strokeLinecap="round"
      />
      <g fill="none" stroke={h.ink} strokeWidth="5" strokeLinecap="round">
        <path d="M598 352 C 570 340 548 346 528 362" />
        <path d="M598 352 C 584 326 560 316 538 318" />
        <path d="M598 352 C 612 324 638 316 660 322" />
        <path d="M598 352 C 628 344 652 352 668 370" />
        <path d="M598 352 C 600 330 596 312 586 300" />
      </g>
      <path
        d="M0 566 L 110 552 L 170 560 L 290 542 L 372 556 L 470 548 L 540 566 L 640 560 L 760 574 L 900 566 L 1040 578 L 1200 570 L 1440 580 V620 H0Z"
        fill={h.front}
      />
      <rect width="1440" height="620" filter={ref("f")} opacity="0.12" className="mix-blend-overlay" />
    </svg>
  )
}

/** A name with the game's colour codes, ^1 to ^6 drawn in the palette's game colours. */
const gameColours = [
  "",
  "text-game-red",
  "text-game-green",
  "text-game-yellow",
  "text-game-blue",
  "text-game-cyan",
  "text-game-violet",
]
export function GameName({
  runs,
  className,
}: {
  runs: Array<{ text: string; colour: number }>
  className?: string
}) {
  return (
    <span className={className}>
      {runs.map((run, index) => (
        <span key={index} className={gameColours[run.colour] || undefined}>
          {run.text}
        </span>
      ))}
    </span>
  )
}
