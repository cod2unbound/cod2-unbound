// Gives the player a file through the browser's own download.

export function saveToComputer(name: string, bytes: Uint8Array, type = "application/octet-stream"): void {
  const url = URL.createObjectURL(new Blob([bytes.slice()], { type }))
  const link = document.createElement("a")
  link.href = url
  link.download = name
  link.click()
  // The browser has read the address by then.
  setTimeout(() => URL.revokeObjectURL(url), 10_000)
}

/** A name every system takes for a file. */
export const fileName = (name: string, ending: string): string =>
  `${
    name
      .replace(/\.cfg$/i, "")
      .replaceAll(/[^\p{L}\p{N} ._()-]+/gu, "_")
      .replaceAll(/^[. ]+|[. ]+$/g, "")
      .slice(0, 80) || "config"
  }${ending}`
