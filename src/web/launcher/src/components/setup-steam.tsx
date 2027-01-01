import {
  ChevronDownIcon,
  CircleCheckIcon,
  DownloadIcon,
  FolderIcon,
  GlobeIcon,
  LockIcon,
  RefreshCwIcon,
  ServerIcon,
  ShieldCheckIcon,
  Trash2Icon,
  TriangleAlertIcon,
  UsersIcon,
} from "lucide-react"
import type * as React from "react"

import { Banner, Group, Row, Status } from "@/components/parts"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuGroup,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Progress } from "@/components/ui/progress"
import { qrCode } from "@/core/qr-code.ts"
import { bytes } from "@/lib/game-data.ts"
import { gameSize, steamLanguages } from "@/lib/setup-steam.ts"
import type { SteamSetup, SteamStage, SteamState } from "@/lib/setup-steam.ts"
import { timeLeft } from "@/lib/time-left.ts"

/* The game files step for a player who owns the game on Steam. Every line about the sign-in and the files is a promise:
   tools/web/steam_relay.py and lib/steam-download.ts keep it. */

export const steamHeads: Readonly<Record<`steam-${SteamStage}`, [string, string]>> = {
  "steam-offer": [
    "Download your copy from Steam",
    "For players who own Call of Duty 2 on Steam. You sign in on your phone, and the game’s files come from Steam into this browser.",
  ],
  "steam-code": [
    "Sign in with the Steam app",
    "Scan the code with your phone. Nothing about your account is typed here.",
  ],
  "steam-downloading": [
    "Downloading Call of Duty 2",
    "From Steam into this browser’s storage on this computer.",
  ],
  "steam-stopped": ["The download stopped", "Nothing is lost. Go on whenever you like."],
  "steam-full": ["Downloads are full right now", "Nothing was started, and you are not signed in to Steam."],
  "steam-another": [
    "A download is running already",
    "Nothing was started here, and you are not signed in to Steam.",
  ],
  "steam-cancelled": ["The sign-in was cancelled", "Nothing was downloaded. You can try again."],
  "steam-expired": ["The sign-in took too long", "Nothing was downloaded. You can try again."],
  "steam-notOwned": ["This account doesn’t have the game", "Steam was asked for Call of Duty 2 and said no."],
  "steam-unreachable": ["Steam can’t be reached", "Nothing was downloaded. You can try again."],
}

const how = [
  [
    ShieldCheckIcon,
    "You sign in on your phone",
    "A QR code for the Steam app. Your Steam name and password are never typed on this page.",
  ],
  [
    LockIcon,
    "Sealed on the way",
    "Steam doesn’t answer web pages, so the sign-in goes through our server. It is sealed between this page and Steam; our server only passes it on and can’t read it.",
  ],
  [
    ServerIcon,
    "Checked on this computer",
    "The game’s files come through our server too, which keeps none of them. This page checks every one of them here.",
  ],
  [
    Trash2Icon,
    "Signed out of Steam before the files start",
    "The sign-in is removed then. Nothing about your Steam account stays in this browser.",
  ],
] as const

const amount = ({ done, total }: { readonly done: number; readonly total: number }): string =>
  `${bytes(done)} of ${bytes(total)}`

/** The row under the folder: the offer, or the rest of a download that was left. */
export function SteamOffer({
  steam,
  state: { unfinished },
  disabled,
}: {
  steam: SteamSetup
  state: SteamState
  disabled: boolean
}) {
  return (
    <Group inGlass>
      <Row
        tight
        strong
        icon={<DownloadIcon aria-hidden />}
        title={
          unfinished ? "Your Steam download isn’t finished" : "Own it on Steam, but not installed anywhere?"
        }
        detail={
          unfinished
            ? `${amount(unfinished)} is here and stays; only the rest is fetched.`
            : "CoD2 Unbound can download your copy into this browser. About 3.7 GB."
        }
      >
        <Button disabled={disabled} onClick={() => steam.open()}>
          {unfinished ? "Finish the Download…" : "Download from Steam…"}
        </Button>
      </Row>
    </Group>
  )
}

/** Said wherever this try ended, when Steam didn't answer the sign-out. */
function SignOutNote({ signedOut }: { signedOut: boolean | null }) {
  if (signedOut !== false) {
    return null
  }
  return (
    <Banner tone="tip" role="status" icon={<LockIcon aria-hidden />}>
      The sign-in was removed from this browser, but Steam didn’t confirm that it is over. You can end it
      yourself in your Steam account, under Authorized Devices.
    </Banner>
  )
}

function Problem({
  title,
  children,
  tone = "bad",
  icon = <TriangleAlertIcon aria-hidden />,
}: {
  title: string
  children: React.ReactNode
  tone?: "bad" | "tip"
  icon?: React.ReactNode
}) {
  return (
    <Banner tone={tone} role={tone === "bad" ? "alert" : "status"} icon={icon}>
      <span className="flex flex-col gap-1">
        <span className="font-semibold">{title}</span>
        <span className="text-muted-foreground">{children}</span>
      </span>
    </Banner>
  )
}

function Again({
  steam,
  state,
  label,
  children,
}: {
  steam: SteamSetup
  state: SteamState
  label: string
  children?: React.ReactNode
}) {
  return (
    <div className="flex flex-wrap items-center gap-2">
      <Button size="md" disabled={state.busy} onClick={() => void steam.start()}>
        {label}
      </Button>
      <Button size="md" disabled={state.busy} onClick={() => steam.leave()}>
        Choose Folder Instead…
      </Button>
      {children}
    </div>
  )
}

export function SteamScreen({ steam, state }: { steam: SteamSetup; state: SteamState }) {
  const { stage, signedOut } = state
  const again = (label: string, children?: React.ReactNode) => (
    <Again steam={steam} state={state} label={label}>
      {children}
    </Again>
  )
  switch (stage) {
    case "offer":
      return (
        <>
          <SignOutNote signedOut={signedOut} />
          <Offer steam={steam} state={state} />
        </>
      )
    case "code":
      return <Code state={state} />
    case "downloading":
      return <Downloading state={state} />
    case "stopped":
      return (
        <>
          <Problem
            title={
              state.unfinished
                ? `The download stopped at ${amount(state.unfinished)}`
                : "The download stopped"
            }
          >
            {state.reason === "room" && "This computer ran out of free space. Free some space first. "}
            {state.reason === "storage" &&
              "This browser couldn’t save a file. A private window may not keep files this large. "}
            What is downloaded stays in this browser. Resume fetches only the rest, now or another day.
          </Problem>
          {again("Resume")}
          <SignOutNote signedOut={signedOut} />
          <span className="t-help ps-2">
            Resume shows a new code to scan, because your Steam sign-in is not kept between tries.
          </span>
        </>
      )
    case "full":
      return (
        <>
          <Problem
            tone="tip"
            icon={<UsersIcon aria-hidden />}
            title="Too many people are downloading right now"
          >
            CoD2 Unbound carries only some downloads at once, so that people in a game aren’t slowed down. Try
            again in a while.
          </Problem>
          {again("Try Again")}
          <span className="t-help ps-2">Your own game folder works at any time, and needs no download.</span>
        </>
      )
    case "another":
      return (
        <>
          <Problem tone="tip" icon={<DownloadIcon aria-hidden />} title="Only one download at a time">
            One already runs in another tab or browser, or for somebody else on your internet connection. Try
            again when it is done.
          </Problem>
          {again("Try Again")}
          <span className="t-help ps-2">Your own game folder works at any time, and needs no download.</span>
        </>
      )
    case "cancelled":
      return (
        <>
          <Problem title="The sign-in was cancelled on your phone">
            You are not signed in, and nothing was downloaded. A new code starts the sign-in again.
          </Problem>
          {again("Show New Code")}
        </>
      )
    case "expired":
      return (
        <>
          <Problem title="Nobody approved the sign-in in time">
            You are not signed in, and nothing was downloaded. A new code starts the sign-in again.
          </Problem>
          {again("Show New Code")}
        </>
      )
    case "notOwned":
      return (
        <>
          <Problem title="Steam says this account doesn’t have Call of Duty 2">
            Sign in with the account that bought it. If your copy came on a disc or from another shop, use its
            folder instead.
          </Problem>
          {again(
            "Use Another Account",
            <a
              className="ms-auto text-control"
              href="https://store.steampowered.com/app/2630/Call_of_Duty_2/"
              target="_blank"
              rel="noopener noreferrer"
            >
              Call of Duty 2 on Steam
            </a>
          )}
          <SignOutNote signedOut={signedOut} />
        </>
      )
    case "unreachable":
      return (
        <>
          <Problem title="The connection to Steam didn’t work">
            Steam may be down for a moment, or our server can’t get through to it. Try again in a while.
          </Problem>
          {again("Try Again")}
          <SignOutNote signedOut={signedOut} />
          <span className="t-help ps-2">Your own game folder works at any time, and needs no download.</span>
        </>
      )
    case null:
      return null
  }
}

function Offer({ steam, state }: { steam: SteamSetup; state: SteamState }) {
  const { language, short, busy } = state
  const label = steamLanguages.find(({ value }) => value === language)?.label
  return (
    <>
      <Group inGlass>
        <Row
          tight
          strong
          icon={<DownloadIcon aria-hidden />}
          title="Call of Duty 2"
          detail="The game’s files · 3.7 GB, into this browser’s storage on this computer"
        />
        <Row
          tight
          strong
          icon={<GlobeIcon aria-hidden />}
          title="Language"
          detail="Voices and text. Steam has English, French, German, Italian and Spanish."
        >
          <DropdownMenu>
            <DropdownMenuTrigger
              disabled={busy}
              render={<Button className="pe-2.5" />}
              aria-label={`Language: ${label}`}
            >
              {label}
              <ChevronDownIcon aria-hidden className="text-muted-foreground" />
            </DropdownMenuTrigger>
            <DropdownMenuContent align="end">
              <DropdownMenuGroup aria-label="Language">
                <DropdownMenuRadioGroup
                  value={language}
                  onValueChange={(next) => {
                    const picked = steamLanguages.find(({ value }) => value === next)
                    if (picked) {
                      steam.choose(picked.value)
                    }
                  }}
                >
                  {steamLanguages.map(({ value, label: name }) => (
                    <DropdownMenuRadioItem key={value} value={value} closeOnClick>
                      {name}
                    </DropdownMenuRadioItem>
                  ))}
                </DropdownMenuRadioGroup>
              </DropdownMenuGroup>
            </DropdownMenuContent>
          </DropdownMenu>
        </Row>
      </Group>
      <Group inGlass>
        {how.map(([Icon, title, detail]) => (
          <Row key={title} tight strong icon={<Icon aria-hidden />} title={title} detail={detail} />
        ))}
      </Group>
      {short && (
        <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />}>
          <span className="flex items-center gap-3">
            <span className="flex flex-1 flex-col gap-1">
              <span className="font-semibold">Not enough room in this browser</span>
              <span className="text-muted-foreground">
                {short.need < gameSize ? "The rest of the game" : "The game"} needs {bytes(short.need)} and
                this browser can give this site {bytes(short.room)}. Nothing was downloaded. Free some space
                on this computer, then try again.
              </span>
            </span>
            <Button disabled={busy} onClick={() => void steam.start()}>
              Try Again
            </Button>
          </span>
        </Banner>
      )}
      <span role="status" className="t-help ps-2">
        {busy ? "Looking for room and a free place…" : "Steam only lets an account download games it owns."}
      </span>
    </>
  )
}

/** The code, always dark on white: that is what a phone's camera reads. */
function QrPicture({ text }: { text: string }) {
  const { size, dark } = qrCode(text)
  const edge = 4
  const path = Array.from(dark, (on, index) =>
    on ? `M${index % size} ${Math.floor(index / size)}h1v1h-1z` : ""
  ).join("")
  return (
    <svg
      role="img"
      aria-label="QR code for the Steam app"
      viewBox={`${-edge} ${-edge} ${size + 2 * edge} ${size + 2 * edge}`}
      shapeRendering="crispEdges"
      className="size-58 rounded-crate"
    >
      <rect x={-edge} y={-edge} width="100%" height="100%" fill="#ffffff" />
      <path d={path} fill="#14150f" />
    </svg>
  )
}

function Code({ state: { code, approved } }: { state: SteamState }) {
  return (
    <>
      <div className="flex items-center gap-7 p-2 max-sm:flex-col">
        <div className="flex size-58 shrink-0 items-center justify-center">
          {code ? <QrPicture text={code} /> : <span className="t-help">Getting a code…</span>}
        </div>
        <div className="flex min-w-0 flex-1 flex-col gap-3.5">
          <ol className="m-0 flex list-decimal flex-col gap-2.5 ps-5 text-sm leading-copy">
            <li>
              Open the <span className="font-semibold">Steam</span> app on your phone.
            </li>
            <li>
              Tap the shield at the bottom, then <span className="font-semibold">Scan a QR Code</span>.
            </li>
            <li>Point it at this code and approve the sign-in.</li>
          </ol>
          <span role="status">
            {approved ? (
              <Status>Approved. Asking Steam for the game…</Status>
            ) : (
              <Status tone="none" icon={<RefreshCwIcon aria-hidden />}>
                {code ? "Waiting for you to approve on your phone…" : "Asking Steam for a code…"}
              </Status>
            )}
          </span>
          <span className="t-help">
            The code renews itself every little while. Steam may show the place of our server instead of
            yours.
          </span>
        </div>
      </div>
      <span className="t-help flex items-start gap-2 ps-2">
        <LockIcon aria-hidden className="mbs-0.5 size-3.25 shrink-0" />
        No Steam name or password is typed on this page. The sign-in is sealed between this page and Steam;
        our server only passes it on and can’t read it. You are signed out before the files start.
      </span>
    </>
  )
}

function Downloading({ state: { progress, language, signedOut } }: { state: SteamState }) {
  if (!progress) {
    return null
  }
  const { done, total, file, left } = progress
  const whole = done === total
  return (
    <>
      <div className="flex flex-col gap-2.5 p-2">
        <div className="flex items-center justify-between gap-3">
          <span className="text-sm font-semibold">
            Call of Duty 2 · {steamLanguages.find(({ value }) => value === language)?.label}
          </span>
          <span className="text-control text-muted-foreground tabular-nums">
            {amount(progress)}
            {left !== null && !whole && ` · ${timeLeft(left)}`}
          </span>
        </div>
        <Progress
          value={Math.round((100 * done) / total)}
          aria-label={`Downloading Call of Duty 2, ${amount(progress)}`}
        />
        <span className="t-help truncate font-mono">{file}</span>
      </div>
      <Group inGlass>
        <Row tight strong title="Steam sign-in">
          <Status>{signedOut ? "Approved, and signed out again" : "Approved on your phone"}</Status>
        </Row>
        <Row tight strong title="Game files">
          {whole ? (
            <Status>Here</Status>
          ) : (
            <Status tone="none" icon={<DownloadIcon aria-hidden />}>
              Downloading
            </Status>
          )}
        </Row>
        <Row tight strong title="Check every file">
          <Status tone="none" icon={<RefreshCwIcon aria-hidden />}>
            As each one arrives
          </Status>
        </Row>
      </Group>
      <SignOutNote signedOut={signedOut} />
      <span className="t-help ps-2">
        Keep this tab open. If you stop, what is downloaded stays, and the next try picks up from there.
      </span>
    </>
  )
}

export function SteamDone({
  words,
  state: { signedOut },
  children,
}: {
  words: { card: string; note: string }
  state: SteamState
  children?: React.ReactNode
}) {
  return (
    <>
      <Group inGlass>
        <Row tight strong icon={<FolderIcon aria-hidden />} title={words.card} detail={words.note}>
          {signedOut === null ? (
            children
          ) : (
            <Status icon={<CircleCheckIcon aria-hidden />}>Every file checked</Status>
          )}
        </Row>
        {signedOut && (
          <Row
            tight
            icon={<LockIcon aria-hidden />}
            detail="Signed out of Steam. The sign-in was removed from this browser."
          />
        )}
      </Group>
      <SignOutNote signedOut={signedOut} />
      <span className="t-help ps-2">
        Your CD key is in Steam: right-click the game, then Manage › CD keys. The next step asks for it.
      </span>
    </>
  )
}
