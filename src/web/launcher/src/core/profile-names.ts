import { isSafeFileName } from "./file-name.ts"

const sameName = new Intl.Collator("en", { sensitivity: "accent" })

/** The folder name for a new loadout: plain letters and digits, and not one that is taken. */
export function profileIdentifier(name: string, existing: ReadonlyArray<string>): string {
  let stem = ""
  for (const character of name.normalize("NFKD")) {
    if (/[A-Za-z0-9]/.test(character)) {
      stem += character
    } else if (/[._\s-]/.test(character) && stem !== "" && !stem.endsWith("_")) {
      stem += character === "." || character === "-" ? character : "_"
    }
  }
  stem = stem.replace(/[._-]+$/, "").slice(0, 36) || "Loadout"
  const reserved = new Set(existing.map((item) => item.toLowerCase()))
  let candidate = stem
  for (let suffix = 2; reserved.has(candidate.toLowerCase()) || !isSafeFileName(candidate); suffix++) {
    const tail = `_${suffix}`
    candidate = stem.slice(0, 41 - tail.length) + tail
  }
  return candidate
}

export function copyName(name: string, existing: ReadonlyArray<string>): string {
  const stem = `Copy of ${name}`
  let result = stem
  for (let suffix = 2; existing.some((item) => sameName.compare(item, result) === 0); suffix++) {
    result = `${stem} ${suffix}`
  }
  return result
}

/** What is wrong with a loadout name, or null. */
export function profileNameProblem(name: string, existing: ReadonlyArray<string>): string | null {
  const trimmed = name.trim()
  if (trimmed === "") {
    return "Type a name for the loadout."
  }
  return existing.some((item) => sameName.compare(item, trimmed) === 0)
    ? `You already have a loadout called “${trimmed}”.`
    : null
}
