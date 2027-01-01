// Home and a direct visit say the same thing. Save Log records only a fixed
// cause from this list, never an exception, local path, address or server text.
const messages = new Map<string, [string, string]>([
  [
    "Could not check the game build. Reload to try again.",
    ["Game version check failed", "We couldn’t check the game’s version. Reload to try again."],
  ],
  [
    "The game build record is incomplete. Reload to try again.",
    ["Incomplete build record", "The site didn’t send the game’s version. Reload to try again."],
  ],
  [
    "This page is out of date. Reload to get the current game.",
    ["Build record mismatch", "This page is out of date. Reload to get the latest version."],
  ],
  [
    "The game host is receiving too many requests. Wait a moment, then reload.",
    ["HTTP 429", "Too many requests at the moment. Wait a minute, then reload."],
  ],
  [
    "WebGL 2 is unavailable. Enable graphics acceleration or use a browser with WebGL 2, then reload.",
    [
      "WebGL 2 unavailable",
      "This browser can’t draw the game. Turn on graphics acceleration in its settings, or use a current Chrome, Brave, Edge or Firefox.",
    ],
  ],
  [
    "Could not open browser storage for game files and profiles. Allow site storage in this browser, then reload.",
    [
      "Could not open browser storage for game files and profiles",
      "This browser won’t let the site save files. Allow storage for this site, then reload.",
    ],
  ],
  [
    "Could not mount browser storage.",
    ["Browser storage mount failed", "We couldn’t open your saved files. Close other game tabs and reload."],
  ],
  [
    "This browser needs Web Locks to protect saved player profiles.",
    [
      "Web Locks unavailable",
      "This browser can’t keep your profile safe across tabs. Update it or try another browser.",
    ],
  ],
  [
    "This build needs shared memory. The host must enable cross-origin isolation before you reload.",
    [
      "Cross-origin isolation required for shared memory",
      "The site hasn’t given the game access to shared memory. Open the game in its own tab. If that doesn’t help, tell the site owner.",
    ],
  ],
  [
    "The game needs shared memory. Open the game page directly. If this continues, the host must enable cross-origin isolation.",
    [
      "Shared memory unavailable",
      "Open the game in its own tab. If it still can’t use shared memory, tell the site owner.",
    ],
  ],
  [
    "Game file verification requires HTTPS or localhost.",
    [
      "Insecure context for file verification",
      "Open the game over HTTPS so the browser can check its files.",
    ],
  ],
  [
    "Invalid multiplayer file list.",
    [
      "Invalid multiplayer file list",
      "The site sent a game file list we couldn’t read. Reload to try again.",
    ],
  ],
  [
    "Could not load the game files. Check your connection and restart the client.",
    ["Runtime script unavailable", "We couldn’t load the game files. Check your connection and reload."],
  ],
  [
    "Game files need browser storage. Allow site storage or try another browser, then reload.",
    [
      "Browser file storage unavailable",
      "This browser won’t let the site save files. Allow storage for this site, then reload.",
    ],
  ],
  [
    "Could not read the pending config. Using the game profile.",
    ["Pending config unreadable", "We couldn’t read your settings. The game will use your profile instead."],
  ],
  [
    "The server password could not be read. Join again from the launcher.",
    ["Server password handoff failed", "We couldn’t read the server password. Join again from the launcher."],
  ],
])

for (const file of ["cod2.js", "cod2.wasm"]) {
  messages.set("Could not load " + file + ". Reload to try again.", [
    file + " unavailable",
    "We couldn’t load a game file. Check your connection and reload.",
  ])
  messages.set(file + " does not match this build. Reload to get the current files.", [
    file + " does not match this build",
    "The game files don’t match this version. Reload to get the latest files.",
  ])
}

export function startProblem(message: string) {
  const fixed = messages.get(message)
  if (fixed) {
    return { cause: fixed[0], words: fixed[1] }
  }
  const mount = /^Could not mount browser storage \((-?\d+)\)\.$/.exec(message)
  if (mount) {
    return {
      cause: "Browser storage mount failed (" + mount[1] + ")",
      words: "We couldn’t open your saved files. Close other game tabs and reload.",
    }
  }
  const status = /^Could not read the multiplayer file list \(HTTP (\d{3})\)\.$/.exec(message)
  if (status) {
    return {
      cause: "Multiplayer file list HTTP " + status[1],
      words: "We couldn’t get the list of game files. Check your connection and reload.",
    }
  }
  if (/^(?:Unexpected archive size|Incomplete download|Checksum mismatch) for /.test(message)) {
    return {
      cause: message.split(" for ")[0],
      words: "A game file arrived incomplete or damaged. Reload to download it again.",
    }
  }
  if (message.startsWith("Download failed for ")) {
    const code = /\(HTTP (\d{3})\)\.$/.exec(message)
    return {
      cause: code ? "Game archive HTTP " + code[1] : "Game archive download failed",
      words: "We couldn’t download a game file. Check your connection and reload.",
    }
  }
  return { cause: undefined, words: message }
}
