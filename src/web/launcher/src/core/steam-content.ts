// The game's files as Steam keeps them: a list for each part of the game, and pieces of at most a megabyte. Pieces
// and names are encrypted with the part's key. A piece is named by the checksum of what is in it, so opening one
// also shows whether it is the right one, whoever carried it.
import { hex, latin1Bytes, utf8Text } from "./bytes.ts"
import { IwdDirectory } from "./iwd-directory.ts"
import { PackedError, unpackLzma } from "./lzma.ts"
import { openSealed } from "./steam-channel.ts"
import { WireMessage } from "./steam-wire.ts"
import { unpackZstd } from "./zstd.ts"

export interface SteamPiece {
  /** SHA-1 of the bytes, as 40 letters. */
  readonly id: string
  readonly offset: number
  readonly size: number
  /** As it travels. */
  readonly packed: number
}

export interface SteamFile {
  /** With forward slashes, spelled as Steam has it. */
  readonly path: string
  readonly size: number
  /** In order and without a gap: together they are the whole file. */
  readonly pieces: ReadonlyArray<SteamPiece>
}

const largestPiece = 1024 * 1024
const largestList = 64 * 1024 * 1024
const folderFlag = 64
const linkFlag = 512

export async function sha1(bytes: Uint8Array<ArrayBuffer>): Promise<string> {
  return hex(new Uint8Array(await crypto.subtle.digest("SHA-1", bytes)))
}

/** The number of the newest list of each part, out of Steam's description of the game. */
export function newestLists(description: string): ReadonlyMap<number, bigint> {
  const lists = new Map<number, bigint>()
  const tokens = description.matchAll(/"((?:[^"\\]|\\.)*)"|([{}])/g)
  const path: Array<string> = []
  let name: string | null = null
  for (const [, text, brace] of tokens) {
    if (brace === "{") {
      path.push((name ?? "").toLowerCase())
      name = null
    } else if (brace === "}") {
      path.pop()
      name = null
    } else if (name === null) {
      name = text ?? null
    } else {
      // appinfo / depots / <part> / manifests / public / gid, or public itself in the older form.
      const [, depots, part, manifests, branch] = path
      const direct = path.length === 4 && name.toLowerCase() === "public"
      const nested = path.length === 5 && branch === "public" && name.toLowerCase() === "gid"
      if (
        depots === "depots" &&
        manifests === "manifests" &&
        (direct || nested) &&
        /^[0-9]{1,9}$/.test(part) &&
        /^[0-9]{1,20}$/.test(text)
      ) {
        lists.set(Number(part), BigInt(text))
      }
      name = null
    }
  }
  return lists
}

/** Reads a part's list as it came. Throws when it isn't the one that was asked for, or names files that can't be. */
export async function readList(
  file: Blob,
  part: number,
  list: bigint,
  key: CryptoKey
): Promise<Array<SteamFile>> {
  const packed = await IwdDirectory.open(file)
  const inside = packed?.names.length === 1 ? await packed.file(packed.names[0], largestList) : null
  if (!inside) {
    throw new PackedError("Steam’s list can’t be opened")
  }
  const bytes = new Uint8Array(await inside.arrayBuffer())
  const view = new DataView(bytes.buffer)
  const sections = new Map<number, WireMessage>()
  for (let at = 0; at + 8 <= bytes.length;) {
    const kind = view.getUint32(at, true)
    if (kind === 0x32_c4_15_ab) {
      break
    }
    const length = view.getUint32(at + 4, true)
    if (length > bytes.length - at - 8) {
      throw new PackedError("Steam’s list ends too early")
    }
    sections.set(kind, new WireMessage(bytes.subarray(at + 8, at + 8 + length)))
    at += 8 + length
  }
  const files = sections.get(0x71_f6_17_d0)
  const about = sections.get(0x1f_48_12_be)
  if (!files || about?.number(1) !== part || about.big(2) !== list) {
    throw new PackedError("That isn’t the list that was asked for")
  }
  const sealedNames = about.number(4) !== 0
  const result: Array<SteamFile> = []
  for (const entry of files.messages(1)) {
    if (entry.number(3) & (folderFlag | linkFlag) || entry.has(7)) {
      continue
    }
    const path = (sealedNames ? await openName(entry.text(1), key) : entry.text(1))
      .replace(/\0+$/, "")
      .replaceAll("\\", "/")
    if (!safePath(path)) {
      throw new PackedError("Steam’s list names a file outside the game")
    }
    result.push({ path, size: entry.number(2), pieces: readPieces(entry) })
  }
  return result
}

function readPieces(entry: WireMessage): Array<SteamPiece> {
  const pieces = entry
    .messages(6)
    .map((piece) => ({
      id: hex(piece.bytes(1)),
      offset: piece.number(3),
      size: piece.number(4),
      packed: piece.number(5),
    }))
    .toSorted((left, right) => left.offset - right.offset)
  let end = 0
  for (const { id, offset, size } of pieces) {
    if (id.length !== 40 || offset !== end || size < 1 || size > largestPiece) {
      throw new PackedError("Steam’s list has a gap")
    }
    end += size
  }
  if (end !== entry.number(2)) {
    throw new PackedError("Steam’s list has a gap")
  }
  return pieces
}

async function openName(text: string, key: CryptoKey): Promise<string> {
  const sealed = latin1Bytes(atob(text.replaceAll(/\s/g, "")))
  if (!sealed) {
    throw new PackedError("Invalid file name")
  }
  return utf8Text((await openSealed(key, sealed)).plain)
}

/** Whether a name stays in the game's own folder. */
const safePath = (path: string): boolean =>
  path.length > 0 &&
  path.length < 260 &&
  !path.includes(":") &&
  !/[^\u0020-\uffff]/.test(path) &&
  path.split("/").every((part) => part !== "" && !/^\.+$/.test(part))

/** Decrypts, unpacks and checks one piece. */
export async function openPiece(
  sealed: Uint8Array,
  piece: SteamPiece,
  key: CryptoKey
): Promise<Uint8Array<ArrayBuffer>> {
  const { plain } = await openSealed(key, sealed)
  const bytes = await unpackPiece(plain, piece.size)
  if (bytes.length !== piece.size || (await sha1(bytes)) !== piece.id) {
    throw new PackedError("A piece isn’t the one that was asked for")
  }
  return bytes
}

async function unpackPiece(plain: Uint8Array<ArrayBuffer>, size: number): Promise<Uint8Array<ArrayBuffer>> {
  const starts = (...bytes: Array<number>): boolean => bytes.every((byte, index) => plain[index] === byte)
  // "VSZa", a checksum, a Zstandard frame, and 15 bytes that end in "zsv".
  if (starts(0x56, 0x53, 0x5a, 0x61) && plain.length > 23) {
    return unpackZstd(plain.subarray(8, plain.length - 15), size)
  }
  // "VZa", a checksum, how LZMA was used, its bytes, and 10 bytes that end in "zv".
  if (starts(0x56, 0x5a, 0x61) && plain.length > 22) {
    return unpackLzma(plain.subarray(7, 12), plain.subarray(12, plain.length - 10), size)
  }
  if (starts(0x50, 0x4b, 3, 4)) {
    const packed = await IwdDirectory.open(new Blob([plain]))
    // What can't be packed gets a little longer. The size itself is checked with the piece.
    const inside = packed?.names.length === 1 ? await packed.file(packed.names[0], size + 65_536) : null
    if (!inside) {
      throw new PackedError("A piece can’t be opened")
    }
    return new Uint8Array(await inside.arrayBuffer())
  }
  return plain
}
