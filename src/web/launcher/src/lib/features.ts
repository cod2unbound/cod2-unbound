// What this version can't do yet although the page is ready for it. A part that adds one of these turns it on here, and
// the page's rows and words follow.
export const features: Readonly<Record<"matchSummaries" | "jumpsInRecordings", boolean>> = {
  /** The browser's game writes a summary of each match, and leaves it when the player turned that off. */
  matchSummaries: false,
  /** The browser's game starts a recording at a given time (CL_DemoStartAt in src/PC/client_mp/cl_demo_seek.c). */
  jumpsInRecordings: false,
}
