interface InputEngine {
  toldWidth?: number
  toldHeight?: number
  _cod2_web_watch(): void
  _cod2_web_side_button(button: number, down: number): void
  _cod2_web_escape(): void
  _cod2_web_input_blur(): void
  _cod2_web_paste_char(code: number): void
  _cod2_web_fit_display(): void
}

interface InputPage {
  readonly engine: InputEngine
  canvas: HTMLCanvasElement
  signal: AbortSignal
  readonly failed: boolean
  readonly connectionState: number
  readonly touchCapture?: (wanted: boolean) => void
  acceptsGameInput: () => boolean
  showHost: () => void
  startCard: { active: boolean; press(event: KeyboardEvent): void }
  voiceInput: { reset(): void; input(event: KeyboardEvent | MouseEvent, down: boolean): void }
}

interface Attempt {
  timer?: ReturnType<typeof setTimeout>
  onError?: () => void
  asking?: boolean
  retried?: boolean
  fromMenu?: boolean
  menu?: boolean
  selectionKey?: boolean
  pointerId?: number
  escape?: boolean
  movement?: Uint8Array
  activation?: UserActivation | null
}

interface KeyboardLock {
  lock(keys: Array<string>): Promise<void>
  unlock(): void
}

function control(id: string) {
  const element = document.getElementById(id)
  if (!element) {
    throw new Error("Missing game control " + id)
  }
  return element
}

// Match SDL's keypad aliases with Num Lock off. Keypad Enter shares
// keyCode 13, so the worker gives it its own slot in the movement map.
function movementKey(event: KeyboardEvent) {
  if (event.location === 3) {
    if (event.code === "NumpadEnter") {
      return 255
    }
    if (event.code === "NumpadDecimal") {
      return 110
    }
    if (/^Numpad[0-9]$/.test(event.code)) {
      return 96 + Number(event.code[6])
    }
  }
  return event.keyCode
}

// Read the engine lazily. It is published after the input listeners are installed.
// Keep capture and fullscreen in the original event, while the gesture is active.
export function installInput(page: InputPage) {
  const { canvas, signal, acceptsGameInput, startCard, voiceInput } = page
  const { keyboard } = navigator as Navigator & { keyboard?: KeyboardLock }
  let gameWantsMouse = false

  let rawMouse = false
  let movementBindings: Uint8Array | undefined
  let captureAttempt: Attempt | null = null
  function cancelCaptureAttempt() {
    if (captureAttempt?.timer !== undefined) {
      clearTimeout(captureAttempt.timer)
    }
    captureAttempt = null
  }
  function captureFocused(selectionKey?: boolean) {
    // Keyboard spawns can precede the first pointer event, even on retry.
    return (
      document.hasFocus() && (selectionKey ? document.activeElement === canvas : canvas.matches(":hover"))
    )
  }
  function requestCapture(attempt: Attempt, raw: boolean): void {
    if (
      attempt !== captureAttempt ||
      !gameWantsMouse ||
      !acceptsGameInput() ||
      document.hidden ||
      document.pointerLockElement ||
      typeof canvas.requestPointerLock !== "function"
    ) {
      return
    }
    function refused() {
      if (attempt !== captureAttempt) {
        return
      }
      attempt.onError = undefined
      attempt.asking = false
      if (raw) {
        return requestCapture(attempt, false)
      }
      if (attempt.retried) {
        // A quick selection may have ended before the worker requested
        // capture. Keep one chance to retry on a new play gesture.
        if (!attempt.fromMenu) {
          cancelCaptureAttempt()
        }
        return
      }
      // After Escape the browser can refuse even a fresh click for a second.
      attempt.retried = true
      attempt.timer = setTimeout(() => {
        if (attempt !== captureAttempt) {
          return
        }
        attempt.timer = undefined
        if (!captureFocused(attempt.selectionKey) || (attempt.activation && !attempt.activation.isActive)) {
          return cancelCaptureAttempt()
        }
        requestCapture(attempt, rawMouse)
      }, 1100)
    }
    attempt.asking = true
    try {
      const result: Promise<void> | undefined = raw
        ? canvas.requestPointerLock({ unadjustedMovement: true })
        : canvas.requestPointerLock()
      if (result !== undefined) {
        void result.catch(refused)
      } else {
        // Some browsers only report errors through pointerlockerror.
        attempt.onError = refused
      }
    } catch {
      refused()
    }
  }
  // The raw mouse setting changed while the game has the mouse. The browser can
  // change a capture it already gave. If it refuses, that capture stays.
  function changeCapture() {
    try {
      canvas.requestPointerLock(rawMouse ? { unadjustedMovement: true } : undefined)?.catch(() => {})
    } catch {
      /* The capture stays as it was. */
    }
  }
  function rememberPlayGesture(selectionKey = false, pointerId?: number) {
    // Wait for the game worker to confirm that the menu or console closed.
    if (page.connectionState !== 8 || !acceptsGameInput() || !document.hasFocus() || document.hidden) {
      return
    }
    cancelCaptureAttempt()
    // A slow first frame can delay the worker for seconds. Keep the gesture
    // only while the browser grants transient activation, with a hard cap.
    const activation = navigator.userActivation
    captureAttempt = {
      menu: true,
      activation,
      selectionKey,
      pointerId,
      timer: setTimeout(cancelCaptureAttempt, activation?.isActive ? 5000 : 500),
    }
  }
  canvas.addEventListener("pointerdown", (event) => {
    if (!event.isTrusted || document.pointerLockElement) {
      return
    }
    cancelCaptureAttempt()
    if (!gameWantsMouse) {
      if (event.button === 0 && event.pointerType === "mouse") {
        rememberPlayGesture(false, event.pointerId)
      }
      return
    }
    // When the menu is already closed, this click belongs to the browser.
    // Cancel the matching mouse events before SDL sees a bound action.
    if (
      event.pointerType === "mouse" &&
      event.button === 0 &&
      typeof canvas.requestPointerLock === "function" &&
      acceptsGameInput()
    ) {
      event.preventDefault()
      canvas.focus({ preventScroll: true })
    }
    captureAttempt = {}
    requestCapture(captureAttempt, rawMouse)
  })
  // Safari can refuse the game worker's request even during transient
  // activation. If the selection is still held, retry within its release.
  canvas.addEventListener("pointerup", (event) => {
    if (
      !event.isTrusted ||
      event.pointerType !== "mouse" ||
      event.button !== 0 ||
      !captureAttempt?.retried ||
      captureAttempt.pointerId !== event.pointerId ||
      page.connectionState !== 8 ||
      !captureFocused(false)
    ) {
      return
    }
    cancelCaptureAttempt()
    captureAttempt = {}
    requestCapture(captureAttempt, rawMouse)
  })
  canvas.addEventListener("pointerleave", cancelCaptureAttempt)
  document.addEventListener("pointerlockerror", () => captureAttempt?.onError?.())
  function waitForMovement() {
    cancelCaptureAttempt()
    if (gameWantsMouse && movementBindings && page.connectionState === 8) {
      captureAttempt = { fromMenu: true, retried: true, movement: movementBindings }
    }
  }
  // A recording from the launcher. The game holds it at its first picture
  // while this page still needs its click.
  let recordingWaits = false
  let toldFreesMouse = false
  const watchRecording = control("watchRecording")
  const watchButton = control("watchButton")
  const freesMouse = control("freesMouse")
  function recordingStarted() {
    recordingWaits = !navigator.userActivation?.hasBeenActive
    return recordingWaits
  }
  function watchNow() {
    recordingWaits = false
    watchRecording.hidden = true
    page.engine._cod2_web_watch()
    canvas.focus()
  }
  watchButton.onclick = watchNow
  function showRecording(state: number) {
    if (!recordingWaits) {
      return
    }
    // A click while it was loading was enough.
    if (state === 8 && navigator.userActivation?.hasBeenActive) {
      return watchNow()
    }
    watchRecording.hidden = state !== 8
    if (state === 8) {
      watchButton.focus()
    }
  }
  // The free camera has the mouse to itself. Say once how to get it back.
  function tellFreesMouse(captured: boolean) {
    if (!captured) {
      return void (freesMouse.hidden = true)
    }
    if (toldFreesMouse) {
      return
    }
    toldFreesMouse = true
    freesMouse.hidden = false
    setTimeout(() => {
      freesMouse.hidden = true
    }, 8000)
  }

  // The game says so before it asks for the mouse.
  let recordingCamera = false
  function setGameMouseCapture(wanted: boolean, raw: boolean, movement?: Uint8Array) {
    gameWantsMouse = wanted
    const rawChanged = raw !== rawMouse
    rawMouse = raw
    if (wanted && rawChanged && document.pointerLockElement === canvas) {
      changeCapture()
    }
    page.showHost()
    movementBindings = wanted ? movement : undefined
    if (page.touchCapture) {
      return page.touchCapture(wanted)
    }
    if (wanted && captureAttempt?.escape) {
      return waitForMovement()
    }
    if (wanted && captureAttempt?.menu) {
      const { activation, selectionKey, pointerId } = captureAttempt
      cancelCaptureAttempt()
      if (activation && !activation.isActive) {
        return
      }
      if (page.connectionState === 8 && captureFocused(selectionKey)) {
        captureAttempt = { fromMenu: true, selectionKey, activation, pointerId, movement }
        requestCapture(captureAttempt, rawMouse)
      }
    }
    // The free camera is chosen with a key as well, and takes the mouse back
    // when the bar has gone. If the browser refuses, a movement key asks again.
    if (
      wanted &&
      recordingCamera &&
      !captureAttempt &&
      !document.pointerLockElement &&
      document.activeElement === canvas
    ) {
      captureAttempt = { fromMenu: true, selectionKey: true, movement }
      requestCapture(captureAttempt, rawMouse)
    }
    if (!wanted) {
      cancelCaptureAttempt()
      cancelUnlockEscape()
    }
    if (!wanted && document.pointerLockElement === canvas) {
      document.exitPointerLock()
    }
  }

  // SDL can turn an absolute cursor position into a large relative delta
  // between pointer release and the game opening its menu. Once capture
  // works, keep free movement in menus and captured movement in play.
  let usedPointerLock = false
  // A captured cursor can jump across the window in one report. Hold
  // only a clear outlier after several small movements. A second fast
  // report confirms a flick, so deliver both to SDL in their original order.
  const recentMotion: Array<{ at: number; size: number }> = []
  let pendingMotion: MouseEvent | null = null,
    replayMotion: MouseEvent | null = null
  function clearMotion() {
    recentMotion.length = 0
    pendingMotion = null
  }
  window.addEventListener(
    "mousemove",
    (event) => {
      if (event === replayMotion || event.target !== canvas) {
        return
      }
      if (!gameWantsMouse) {
        clearMotion()
        if (document.pointerLockElement === canvas) {
          event.stopPropagation()
        }
        return
      }
      if (document.pointerLockElement !== canvas) {
        clearMotion()
        if (usedPointerLock) {
          event.stopPropagation()
        }
        return
      }
      const now = event.timeStamp
      const size = Math.max(Math.abs(event.movementX || 0), Math.abs(event.movementY || 0))
      if (!size) {
        return
      }
      while (recentMotion.length && now - recentMotion[0].at > 100) {
        recentMotion.shift()
      }
      if (pendingMotion) {
        const previous = pendingMotion
        pendingMotion = null
        if (now - previous.timeStamp <= 40 && size >= 64) {
          replayMotion = new MouseEvent("mousemove", previous)
          canvas.dispatchEvent(replayMotion)
          replayMotion = null
          clearMotion()
        }
      }
      if (size >= 384 && recentMotion.length >= 3 && recentMotion.every((m) => size > 8 * m.size)) {
        pendingMotion = event
        event.stopPropagation()
        return
      }
      recentMotion.push({ at: now, size })
    },
    { capture: true, passive: true, signal }
  )

  window.addEventListener("keydown", (event) => startCard.press(event), { capture: true, signal })

  let hadPointerLock = false
  let escapePressed = false
  let escapeReleaseArmed = false
  let unlockEscape: ReturnType<typeof setTimeout> | undefined
  function cancelUnlockEscape() {
    if (unlockEscape !== undefined) {
      clearTimeout(unlockEscape)
    }
    unlockEscape = undefined
  }

  // Keep side-button navigation outside the game. A release can be off canvas.
  const sideButtons = new Set<number>()
  function sideButton(event: MouseEvent) {
    const { button, type } = event
    if (!event.isTrusted || (button !== 3 && button !== 4)) {
      return
    }
    const release = type === "mouseup" && sideButtons.has(button)
    if (!release && (event.target !== canvas || !acceptsGameInput())) {
      return
    }
    event.preventDefault()
    if (type === "mousedown" && !sideButtons.has(button)) {
      sideButtons.add(button)
      page.engine._cod2_web_side_button(button, 1)
    } else if (release) {
      sideButtons.delete(button)
      page.engine._cod2_web_side_button(button, 0)
    }
  }
  function releaseSideButtons() {
    for (const button of sideButtons) {
      page.engine._cod2_web_side_button(button, 0)
    }
    sideButtons.clear()
  }
  signal.addEventListener("abort", () => sideButtons.clear())
  for (const type of ["mousedown", "mouseup", "auxclick"] as const) {
    window.addEventListener(type, sideButton, { capture: true, signal })
  }
  for (const type of ["mousedown", "mouseup", "keydown", "keyup"] as const) {
    window.addEventListener(type, (event) => voiceInput.input(event, type.endsWith("down")), {
      capture: true,
      signal,
    })
  }
  document.addEventListener(
    "keydown",
    (event) => {
      const menuKey =
        !gameWantsMouse &&
        !document.pointerLockElement &&
        event.target === canvas &&
        event.isTrusted &&
        !event.repeat &&
        !event.isComposing &&
        !event.altKey &&
        !event.ctrlKey &&
        !event.metaKey &&
        !event.shiftKey
      if (menuKey) {
        const selectionKey = event.key === "Enter" || /^[0-9]$/.test(event.key)
        if (selectionKey || event.code === "Backquote" || event.key === "`" || event.key === "~") {
          rememberPlayGesture(selectionKey)
        }
      }
      // Safari can reject both asynchronous requests. A trusted movement
      // key can restore mouse look without swallowing the player's first step.
      if (
        gameWantsMouse &&
        captureAttempt?.fromMenu &&
        captureAttempt.retried &&
        event.target === canvas &&
        event.isTrusted &&
        !event.repeat &&
        !event.isComposing &&
        !event.altKey &&
        !event.ctrlKey &&
        !event.metaKey &&
        page.connectionState === 8 &&
        captureAttempt.movement?.[movementKey(event)] &&
        captureFocused(true)
      ) {
        cancelCaptureAttempt()
        captureAttempt = {}
        requestCapture(captureAttempt, rawMouse)
      }
      // SDL receives Tab, but the browser can move focus before the game handles it.
      if (
        event.key === "Tab" &&
        event.target === canvas &&
        acceptsGameInput() &&
        !event.altKey &&
        !event.ctrlKey &&
        !event.metaKey
      ) {
        event.preventDefault()
      }
      if (event.key === "Escape") {
        // A held Escape must not cancel the first press's pending mouse
        // capture. Stop repeats before SDL, leaving browser exit available.
        if (event.repeat && acceptsGameInput()) {
          event.stopPropagation()
          return
        }
        escapeReleaseArmed = false
        cancelCaptureAttempt()
        cancelUnlockEscape()
        // Escape does not grant activation. Wait for the worker to resume
        // play, then use a movement key instead of requiring a mouse click.
        if (
          menuKey &&
          page.connectionState === 8 &&
          acceptsGameInput() &&
          !document.hidden &&
          captureFocused(true)
        ) {
          captureAttempt = { escape: true, timer: setTimeout(cancelCaptureAttempt, 500) }
        }
        escapePressed = true
      }
    },
    true
  )
  document.addEventListener(
    "keyup",
    (event) => {
      if (event.key !== "Escape") {
        return
      }
      // Safari can consume the first Escape down after capture but leave
      // the mouse locked. Only fill in that missing press, never a normal
      // SDL press or an unlock already handled by pointerlockchange.
      const missed = escapeReleaseArmed && event.isTrusted && event.target === canvas
      escapeReleaseArmed = false
      escapePressed = false
      // With Options open, Safari can also take the next Escape down
      // to leave fullscreen. The game still needs that press to resume.
      const captured = gameWantsMouse && document.pointerLockElement === canvas
      const menu = !gameWantsMouse && !document.pointerLockElement && document.fullscreenElement
      if (
        missed &&
        (captured || menu) &&
        page.connectionState === 8 &&
        !document.hidden &&
        captureFocused(true) &&
        acceptsGameInput()
      ) {
        page.engine._cod2_web_escape()
      }
    },
    true
  )
  document.addEventListener("pointerlockchange", () => {
    cancelCaptureAttempt()
    cancelUnlockEscape()
    const locked = document.pointerLockElement === canvas
    if (locked && (!gameWantsMouse || !acceptsGameInput())) {
      document.exitPointerLock()
      return
    }
    tellFreesMouse(locked && recordingCamera)
    const openedMenu = hadPointerLock && !locked && !gameWantsMouse && !!document.fullscreenElement
    escapeReleaseArmed = !escapePressed && (locked || openedMenu)
    clearMotion()
    if (locked) {
      usedPointerLock = true
    } else {
      releaseSideButtons()
      voiceInput.reset()
    }
    if (
      hadPointerLock &&
      !locked &&
      gameWantsMouse &&
      !escapePressed &&
      !fullscreenAsking &&
      acceptsGameInput()
    ) {
      // Chrome can run a zero-delay timer between unlocking the mouse and
      // reporting blur. Give the tab switch one frame at 60 Hz to cancel
      // this fallback. A real Escape key still reaches SDL immediately.
      unlockEscape = setTimeout(() => {
        unlockEscape = undefined
        if (
          !document.hidden &&
          document.hasFocus() &&
          !document.pointerLockElement &&
          gameWantsMouse &&
          acceptsGameInput()
        ) {
          // Closing a quick message leaves capture enabled in the worker.
          // There is no new capture request. A normal menu cancels this
          // retry as soon as the worker releases the mouse.
          waitForMovement()
          page.engine._cod2_web_escape()
        }
      }, 16)
    }
    if (hadPointerLock && !locked) {
      refreshHiddenCursor()
    }
    hadPointerLock = locked
    if (fullscreenTries) {
      goFullscreen()
    }
  })
  function refreshHiddenCursor() {
    // WebKit can keep the system arrow when the loading panel disappears
    // or restore it after pointer lock or fullscreen ends. A single frame
    // can finish before the arrow reappears.
    canvas.dataset.unlocking = ""
    requestAnimationFrame(() =>
      setTimeout(() => {
        delete canvas.dataset.unlocking
      }, 250)
    )
  }
  function clearGameKeys() {
    escapeReleaseArmed = false
    cancelCaptureAttempt()
    cancelUnlockEscape()
    releaseSideButtons()
    voiceInput.reset()
    escapePressed = false
    if (acceptsGameInput()) {
      page.engine._cod2_web_input_blur()
    }
  }
  window.addEventListener("blur", clearGameKeys)
  document.addEventListener("visibilitychange", () => {
    if (document.hidden) {
      clearGameKeys()
    }
  })
  document.addEventListener("paste", (event) => {
    if (!acceptsGameInput() || document.activeElement !== canvas) {
      return
    }
    const line = event.clipboardData?.getData("text/plain")?.split(/[\r\n\t]/, 1)[0]
    if (!line) {
      return
    }
    event.preventDefault()
    for (const c of line.slice(0, 255)) {
      page.engine._cod2_web_paste_char(c.codePointAt(0) ?? 0)
    }
  })

  const fullscreenButton = control("enterFullscreen")
  // A Native picture made before full screen is granted has the size the browser gives for the screen, and some
  // browsers make that one up: Brave tells every site another screen. Once full screen is on, the page has the true
  // size, and the picture takes it where it is, in the menu, in a match and while this tab runs a server.
  let toldScreen: { width: number; height: number } | null = null,
    screenTimer: ReturnType<typeof setTimeout> | undefined
  function trueScreen() {
    if (!toldScreen || page.failed || !document.fullscreenElement) {
      return
    }
    const { width, height } = toldScreen,
      scale = window.devicePixelRatio || 1
    toldScreen = null
    if (
      Math.abs(window.innerWidth * scale - width) > 1 ||
      Math.abs(window.innerHeight * scale - height) > 1
    ) {
      page.engine._cod2_web_fit_display()
    }
  }
  // The page can change its size a few more times on the way to full screen. Leaving it ends the wait.
  function lookAtScreen() {
    clearTimeout(screenTimer)
    if (toldScreen && document.fullscreenElement) {
      screenTimer = setTimeout(trueScreen, 500)
    }
  }
  window.addEventListener("resize", lookAtScreen, { signal })
  // A page gets full screen only from the player's own click or key. With r_fullscreen 1 the first one in the game
  // asks for it, and after Esc has left it the next one does. The button is there only once the browser has refused.
  // r_fullscreen stays 1 then: a 0 that a later video restart brings is the player's.
  let fullscreenWanted = false,
    fullscreenRefused = false,
    fullscreenAsking = false
  let fullscreenTries = 0,
    fullscreenTimer: ReturnType<typeof setTimeout> | undefined,
    gamePress: number | null = null
  function offerFullscreen() {
    fullscreenButton.hidden =
      page.failed ||
      signal.aborted ||
      !document.fullscreenEnabled ||
      !!document.fullscreenElement ||
      !fullscreenWanted ||
      !fullscreenRefused ||
      !!document.pointerLockElement
  }
  document.addEventListener("pointerlockchange", offerFullscreen, { signal })
  // Full screen uses up the gesture, so what the same click or key does to the mouse goes first. A menu row can take
  // the game a moment to answer.
  function goFullscreen(waited = false) {
    clearTimeout(fullscreenTimer)
    const attempt = captureAttempt,
      active = navigator.userActivation?.isActive !== false
    const busy =
      attempt &&
      (attempt.asking || (attempt.timer !== undefined && !attempt.escape && !(attempt.menu && waited)))
    if (busy && active && --fullscreenTries > 0) {
      fullscreenTimer = setTimeout(() => goFullscreen(true), 250)
      return
    }
    fullscreenTries = 0
    if (active && acceptsGameInput() && !document.hidden) {
      void enterFullscreen()
    }
  }
  function askForMouse() {
    if (page.touchCapture || document.pointerLockElement || captureAttempt) {
      return
    }
    waitForMovement()
    if (captureAttempt) {
      requestCapture(captureAttempt, rawMouse)
    }
  }
  async function enterFullscreen() {
    if (!fullscreenWanted || fullscreenAsking || !document.fullscreenEnabled || document.fullscreenElement) {
      return
    }
    // The gesture is used up then. The browser can still give the mouse; if not, a movement key asks again.
    if (captureAttempt?.menu) {
      captureAttempt.activation = null
    }
    fullscreenAsking = true
    try {
      await document.documentElement.requestFullscreen()
    } catch {
      /* Refused. */
    }
    fullscreenAsking = false
    const granted = !!document.fullscreenElement
    if (page.failed || !fullscreenWanted) {
      if (granted) {
        await document.exitFullscreen().catch(() => {
          /* The document may already be leaving. */
        })
      }
      return
    }
    fullscreenButton.textContent = fullscreenRefused && !granted ? "Try Full Screen Again" : "Full Screen"
    fullscreenRefused = !granted
    offerFullscreen()
    if (!granted) {
      return
    }
    canvas.focus()
    askForMouse() // A browser can free it on the way.
    try {
      await keyboard?.lock(["Escape"])
    } catch {
      /* Fullscreen still works without keyboard lock. */
    }
  }
  fullscreenButton.onclick = () => enterFullscreen()
  // The page's own buttons, panels and bars are not the game, and neither is a press that only ends on the picture.
  function pressedGame() {
    if (!fullscreenWanted || document.fullscreenElement || !document.fullscreenEnabled) {
      return
    }
    // A browser that refuses isn't asked again with every step and shot.
    if (fullscreenRefused && document.pointerLockElement) {
      return
    }
    askForMouse()
    fullscreenTries = 16
    goFullscreen()
  }
  const intoGame = (event: Event) => event.isTrusted && !startCard.active
  window.addEventListener(
    "pointerdown",
    (event) => {
      gamePress = intoGame(event) && event.target === canvas && event.button === 0 ? event.pointerId : null
    },
    { signal }
  )
  // On release: the game has the press by then, and the page doesn't change its size under it.
  window.addEventListener(
    "pointerup",
    (event) => {
      const whole = gamePress !== null && gamePress === event.pointerId && event.target === canvas
      gamePress = null
      if (whole && intoGame(event)) {
        pressedGame()
      }
    },
    { signal }
  )
  // Esc leaves full screen, and the F keys and shortcuts are the browser's.
  window.addEventListener(
    "keydown",
    (event) => {
      if (event.key === "Escape") {
        clearTimeout(fullscreenTimer)
        fullscreenTries = 0
      }
      if (
        intoGame(event) &&
        event.target === canvas &&
        !event.repeat &&
        !event.isComposing &&
        !event.altKey &&
        !event.ctrlKey &&
        !event.metaKey &&
        !/^(?:Escape|F\d+)$/.test(event.key)
      ) {
        pressedGame()
      }
    },
    { signal }
  )
  // The renderer calls this whenever it starts.
  function configureFullscreen(wanted: boolean) {
    toldScreen = page.engine.toldWidth
      ? { width: page.engine.toldWidth, height: page.engine.toldHeight ?? 0 }
      : null
    page.engine.toldWidth = 0
    fullscreenWanted = wanted
    if (!wanted) {
      fullscreenRefused = false
    }
    offerFullscreen()
    if (!wanted && document.fullscreenElement) {
      document.exitFullscreen().catch(() => {})
    }
  }
  // A runtime abort can show Reload without ever reaching gameQuit.
  signal.addEventListener("abort", () => {
    setGameMouseCapture(false, false)
    watchRecording.hidden = freesMouse.hidden = true
    configureFullscreen(false)
  })
  document.addEventListener("fullscreenchange", () => {
    lookAtScreen()
    if (document.fullscreenElement) {
      return
    }
    keyboard?.unlock?.()
    offerFullscreen()
    if (!acceptsGameInput() || document.hidden || document.pointerLockElement) {
      return
    }
    refreshHiddenCursor()
    // Safari briefly blurs the window during exit. Wait for a focused,
    // bound movement key before requesting capture again.
    waitForMovement()
  })

  return {
    get wantsMouse() {
      return gameWantsMouse
    },
    refreshHiddenCursor,
    callbacks: {
      setGameMouseCapture,
      recordingStarted,
      recordingCamera(on: boolean) {
        recordingCamera = on
      },
      showRecording,
      configureFullscreen,
    },
  }
}
