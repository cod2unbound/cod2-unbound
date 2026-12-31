// What this version can't do yet although the page is ready for it. A part that adds one of these turns it on here, and
// the page's rows and words follow.
export const features: Readonly<Record<"matchSummaries" | "jumpsInRecordings" | "steamDownload", boolean>> = {
  /** The browser's game writes a summary of each match, and leaves it when the player turned that off. */
  matchSummaries: true,
  /** The browser's game starts a recording at a given time (CL_DemoStartAt in src/PC/client_mp/cl_demo_seek.c). */
  jumpsInRecordings: true,
  /** A player's own copy from Steam. Offer it when the site reports an available Steam relay. */
  steamDownload: true,
}
