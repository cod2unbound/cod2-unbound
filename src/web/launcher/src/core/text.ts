// Text as a person counts it, for names that go into narrow places.

/** The first characters of a text, a letter with its accents counted as one. */
export function firstCharacters(text: string, count: number): string {
  if (text.length <= count) {
    return text
  }
  let end = 0
  let seen = 0
  for (const { index, segment } of new Intl.Segmenter().segment(text)) {
    if (seen++ === count) {
      break
    }
    end = index + segment.length
  }
  return text.slice(0, end)
}

/** Text from a file or a server without control characters and characters that could not be read. */
export const cleanLine = (text: string): string =>
  text.replaceAll(/[^\u0020-\u007e\u0080-\ufffc\ufffe-\uffff]/g, "").trim()

export const withoutColors = (text: string): string => text.replaceAll(/\^[0-9]/g, "")

export const capitalized = (word: string): string => word.charAt(0).toUpperCase() + word.slice(1)

/** A text as a part of a pattern that means only itself. */
export const patternOf = (text: string): string => text.replaceAll(/[.*+?^${}()|[\]\\]/g, String.raw`\$&`)
