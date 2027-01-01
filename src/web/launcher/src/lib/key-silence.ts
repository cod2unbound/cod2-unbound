/** For somebody who waits to join a match of the original game, and for its host. The relay knows it (keyServer in
 * src/web/game_transport.js). */
export const keysSilentWords =
  "The game’s key server isn’t answering, so nobody new can join right now. Players already in the match can go on."

/** Who can join an open match, on the host's bar and as the title of its sheet. */
export const whoCanJoin = (keysSilent = false) =>
  keysSilent
    ? { bar: "Nobody new can join right now", title: "Nobody new can join right now" }
    : { bar: "Others can join", title: "Others can join this match" }
