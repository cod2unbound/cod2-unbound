// Hands files to the browser's own downloads. The browser asks where to save them when the player set it up that way.

const pause = 300
const kept = 60_000

export async function saveToComputer(files: readonly File[]): Promise<void> {
  for (const [index, file] of files.entries()) {
    // Browsers drop a download that starts together with another one.
    if (index > 0) await new Promise(resolve => setTimeout(resolve, pause))
    const link = document.createElement("a")
    link.href = URL.createObjectURL(file)
    link.download = file.name
    link.click()
    setTimeout(() => URL.revokeObjectURL(link.href), kept)
  }
}
