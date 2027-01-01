import { groundTone, heatTone, mapTones, placeNames, presenceWord } from "../core/recording-map.ts"
import type { MapTones, NameWish } from "../core/recording-map.ts"
import { isUpstairs, placeRules } from "../core/recording-places.ts"
import type {
  HeatKind,
  HeatMap,
  MapPlan,
  PartPlaces,
  PlaceIndex,
  PlayerMark,
  Point,
  Side,
  Trailed,
} from "../core/recording-places.ts"

// Draws the map of a recording: the ground on one canvas, which stays as long as the view does, and on another one
// everything that moves. Lengths of marks are points of the screen, so they keep their size when the map grows.

export type Theme = "dark" | "light"

/** What part of the world is on the canvas: the place in its middle, and points of the screen for one unit of the game. */
export interface View {
  readonly x: number
  readonly y: number
  readonly scale: number
}

export interface Size {
  readonly width: number
  readonly height: number
}

export interface Bounds {
  readonly west: number
  readonly east: number
  readonly south: number
  readonly north: number
}

const css = (tone: number): string => `#${tone.toString(16).padStart(6, "0")}`
const toned = (tone: number, cover: number): string =>
  `rgb(${(tone >> 16) & 255} ${(tone >> 8) & 255} ${tone & 255} / ${cover})`
const across = ({ x, scale }: View, { width }: Size, east: number): number => (east - x) * scale + width / 2
const down = ({ y, scale }: View, { height }: Size, north: number): number => (y - north) * scale + height / 2

/** The plan's edges, or without a plan those of all places that are known. */
export function boundsOf(part: PartPlaces, plan: MapPlan | null): Bounds {
  if (plan) {
    return {
      west: plan.left,
      east: plan.left + plan.width * plan.unit,
      south: plan.top - plan.height * plan.unit,
      north: plan.top,
    }
  }
  let [west, east, south, north] = [Infinity, -Infinity, Infinity, -Infinity]
  const take = (x: number, y: number): void => {
    west = Math.min(west, x)
    east = Math.max(east, x)
    south = Math.min(south, y)
    north = Math.max(north, y)
  }
  for (const { x, y } of [...part.players.values(), ...part.flights]) {
    for (const [index, value] of x.entries()) {
      take(value, y[index] ?? 0)
    }
  }
  for (const {
    at: [x, y],
  } of part.marks) {
    take(x, y)
  }
  const edge = 256
  return west > east
    ? { west: -1024, east: 1024, south: -1024, north: 1024 }
    : { west: west - edge, east: east + edge, south: south - edge, north: north + edge }
}

/** All of the map, with a little room around it. */
export function wholeMap({ west, east, south, north }: Bounds, { width, height }: Size): View {
  const room = 24
  const scale = Math.min(
    Math.max(1, width - room) / (east - west),
    Math.max(1, height - room) / (north - south)
  )
  return { x: (west + east) / 2, y: (south + north) / 2, scale }
}

/** Larger or smaller around a point of the canvas, never smaller than the whole map. */
export function zoomed(
  view: View,
  factor: number,
  whole: View,
  size: Size,
  at = { x: size.width / 2, y: size.height / 2 }
): View {
  const scale = Math.min(whole.scale * 16, Math.max(whole.scale, view.scale * factor))
  if (scale === whole.scale) {
    return whole
  }
  const east = view.x + (at.x - size.width / 2) / view.scale,
    north = view.y - (at.y - size.height / 2) / view.scale
  return { x: east - (at.x - size.width / 2) / scale, y: north + (at.y - size.height / 2) / scale, scale }
}

/** Keeps the middle of the view on the map. */
export const moved = (
  view: View,
  right: number,
  below: number,
  { west, east, south, north }: Bounds
): View => ({
  ...view,
  x: Math.min(east, Math.max(west, view.x - right / view.scale)),
  y: Math.min(north, Math.max(south, view.y + below / view.scale)),
})

// ---- The ground --------------------------------------------------------------------------------------------

/** The plan as a picture, one pixel a cell. With `upper` its upper floors stand over a fainter ground. */
export function groundPicture(plan: MapPlan, theme: Theme, upper: boolean): HTMLCanvasElement {
  const canvas = document.createElement("canvas")
  canvas.width = plan.width
  canvas.height = plan.height
  const context = canvas.getContext("2d")
  if (!context) {
    return canvas
  }
  const image = context.createImageData(plan.width, plan.height)
  const tones = Array.from({ length: 256 }, (_, value) => groundTone(value, theme)),
    outside = mapTones[theme].outside
  const channel = (tone: number, shift: number): number => (tone >> shift) & 255
  // The four bytes of each value, so that a large map takes one step a cell.
  const words = new Uint32Array(image.data.buffer)
  const word = (color: (shift: number) => number): number => {
    const bytes = new Uint8Array(4)
    bytes.set([color(16), color(8), color(0), 255])
    return new Uint32Array(bytes.buffer)[0] ?? 0
  }
  const plain = tones.map((tone) => word((shift) => channel(tone, shift)))
  const faint = tones.map((tone) =>
    word((shift) => Math.round(channel(tone, shift) * 0.45 + channel(outside, shift) * 0.55))
  )
  const above = upper ? plan.upstairs : null
  for (let cell = 0; cell < words.length; cell++) {
    const floor = above?.[cell] ?? 0
    words[cell] = (floor > 0 ? plain[floor] : (above ? faint : plain)[plan.ground[cell] ?? 0]) ?? 0
  }
  context.putImageData(image, 0, 0)
  return canvas
}

export function drawGround(
  context: CanvasRenderingContext2D,
  plan: MapPlan | null,
  picture: CanvasImageSource | null,
  view: View,
  size: Size,
  theme: Theme
): void {
  context.fillStyle = css(mapTones[theme].outside)
  context.fillRect(0, 0, size.width, size.height)
  if (plan && picture) {
    const pixels = context.getTransform().a
    context.imageSmoothingEnabled = view.scale * plan.unit * pixels < 3
    context.imageSmoothingQuality = "high"
    context.drawImage(
      picture,
      across(view, size, plan.left),
      down(view, size, plan.top),
      plan.width * plan.unit * view.scale,
      plan.height * plan.unit * view.scale
    )
    return
  }
  // Without a picture a plain grid says how far things are apart.
  context.strokeStyle = theme === "dark" ? toned(0xff_ff_ff, 0.05) : toned(0x50_46_28, 0.1)
  context.lineWidth = 1
  context.beginPath()
  const step = 256
  for (
    let east = Math.ceil((view.x - size.width / 2 / view.scale) / step) * step;
    across(view, size, east) < size.width;
    east += step
  ) {
    const x = Math.round(across(view, size, east)) + 0.5
    context.moveTo(x, 0)
    context.lineTo(x, size.height)
  }
  for (
    let north = Math.floor((view.y + size.height / 2 / view.scale) / step) * step;
    down(view, size, north) < size.height;
    north -= step
  ) {
    const y = Math.round(down(view, size, north)) + 0.5
    context.moveTo(0, y)
    context.lineTo(size.width, y)
  }
  context.stroke()
}

// ---- The marks ---------------------------------------------------------------------------------------------

export interface Moment {
  readonly index: PlaceIndex
  readonly time: number
  readonly names: ReadonlyMap<number, string>
  readonly plan: MapPlan | null
  readonly isUpper: boolean
  readonly hidden: ReadonlySet<number>
  readonly followed: number | null
  /** The one under the pointer. */
  readonly pointed: number | null
}

/** One drawing: where the players are on the canvas, and which names stood above (true) or below their marks. */
export interface Drawing {
  readonly spots: ReadonlyArray<Spot>
  readonly names: ReadonlyMap<number, boolean>
}

/** Where a player's mark is on the canvas, for the pointer. */
export interface Spot {
  readonly player: number
  readonly x: number
  readonly y: number
}

const font = (size: number, weight = 600): string =>
  `${weight} ${size}px -apple-system, BlinkMacSystemFont, "Segoe UI", system-ui, sans-serif`
const toneOf = (tones: MapTones, side: Side): number =>
  side === "allies" ? tones.allies : side === "axis" ? tones.axis : tones.none

/** A name on the map is cut; the list beside it has all of it. */
const longestName = 18
const cut = (name: string): string => {
  const letters = [...name]
  return letters.length > longestName
    ? `${letters
        .slice(0, longestName - 1)
        .join("")
        .trimEnd()}…`
    : name
}

class Pen {
  readonly tones: MapTones
  readonly #context: CanvasRenderingContext2D
  readonly #view: View
  readonly #size: Size

  constructor(context: CanvasRenderingContext2D, view: View, size: Size, theme: Theme) {
    this.#context = context
    this.#view = view
    this.#size = size
    this.tones = mapTones[theme]
    context.lineJoin = "round"
    context.textAlign = "center"
  }

  place([x, y]: Point): [number, number] {
    return [across(this.#view, this.#size, x), down(this.#view, this.#size, y)]
  }

  line(
    points: ReadonlyArray<readonly [number, number]>,
    tone: number,
    width: number,
    cover = 1,
    dash: ReadonlyArray<number> = []
  ): void {
    const context = this.#context
    context.strokeStyle = toned(tone, cover)
    context.lineWidth = width
    context.lineCap = "round"
    context.setLineDash([...dash])
    context.beginPath()
    for (const [x, y] of points) {
      context.lineTo(x, y)
    }
    context.stroke()
    context.setLineDash([])
  }

  cross([x, y]: readonly [number, number], arm: number, tone: number, width: number, cover = 1): void {
    this.line(
      [
        [x - arm, y - arm],
        [x + arm, y + arm],
      ],
      tone,
      width,
      cover
    )
    this.line(
      [
        [x - arm, y + arm],
        [x + arm, y - arm],
      ],
      tone,
      width,
      cover
    )
  }

  dot([x, y]: readonly [number, number], radius: number, tone: number, edge = 0): void {
    const context = this.#context
    context.fillStyle = css(tone)
    context.beginPath()
    context.arc(x, y, radius, 0, 2 * Math.PI)
    if (edge > 0) {
      context.strokeStyle = css(this.tones.halo)
      context.lineWidth = edge * 2
      context.stroke()
    }
    context.fill()
  }

  ring(
    [x, y]: readonly [number, number],
    radius: number,
    tone: number,
    width: number,
    cover = 1,
    dash: ReadonlyArray<number> = []
  ): void {
    const context = this.#context
    context.strokeStyle = toned(tone, cover)
    context.lineWidth = width
    context.setLineDash([...dash])
    context.beginPath()
    context.arc(x, y, radius, 0, 2 * Math.PI)
    context.stroke()
    context.setLineDash([])
  }

  diamond([x, y]: readonly [number, number], radius: number, tone: number, edge: number): void {
    const context = this.#context
    context.beginPath()
    context.moveTo(x, y - radius)
    context.lineTo(x + radius, y)
    context.lineTo(x, y + radius)
    context.lineTo(x - radius, y)
    context.closePath()
    context.strokeStyle = css(this.tones.halo)
    context.lineWidth = edge * 2
    context.stroke()
    context.fillStyle = css(tone)
    context.fill()
  }

  /** Half of a text's width. */
  half(text: string, look: string): number {
    this.#context.font = look
    return this.#context.measureText(text).width / 2
  }

  word(text: string, x: number, y: number, tone: number, look: string): void {
    const context = this.#context
    context.font = look
    context.strokeStyle = css(this.tones.halo)
    context.lineWidth = 3
    context.strokeText(text, x, y)
    context.fillStyle = css(tone)
    context.fillText(text, x, y)
  }

  /** A site's letter, without an edge. */
  letter(text: string, x: number, y: number, tone: number, cover: number): void {
    this.#context.font = font(13, 700)
    this.#context.fillStyle = toned(tone, cover)
    this.#context.fillText(text, x, y)
  }

  faint(cover: number, draw: () => void): void {
    const before = this.#context.globalAlpha
    this.#context.globalAlpha = before * cover
    draw()
    this.#context.globalAlpha = before
  }

  /** A side by its shape as well as by its color. */
  player([x, y]: readonly [number, number], side: Side, isHollow: boolean): void {
    const context = this.#context,
      tone = toneOf(this.tones, side),
      radius = side === "axis" ? 9.6 : 8
    context.beginPath()
    if (side === "axis") {
      context.moveTo(x, y - radius)
      context.lineTo(x + radius, y)
      context.lineTo(x, y + radius)
      context.lineTo(x - radius, y)
      context.closePath()
    } else {
      context.arc(x, y, radius, 0, 2 * Math.PI)
    }
    context.lineWidth = 2
    context.fillStyle = isHollow ? toned(this.tones.halo, 0.55) : css(tone)
    context.fill()
    context.strokeStyle = css(isHollow ? tone : this.tones.halo)
    context.setLineDash(isHollow ? [3.5, 2.5] : [])
    context.stroke()
    context.setLineDash([])
  }

  arrow([x, y]: readonly [number, number], look: number, tone: number): void {
    const context = this.#context
    context.save()
    context.translate(x, y)
    context.rotate((-look * 2 * Math.PI) / 4096)
    context.beginPath()
    context.moveTo(18, 0)
    context.lineTo(7, -7)
    context.lineTo(7, 7)
    context.closePath()
    context.strokeStyle = css(this.tones.halo)
    context.lineWidth = 4
    context.stroke()
    context.fillStyle = css(tone)
    context.fill()
    context.restore()
  }

  /** The older a step, the fainter. */
  trail(pieces: ReadonlyArray<ReadonlyArray<Trailed>>, tone: number): void {
    for (const piece of pieces) {
      let before: Trailed | null = null
      for (const step of piece) {
        if (before) {
          this.line(
            [this.place(before.at), this.place(step.at)],
            tone,
            3,
            0.12 + 0.6 * (1 - Math.min(1, step.ago / placeRules.trail))
          )
        }
        before = step
      }
    }
  }
}

function drawSites(pen: Pen, { index, time }: Pick<Moment, "index" | "time">): void {
  for (const { what, at } of index.marks(time)) {
    if (what === "bomb") {
      continue
    }
    const [x, y] = pen.place(at)
    pen.ring([x, y], 15, pen.tones.site, 1.5, 0.5, [4, 3])
    if (what !== "mark") {
      pen.letter(what === "siteA" ? "A" : "B", x, y + 4.5, pen.tones.site, 0.6)
    }
  }
}

/** Draws one moment. The names keep the places of the drawing before while they fit there. */
export function drawMoment(
  context: CanvasRenderingContext2D,
  moment: Moment,
  view: View,
  size: Size,
  theme: Theme,
  before: Drawing["names"]
): Drawing {
  const { index, time, names, plan, isUpper, hidden, followed, pointed } = moment
  const pen = new Pen(context, view, size, theme),
    { tones } = pen
  context.clearRect(0, 0, size.width, size.height)
  drawSites(pen, moment)

  const shown = index.players(time).filter(({ player }) => !hidden.has(player))
  const dead = shown.filter(({ presence, at }) => presence === "dead" && at !== null)
  for (const { at, side } of dead) {
    if (at) {
      pen.cross(pen.place(at), 5, toneOf(tones, side), 2.4, 0.55)
    }
  }

  const here = shown.flatMap((mark) =>
    mark.at === null || mark.presence === "dead"
      ? []
      : [{ mark, at: mark.at, isAbove: plan !== null && isUpstairs(plan, mark.at) }]
  )
  for (const { mark, isAbove } of here) {
    const draw = (): void => pen.trail(index.trail(mark.player, time), toneOf(tones, mark.side))
    if (isUpper && !isAbove) {
      pen.faint(0.5, draw)
    } else {
      draw()
    }
  }

  const wishes: Array<Named> = []
  for (const { victim, attacker, victimAt, attackerAt } of index.recent(time, placeRules.killLine)) {
    if (victimAt === null || hidden.has(victim)) {
      continue
    }
    const fallen = pen.place(victimAt),
      side = shown.find(({ player }) => player === victim)?.side ?? "none"
    if (attackerAt !== null && attacker !== null && attacker !== victim && !hidden.has(attacker)) {
      const from = pen.place(attackerAt),
        mine = shown.find(({ player }) => player === attacker)?.side ?? "none"
      pen.line([from, fallen], tones.halo, 4, 0.6)
      pen.line([from, fallen], toneOf(tones, mine), 1.8)
    }
    pen.faint(0.75, () => pen.dot(fallen, 11, tones.halo))
    pen.cross(fallen, 5, toneOf(tones, side), 2.4)
    const name = cut(names.get(victim) ?? "Player"),
      look = font(12, 400)
    wishes.push({
      player: victim,
      x: fallen[0],
      y: fallen[1],
      half: pen.half(name, look),
      lines: 1,
      rank: 4,
      name,
      look,
      tone: tones.dim,
      word: "",
      isFaint: false,
    })
  }

  for (const { at, way } of index.flights(time)) {
    for (const piece of way) {
      pen.line(
        piece.map((step) => pen.place(step.at)),
        tones.text,
        1.5,
        0.8,
        [1, 5]
      )
    }
    pen.dot(pen.place(at), 4, tones.text, 1.5)
  }
  for (const { what, at } of index.marks(time)) {
    if (what === "bomb") {
      pen.diamond(pen.place(at), 8, tones.bomb, 1.5)
    }
  }

  const players = here.map(({ mark, at, isAbove }): Drawn => {
    const floor = isUpper === isAbove ? "" : isAbove ? " ↑" : " ↓"
    return {
      mark,
      spot: pen.place(at),
      isFaint: isUpper && !isAbove,
      name: `${cut(names.get(mark.player) ?? "Player")}${floor}`,
      isFollowed: mark.player === followed,
      isRecorder: mark.player === index.part.recorder,
    }
  })
  for (const player of players) {
    pen.faint(player.isFaint ? 0.5 : 1, () => drawPlayer(pen, player))
  }
  for (const {
    mark,
    spot: [x, y],
    isFaint,
    name,
    isFollowed,
    isRecorder,
  } of players) {
    const isSeen = mark.presence === "seen",
      isFirst = isFollowed || mark.player === pointed
    const look = font(12, isFollowed || isRecorder ? 700 : 600)
    // The word is never much wider than a name, and a short name isn't worth measuring it for.
    wishes.push({
      player: mark.player,
      x,
      y,
      half: Math.max(isSeen ? 0 : 24, pen.half(name, look)),
      lines: isSeen ? 1 : 2,
      rank: isFirst ? 0 : isRecorder ? 1 : isSeen ? 2 : 3,
      name,
      look,
      tone: isSeen ? tones.text : tones.dim,
      word: isSeen ? "" : presenceWord(mark),
      isFaint,
    })
  }
  // Names over all marks.
  const placed = placeNames(wishes, before)
  for (const { player, x, y, lines, name, look, tone, word, isFaint } of wishes) {
    const isAbove = placed.get(player)
    if (isAbove === undefined) {
      continue
    }
    const line = isAbove ? y - 17 - 14 * (lines - 1) : y + 25
    pen.faint(isFaint ? 0.5 : 1, () => {
      pen.word(name, x, line, tone, look)
      if (word !== "") {
        pen.word(word, x, line + 14, tone, font(11, 400))
      }
    })
  }
  return { spots: players.map(({ mark, spot: [x, y] }) => ({ player: mark.player, x, y })), names: placed }
}

interface Named extends NameWish {
  readonly name: string
  readonly look: string
  readonly tone: number
  readonly word: string
  readonly isFaint: boolean
}

interface Drawn {
  readonly mark: PlayerMark
  readonly spot: readonly [number, number]
  readonly name: string
  readonly isFaint: boolean
  readonly isFollowed: boolean
  readonly isRecorder: boolean
}

function drawPlayer(pen: Pen, { mark, spot, isFollowed, isRecorder }: Drawn): void {
  const { tones } = pen,
    isLost = mark.presence === "lost"
  if (isFollowed) {
    pen.ring(spot, 16, tones.bomb, 2)
  }
  if (!isLost) {
    pen.arrow(spot, mark.look, toneOf(tones, mark.side))
  }
  pen.player(spot, mark.side, isLost)
  if (isRecorder && !isLost) {
    pen.dot(spot, 2.6, tones.halo)
  }
}

// ---- A heat map --------------------------------------------------------------------------------------------

/** What is added up, over the ground. Places of which some are missing are drawn in dots. */
export function drawHeat(
  context: CanvasRenderingContext2D,
  heat: HeatMap,
  kind: HeatKind,
  isDotted: boolean,
  sites: Pick<Moment, "index" | "time">,
  view: View,
  size: Size,
  theme: Theme
): void {
  const pen = new Pen(context, view, size, theme),
    cell = placeRules.cell * view.scale
  context.clearRect(0, 0, size.width, size.height)
  const colors = Array.from({ length: 256 }, (_, strength) => heatTone(strength, theme))
  for (const [index, strength] of heat.strengths.entries()) {
    const column = index % heat.columns,
      row = Math.floor(index / heat.columns),
      color = colors[strength]
    if (strength === 0 || !color || (isDotted && (column + row) % 2 === 1)) {
      continue
    }
    const x = across(view, size, heat.left + column * placeRules.cell),
      y = down(view, size, heat.top - row * placeRules.cell)
    if (x > size.width || y > size.height || x + cell < 0 || y + cell < 0) {
      continue
    }
    context.fillStyle = toned(color.tone, color.cover / 255)
    if (isDotted) {
      context.beginPath()
      context.arc(x + cell / 2, y + cell / 2, cell * (0.25 + (strength / 255) * 0.4), 0, 2 * Math.PI)
      context.fill()
    } else {
      // On whole pixels, so that no seams show between the cells.
      const [left, top] = [Math.round(x), Math.round(y)]
      context.fillRect(left, top, Math.round(x + cell) - left, Math.round(y + cell) - top)
    }
  }
  drawSites(pen, sites)
  for (const at of kind === "places" ? [] : heat.points) {
    const spot = pen.place(at)
    if (kind === "kills") {
      pen.dot(spot, 3.5, pen.tones.text, 1.5)
    } else {
      pen.cross(spot, 4, pen.tones.halo, 5)
      pen.cross(spot, 4, pen.tones.text, 2)
    }
  }
}
