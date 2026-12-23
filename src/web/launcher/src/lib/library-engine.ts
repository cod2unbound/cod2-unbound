// What the browser's build of the game does for the Library. The page shows nothing that it doesn't.

/** The game writes main/stats/matches.jsonl after each match (src/PC/qcommon/match_summary.c). */
export const writesMatchSummaries: boolean = false

/** The game starts a recording from a given time (CL_DemoStartAt in src/PC/client_mp/cl_demo_seek.c). */
export const jumpsInRecordings: boolean = false
