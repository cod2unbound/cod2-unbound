// Settings › About › Acknowledgements: what this version ships that others made, with each licence in full. The page's
// own parts come from the packages the page is built from, the engine's from the notices in its sources.
import stencil from "../../../../../launcher/Resources/Fonts/OFL-BigShouldersStencilDisplay.txt?raw"
import courier from "../../../../../launcher/Resources/Fonts/OFL-CourierPrime.txt?raw"
import unbound from "../../../../../LICENSE?raw"
import minimp3 from "../../../../../third_party/minimp3/LICENSE?raw"
import standardSchema from "../../node_modules/.pnpm/node_modules/@standard-schema/utils/LICENSE?raw"
import floating from "../../node_modules/.pnpm/node_modules/@floating-ui/core/LICENSE?raw"
import clsx from "../../node_modules/.pnpm/node_modules/clsx/license?raw"
import resolvers from "../../node_modules/@hookform/resolvers/LICENSE?raw"
import baseUi from "../../node_modules/@base-ui/react/LICENSE?raw"
import variance from "../../node_modules/class-variance-authority/LICENSE?raw"
import cn from "../../node_modules/cn/LICENSE?raw"
import lucide from "../../node_modules/lucide-react/LICENSE?raw"
import react from "../../node_modules/react/LICENSE?raw"
import hookForm from "../../node_modules/react-hook-form/LICENSE?raw"
import shadcn from "../../node_modules/shadcn/LICENSE.md?raw"
import tailwind from "../../node_modules/tailwindcss/LICENSE?raw"
import animate from "../../node_modules/tw-animate-css/LICENSE?raw"
import zod from "../../node_modules/zod/LICENSE?raw"
import jpeg from "../licences/jpeg.txt?raw"
import sdl from "../licences/sdl.txt?raw"
import speex from "../licences/speex.txt?raw"
import zlib from "../licences/zlib.txt?raw"

export interface Acknowledgement {
  readonly name: string
  readonly author: string
  readonly licence: string
  /** What it does here, in a few words. */
  readonly role: string
  readonly text: string
}

export const acknowledgements: ReadonlyArray<Acknowledgement> = [
  {
    name: "opencod2",
    author: "The opencod2 authors",
    licence: "No licence",
    role: "The reconstructed engine CoD2 Unbound is built on.",
    text: "The opencod2 code declares no licence and remains under its authors’ rights. Existing third-party copyright and licence notices continue to apply.",
  },
  {
    name: "SDL 2",
    author: "Sam Lantinga and contributors",
    licence: "Zlib",
    role: "Window, input and sound for the game.",
    text: sdl,
  },
  {
    name: "Speex",
    author: "Xiph.Org Foundation",
    licence: "BSD-3-Clause",
    role: "The voice codec inside the game.",
    text: speex,
  },
  {
    name: "zlib",
    author: "Jean-loup Gailly and Mark Adler",
    licence: "Zlib",
    role: "Opens the game’s archives.",
    text: zlib,
  },
  {
    name: "libjpeg",
    author: "Independent JPEG Group",
    licence: "IJG",
    role: "The game’s pictures. This software is based in part on the work of the Independent JPEG Group.",
    text: jpeg,
  },
  {
    name: "minimp3",
    author: "The minimp3 authors",
    licence: "CC0-1.0",
    role: "Plays the game’s music.",
    text: minimp3,
  },
  {
    name: "React",
    author: "Meta Platforms and contributors",
    licence: "MIT",
    role: "Draws these pages.",
    text: react,
  },
  {
    name: "Base UI",
    author: "MUI and contributors",
    licence: "MIT",
    role: "Dialogs, menus and switches.",
    text: baseUi,
  },
  {
    name: "Floating UI",
    author: "Floating UI contributors",
    licence: "MIT",
    role: "Places menus and tips.",
    text: floating,
  },
  {
    name: "shadcn/ui",
    author: "shadcn",
    licence: "MIT",
    role: "The parts these pages started from.",
    text: shadcn,
  },
  { name: "cn", author: "shadcn", licence: "MIT", role: "Puts styles together.", text: cn },
  {
    name: "class-variance-authority",
    author: "Joe Bell",
    licence: "Apache-2.0",
    role: "Styles of the buttons.",
    text: variance,
  },
  { name: "clsx", author: "Luke Edwards", licence: "MIT", role: "Puts styles together.", text: clsx },
  {
    name: "React Hook Form",
    author: "Bill Luo and contributors",
    licence: "MIT",
    role: "The form of Report a Problem.",
    text: `${hookForm}\n\n${resolvers}`,
  },
  {
    name: "Zod",
    author: "Colin McDonnell",
    licence: "MIT",
    role: "Checks a report before it is sent.",
    text: zod,
  },
  {
    name: "Standard Schema",
    author: "Fabian Hiller",
    licence: "MIT",
    role: "Joins the form to its checks.",
    text: standardSchema,
  },
  {
    name: "Tailwind CSS",
    author: "Tailwind Labs",
    licence: "MIT",
    role: "The styles of these pages.",
    text: tailwind,
  },
  {
    name: "tw-animate-css",
    author: "Wombosvideo",
    licence: "MIT",
    role: "How things appear and go.",
    text: animate,
  },
  { name: "Lucide", author: "Lucide contributors", licence: "ISC", role: "The symbols.", text: lucide },
  {
    name: "Big Shoulders Stencil",
    author: "Patric King",
    licence: "OFL-1.1",
    role: "The stencil face.",
    text: stencil,
  },
  {
    name: "Courier Prime",
    author: "Quote-Unquote Apps",
    licence: "OFL-1.1",
    role: "The typewriter face.",
    text: courier,
  },
  {
    name: "CoD2 Unbound",
    author: "CoD2 Unbound contributors",
    licence: "MIT",
    role: "This version’s own work.",
    text: unbound,
  },
]

/** Everything as one text, for Copy All. */
export const acknowledgementsText = (): string =>
  acknowledgements
    .map(({ name, author, licence, text }) => `${name}\n${author} · ${licence}\n\n${text.trim()}\n`)
    .join("\n----------\n\n")
