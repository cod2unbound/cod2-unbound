const isDevice = (name: string): boolean =>
  /^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|(COM|LPT)[0-9¹²³])$/.test(
    name.split(".", 1)[0].replace(/ +$/, "").toUpperCase()
  )

/** A name that every system can store as one file or folder. */
export const isSafeFileName = (name: string): boolean =>
  name.length > 0 &&
  name.length <= 255 &&
  !/[ .]$/.test(name) &&
  !/[/\\:*?"<>|\p{Cc}]/u.test(name) &&
  !isDevice(name)

/** A recording name the game can be told to play. */
export const isPlayableName = (name: string): boolean => /^[A-Za-z0-9_.-]+$/.test(name)

/** A playable name for a recording that has none. */
export function playableAlias(name: string): string {
  const alias = Array.from(name)
    .slice(0, 230)
    .map((character) => (isPlayableName(character) ? character : "_"))
    .join("")
  return alias === "" || alias.startsWith(".") || isDevice(alias) ? `demo${alias}` : alias
}
