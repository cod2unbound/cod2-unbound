/* Loads a part of the page that is large and seldom needed. The page's own script is asked for again under a new
   address when its first load failed. Another part would then load the first one as well, and the page would run twice. */
const wasRetried = (): boolean =>
  [...document.scripts].some(({ src }) => src !== "" && new URL(src).searchParams.has("retry"))

export async function loadPart<Part>(load: () => Promise<Part>): Promise<Part> {
  if (wasRetried()) {
    throw Error("The page's own script was loaded a second time.")
  }
  return load()
}
