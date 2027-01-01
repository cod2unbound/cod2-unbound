// Generated from launcher/src/game/start.ts by launcher/scripts/build.mjs.
var GameStart = (function(exports) {
	Object.defineProperty(exports, Symbol.toStringTag, { value: "Module" });
	// src/game/hosting.ts
	function hostNotice(message = "") {
		const notice = document.getElementById("hostError");
		if (notice) {
			notice.hidden = !message;
			notice.textContent = message;
		}
	}
	function installHosting(page) {
		const { transport } = page;
		let localServerRunning = false;
		let hostGeneration = 0;
		let gameHost;
		function serverLink(address) {
			const url = new URL(page.launch?.home ?? location.href);
			url.search = "";
			url.hash = "join=" + address;
			return url.href;
		}
		function gameCommand(line) {
			if (!page.engine._cod2_web_command) return false;
			page.engine.ccall("cod2_web_command", null, ["string"], [line]);
			return true;
		}
		function prepareHosting() {
			const gameLaunch = page.launch;
			if (!gameLaunch?.home || page.relay || location.protocol !== "https:") return;
			const note = gameLaunch.scope + "shared";
			let shared = false;
			try {
				shared = !!sessionStorage.getItem(note);
				sessionStorage.removeItem(note);
			} catch {}
			const reloaded = shared && gameLaunch.reloaded;
			if (reloaded) CoD2HostedServer.told(gameLaunch.scope);
			const savedServer = page.savedServer;
			gameHost = new CoD2GameHost({
				transport,
				command: gameCommand,
				kickPlayer: (id, session) => page.engine._cod2_web_kick?.(id, session),
				matchAddress: (...ip) => page.engine._cod2_web_match_address?.(...ip),
				matchFiles: (address, names) => page.engine._cod2_web_match_files && page.engine.ccall("cod2_web_match_files", null, ["string", "string"], [address, names]),
				archives: savedServer && (() => savedServer.archives()),
				edition: page.edition,
				link: serverLink,
				notice: reloaded ? "reloaded" : "",
				start: savedServer ? { listed: !!savedServer.server.listed } : null,
				names: savedServer?.server.names,
				changed({ phase }) {
					if (phase === "open") hostNotice();
					if (!page.leaving) try {
						if (phase === "open") sessionStorage.setItem(note, "1");
						else sessionStorage.removeItem(note);
					} catch {}
					page.enableBackgroundHost();
					panel.show();
				}
			});
			const panel = page.showPanel({
				home: gameLaunch.home,
				control: gameHost,
				closed: () => page.focus(),
				free: () => page.connectionState === 8 && !page.wantsMouse && page.acceptsGameInput(),
				menu: () => page.connectionState < 3 && !page.wantsMouse && page.acceptsGameInput(),
				leave(url) {
					page.leaveFor(url);
					if (!gameCommand("quit")) location.replace(url || gameLaunch.home);
				}
			});
		}
		function hostRelayState(generation, state) {
			const host = transport.workerHost;
			if (!host || generation !== hostGeneration) return;
			host.ready = state === 1;
			host.failed = state < 0;
			if (host.ready) {
				page.enableBackgroundHost();
				return;
			}
			transport.onDisconnect();
			hostNotice(state === 0 ? "The hosting relay disconnected." : "Could not open the multiplayer port. Check that the local hosting relay is running.");
		}
		async function localServerState(running, startWorker) {
			localServerRunning = running;
			const generation = ++hostGeneration;
			hostNotice();
			if (!page.relay) {
				const saved = page.savedServer;
				if (!page.leaving) {
					if (!running && saved?.ran && !saved.over && saved.broken?.map) page.serverStuck();
					else saved?.running(running);
				}
				try {
					await gameHost?.serverRunning(running);
				} catch {
					if (running && generation === hostGeneration && !page.leaving) hostNotice("Could not share this match. Try again from the game menu.");
				}
				return;
			}
			if (!running) {
				transport.close();
				return;
			}
			try {
				const address = new URL(page.relay, location.href);
				if (startWorker && !transport.suspended && location.hostname === "127.0.0.1" && address.hostname === "127.0.0.1" && /^wss?:$/.test(address.protocol)) {
					const workerURL = new URL(address);
					const match = address.pathname === "/host" && crypto.randomUUID?.();
					if (match) workerURL.searchParams.set("match", match);
					if (startWorker(workerURL.href, generation)) {
						transport.close();
						transport.workerHost = {
							ready: false,
							stop: () => page.engine._cod2_web_stop_host(generation),
							leave() {
								if (!match) return;
								const endpoint = new URL("/host", address);
								endpoint.protocol = address.protocol === "wss:" ? "https:" : "http:";
								endpoint.searchParams.set("match", match);
								fetch(endpoint, {
									method: "POST",
									keepalive: true,
									credentials: "omit",
									redirect: "error"
								}).catch(() => {});
							}
						};
						return;
					}
				}
				await transport.host(address);
				if (generation !== hostGeneration) return;
				page.enableBackgroundHost();
				transport.socket.addEventListener("close", () => {
					if (generation !== hostGeneration) return;
					hostNotice("The hosting relay disconnected.");
				}, { once: true });
			} catch (error) {
				if (generation !== hostGeneration) return;
				hostNotice("Could not open the multiplayer port. " + (error instanceof Error ? error.message : String(error)));
			}
		}
		return {
			get running() {
				return localServerRunning;
			},
			get control() {
				return gameHost;
			},
			quit() {
				hostGeneration++;
				hostNotice();
			},
			serverLink,
			gameCommand,
			prepareHosting,
			hostRelayState,
			localServerState
		};
	}
	// src/game/connection.ts
	function installConnection(page) {
		const { transport } = page;
		let clock = null;
		function stopBackgroundClock() {
			clock?.terminate();
			clock = null;
		}
		function needsClock() {
			return document.hidden && !page.failed && !transport.suspended && transport.connected && (transport.hosting || page.connectionState >= 3);
		}
		function enableBackgroundHost() {
			if (!needsClock()) {
				stopBackgroundClock();
				return;
			}
			if (clock) return;
			try {
				const worker = new Worker("host_clock.js");
				clock = worker;
				worker.onmessage = () => {
					if (worker !== clock) return;
					if (!needsClock()) {
						stopBackgroundClock();
						return;
					}
					page.engine._Sys_WebFrame();
				};
				worker.onerror = () => {
					if (worker === clock) stopBackgroundClock();
				};
				worker.postMessage(null);
			} catch {
				stopBackgroundClock();
			}
		}
		let leaving = false;
		let pending = false;
		let retryFrame = false;
		let timer;
		function requestDisconnect(exiting) {
			transport.suspended = true;
			pending = true;
			retryFrame = true;
			timer = setTimeout(() => transport.close(), 2e3);
			page.engine._cod2_web_connection_event(exiting ? 1 : 0);
			page.engine._Sys_WebFrame();
		}
		function finishDisconnect() {
			if (!pending) return;
			clearTimeout(timer);
			pending = false;
			retryFrame = false;
			transport.close();
			transport.suspended = leaving || page.failed;
		}
		function backgroundFrameComplete() {
			page.engine.serverFrame?.();
			if (retryFrame) {
				retryFrame = false;
				page.engine._Sys_WebFrame();
			} else clock?.postMessage(null);
		}
		window.addEventListener("pageshow", () => {
			leaving = false;
			transport.suspended = pending || page.failed;
			if (pending && !page.failed) page.engine._Sys_WebFrame();
			enableBackgroundHost();
		});
		window.addEventListener("pagehide", (event) => {
			if (leaving) return;
			leaving = true;
			page.leaveHosted();
			if (event?.persisted) transport.workerHost?.leave();
			page.resetVoice();
			stopBackgroundClock();
			transport.leavePlace(page.routePlace());
			transport.suspended = true;
			if (!pending) {
				if (!page.failed && page.connectionState >= 3 && transport.connected) requestDisconnect(true);
				else transport.close();
			}
			page.leaveHost();
		});
		transport.onDisconnect = () => {
			page.resetVoice();
			stopBackgroundClock();
			if (page.localServerRunning) page.lostHost();
			if (!page.failed && !transport.suspended && !page.localServerRunning) {
				if (page.connectionState >= 3) {
					requestDisconnect(false);
					if (page.joinedServer) page.serverEnded(transport.ending, page.joinedServer);
				} else if (page.endedServer && transport.ending !== "offline" && performance.now() - page.endedServer.time < 5e3) page.serverEnded(transport.ending, page.endedServer.address);
			}
			page.endedServer = void 0;
		};
		return {
			get leaving() {
				return leaving;
			},
			get pending() {
				return pending;
			},
			stopBackgroundClock,
			enableBackgroundHost,
			finishDisconnect,
			backgroundFrameComplete
		};
	}
	// src/game/input.ts
	function control(id) {
		const element = document.getElementById(id);
		if (!element) throw new Error("Missing game control " + id);
		return element;
	}
	function movementKey(event) {
		if (event.location === 3) {
			if (event.code === "NumpadEnter") return 255;
			if (event.code === "NumpadDecimal") return 110;
			if (/^Numpad[0-9]$/.test(event.code)) return 96 + Number(event.code[6]);
		}
		return event.keyCode;
	}
	function installInput(page) {
		const { canvas, signal, acceptsGameInput, startCard, voiceInput } = page;
		const { keyboard } = navigator;
		let gameWantsMouse = false;
		let rawMouse = false;
		let movementBindings;
		let captureAttempt = null;
		function cancelCaptureAttempt() {
			if (captureAttempt?.timer !== void 0) clearTimeout(captureAttempt.timer);
			captureAttempt = null;
		}
		function captureFocused(selectionKey) {
			return document.hasFocus() && (selectionKey ? document.activeElement === canvas : canvas.matches(":hover"));
		}
		function requestCapture(attempt, raw) {
			if (attempt !== captureAttempt || !gameWantsMouse || !acceptsGameInput() || document.hidden || document.pointerLockElement || typeof canvas.requestPointerLock !== "function") return;
			function refused() {
				if (attempt !== captureAttempt) return;
				attempt.onError = void 0;
				attempt.asking = false;
				if (raw) return requestCapture(attempt, false);
				if (attempt.retried) {
					if (!attempt.fromMenu) cancelCaptureAttempt();
					return;
				}
				attempt.retried = true;
				attempt.timer = setTimeout(() => {
					if (attempt !== captureAttempt) return;
					attempt.timer = void 0;
					if (!captureFocused(attempt.selectionKey) || attempt.activation && !attempt.activation.isActive) return cancelCaptureAttempt();
					requestCapture(attempt, rawMouse);
				}, 1100);
			}
			attempt.asking = true;
			try {
				const result = raw ? canvas.requestPointerLock({ unadjustedMovement: true }) : canvas.requestPointerLock();
				if (result !== void 0) result.catch(refused);
				else attempt.onError = refused;
			} catch {
				refused();
			}
		}
		function changeCapture() {
			try {
				canvas.requestPointerLock(rawMouse ? { unadjustedMovement: true } : void 0)?.catch(() => {});
			} catch {}
		}
		function rememberPlayGesture(selectionKey = false, pointerId) {
			if (page.connectionState !== 8 || !acceptsGameInput() || !document.hasFocus() || document.hidden) return;
			cancelCaptureAttempt();
			const activation = navigator.userActivation;
			captureAttempt = {
				menu: true,
				activation,
				selectionKey,
				pointerId,
				timer: setTimeout(cancelCaptureAttempt, activation?.isActive ? 5e3 : 500)
			};
		}
		canvas.addEventListener("pointerdown", (event) => {
			if (!event.isTrusted || document.pointerLockElement) return;
			cancelCaptureAttempt();
			if (!gameWantsMouse) {
				if (event.button === 0 && event.pointerType === "mouse") rememberPlayGesture(false, event.pointerId);
				return;
			}
			if (event.pointerType === "mouse" && event.button === 0 && typeof canvas.requestPointerLock === "function" && acceptsGameInput()) {
				event.preventDefault();
				canvas.focus({ preventScroll: true });
			}
			captureAttempt = {};
			requestCapture(captureAttempt, rawMouse);
		});
		canvas.addEventListener("pointerup", (event) => {
			if (!event.isTrusted || event.pointerType !== "mouse" || event.button !== 0 || !captureAttempt?.retried || captureAttempt.pointerId !== event.pointerId || page.connectionState !== 8 || !captureFocused(false)) return;
			cancelCaptureAttempt();
			captureAttempt = {};
			requestCapture(captureAttempt, rawMouse);
		});
		canvas.addEventListener("pointerleave", cancelCaptureAttempt);
		document.addEventListener("pointerlockerror", () => captureAttempt?.onError?.());
		function waitForMovement() {
			cancelCaptureAttempt();
			if (gameWantsMouse && movementBindings && page.connectionState === 8) captureAttempt = {
				fromMenu: true,
				retried: true,
				movement: movementBindings
			};
		}
		let recordingWaits = false;
		let toldFreesMouse = false;
		const watchRecording = control("watchRecording");
		const watchButton = control("watchButton");
		const freesMouse = control("freesMouse");
		function recordingStarted() {
			recordingWaits = !navigator.userActivation?.hasBeenActive;
			return recordingWaits;
		}
		function watchNow() {
			recordingWaits = false;
			watchRecording.hidden = true;
			page.engine._cod2_web_watch();
			canvas.focus();
		}
		watchButton.onclick = watchNow;
		function showRecording(state) {
			if (!recordingWaits) return;
			if (state === 8 && navigator.userActivation?.hasBeenActive) return watchNow();
			watchRecording.hidden = state !== 8;
			if (state === 8) watchButton.focus();
		}
		function tellFreesMouse(captured) {
			if (!captured) {
				freesMouse.hidden = true;
				return;
			}
			if (toldFreesMouse) return;
			toldFreesMouse = true;
			freesMouse.hidden = false;
			setTimeout(() => {
				freesMouse.hidden = true;
			}, 8e3);
		}
		let recordingCamera = false;
		function setGameMouseCapture(wanted, raw, movement) {
			gameWantsMouse = wanted;
			const rawChanged = raw !== rawMouse;
			rawMouse = raw;
			if (wanted && rawChanged && document.pointerLockElement === canvas) changeCapture();
			page.showHost();
			movementBindings = wanted ? movement : void 0;
			if (page.touchCapture) return page.touchCapture(wanted);
			if (wanted && captureAttempt?.escape) return waitForMovement();
			if (wanted && captureAttempt?.menu) {
				const { activation, selectionKey, pointerId } = captureAttempt;
				cancelCaptureAttempt();
				if (activation && !activation.isActive) return;
				if (page.connectionState === 8 && captureFocused(selectionKey)) {
					captureAttempt = {
						fromMenu: true,
						selectionKey,
						activation,
						pointerId,
						movement
					};
					requestCapture(captureAttempt, rawMouse);
				}
			}
			if (wanted && recordingCamera && !captureAttempt && !document.pointerLockElement && document.activeElement === canvas) {
				captureAttempt = {
					fromMenu: true,
					selectionKey: true,
					movement
				};
				requestCapture(captureAttempt, rawMouse);
			}
			if (!wanted) {
				cancelCaptureAttempt();
				cancelUnlockEscape();
			}
			if (!wanted && document.pointerLockElement === canvas) document.exitPointerLock();
		}
		let usedPointerLock = false;
		const recentMotion = [];
		let pendingMotion = null, replayMotion = null;
		function clearMotion() {
			recentMotion.length = 0;
			pendingMotion = null;
		}
		window.addEventListener("mousemove", (event) => {
			if (event === replayMotion || event.target !== canvas) return;
			if (!gameWantsMouse) {
				clearMotion();
				if (document.pointerLockElement === canvas) event.stopPropagation();
				return;
			}
			if (document.pointerLockElement !== canvas) {
				clearMotion();
				if (usedPointerLock) event.stopPropagation();
				return;
			}
			const now = event.timeStamp;
			const size = Math.max(Math.abs(event.movementX || 0), Math.abs(event.movementY || 0));
			if (!size) return;
			while (recentMotion.length && now - recentMotion[0].at > 100) recentMotion.shift();
			if (pendingMotion) {
				const previous = pendingMotion;
				pendingMotion = null;
				if (now - previous.timeStamp <= 40 && size >= 64) {
					replayMotion = new MouseEvent("mousemove", previous);
					canvas.dispatchEvent(replayMotion);
					replayMotion = null;
					clearMotion();
				}
			}
			if (size >= 384 && recentMotion.length >= 3 && recentMotion.every((m) => size > 8 * m.size)) {
				pendingMotion = event;
				event.stopPropagation();
				return;
			}
			recentMotion.push({
				at: now,
				size
			});
		}, {
			capture: true,
			passive: true,
			signal
		});
		window.addEventListener("keydown", (event) => startCard.press(event), {
			capture: true,
			signal
		});
		let hadPointerLock = false;
		let escapePressed = false;
		let escapeReleaseArmed = false;
		let unlockEscape;
		function cancelUnlockEscape() {
			if (unlockEscape !== void 0) clearTimeout(unlockEscape);
			unlockEscape = void 0;
		}
		const sideButtons = /* @__PURE__ */ new Set();
		function sideButton(event) {
			const { button, type } = event;
			if (!event.isTrusted || button !== 3 && button !== 4) return;
			const release = type === "mouseup" && sideButtons.has(button);
			if (!release && (event.target !== canvas || !acceptsGameInput())) return;
			event.preventDefault();
			if (type === "mousedown" && !sideButtons.has(button)) {
				sideButtons.add(button);
				page.engine._cod2_web_side_button(button, 1);
			} else if (release) {
				sideButtons.delete(button);
				page.engine._cod2_web_side_button(button, 0);
			}
		}
		function releaseSideButtons() {
			for (const button of sideButtons) page.engine._cod2_web_side_button(button, 0);
			sideButtons.clear();
		}
		signal.addEventListener("abort", () => sideButtons.clear());
		for (const type of [
			"mousedown",
			"mouseup",
			"auxclick"
		]) window.addEventListener(type, sideButton, {
			capture: true,
			signal
		});
		for (const type of [
			"mousedown",
			"mouseup",
			"keydown",
			"keyup"
		]) window.addEventListener(type, (event) => voiceInput.input(event, type.endsWith("down")), {
			capture: true,
			signal
		});
		document.addEventListener("keydown", (event) => {
			const menuKey = !gameWantsMouse && !document.pointerLockElement && event.target === canvas && event.isTrusted && !event.repeat && !event.isComposing && !event.altKey && !event.ctrlKey && !event.metaKey && !event.shiftKey;
			if (menuKey) {
				const selectionKey = event.key === "Enter" || /^[0-9]$/.test(event.key);
				if (selectionKey || event.code === "Backquote" || event.key === "`" || event.key === "~") rememberPlayGesture(selectionKey);
			}
			if (gameWantsMouse && captureAttempt?.fromMenu && captureAttempt.retried && event.target === canvas && event.isTrusted && !event.repeat && !event.isComposing && !event.altKey && !event.ctrlKey && !event.metaKey && page.connectionState === 8 && captureAttempt.movement?.[movementKey(event)] && captureFocused(true)) {
				cancelCaptureAttempt();
				captureAttempt = {};
				requestCapture(captureAttempt, rawMouse);
			}
			if (event.key === "Tab" && event.target === canvas && acceptsGameInput() && !event.altKey && !event.ctrlKey && !event.metaKey) event.preventDefault();
			if (event.key === "Escape") {
				if (event.repeat && acceptsGameInput()) {
					event.stopPropagation();
					return;
				}
				escapeReleaseArmed = false;
				cancelCaptureAttempt();
				cancelUnlockEscape();
				if (menuKey && page.connectionState === 8 && acceptsGameInput() && !document.hidden && captureFocused(true)) captureAttempt = {
					escape: true,
					timer: setTimeout(cancelCaptureAttempt, 500)
				};
				escapePressed = true;
			}
		}, true);
		document.addEventListener("keyup", (event) => {
			if (event.key !== "Escape") return;
			const missed = escapeReleaseArmed && event.isTrusted && event.target === canvas;
			escapeReleaseArmed = false;
			escapePressed = false;
			const captured = gameWantsMouse && document.pointerLockElement === canvas;
			const menu = !gameWantsMouse && !document.pointerLockElement && document.fullscreenElement;
			if (missed && (captured || menu) && page.connectionState === 8 && !document.hidden && captureFocused(true) && acceptsGameInput()) page.engine._cod2_web_escape();
		}, true);
		document.addEventListener("pointerlockchange", () => {
			cancelCaptureAttempt();
			cancelUnlockEscape();
			const locked = document.pointerLockElement === canvas;
			if (locked && (!gameWantsMouse || !acceptsGameInput())) {
				document.exitPointerLock();
				return;
			}
			tellFreesMouse(locked && recordingCamera);
			const openedMenu = hadPointerLock && !locked && !gameWantsMouse && !!document.fullscreenElement;
			escapeReleaseArmed = !escapePressed && (locked || openedMenu);
			clearMotion();
			if (locked) usedPointerLock = true;
			else {
				releaseSideButtons();
				voiceInput.reset();
			}
			if (hadPointerLock && !locked && gameWantsMouse && !escapePressed && !fullscreenAsking && acceptsGameInput()) unlockEscape = setTimeout(() => {
				unlockEscape = void 0;
				if (!document.hidden && document.hasFocus() && !document.pointerLockElement && gameWantsMouse && acceptsGameInput()) {
					waitForMovement();
					page.engine._cod2_web_escape();
				}
			}, 16);
			if (hadPointerLock && !locked) refreshHiddenCursor();
			hadPointerLock = locked;
			if (fullscreenTries) goFullscreen();
		});
		function refreshHiddenCursor() {
			canvas.dataset.unlocking = "";
			requestAnimationFrame(() => setTimeout(() => {
				delete canvas.dataset.unlocking;
			}, 250));
		}
		function clearGameKeys() {
			escapeReleaseArmed = false;
			cancelCaptureAttempt();
			cancelUnlockEscape();
			releaseSideButtons();
			voiceInput.reset();
			escapePressed = false;
			if (acceptsGameInput()) page.engine._cod2_web_input_blur();
		}
		window.addEventListener("blur", clearGameKeys);
		document.addEventListener("visibilitychange", () => {
			if (document.hidden) clearGameKeys();
		});
		document.addEventListener("paste", (event) => {
			if (!acceptsGameInput() || document.activeElement !== canvas) return;
			const line = event.clipboardData?.getData("text/plain")?.split(/[\r\n\t]/, 1)[0];
			if (!line) return;
			event.preventDefault();
			for (const c of line.slice(0, 255)) page.engine._cod2_web_paste_char(c.codePointAt(0) ?? 0);
		});
		const fullscreenButton = control("enterFullscreen");
		let toldScreen = null, screenTimer;
		function trueScreen() {
			if (!toldScreen || page.failed || !document.fullscreenElement) return;
			const { width, height } = toldScreen, scale = window.devicePixelRatio || 1;
			toldScreen = null;
			if (Math.abs(window.innerWidth * scale - width) > 1 || Math.abs(window.innerHeight * scale - height) > 1) page.engine._cod2_web_fit_display();
		}
		function lookAtScreen() {
			clearTimeout(screenTimer);
			if (toldScreen && document.fullscreenElement) screenTimer = setTimeout(trueScreen, 500);
		}
		window.addEventListener("resize", lookAtScreen, { signal });
		let fullscreenWanted = false, fullscreenRefused = false, fullscreenAsking = false;
		let fullscreenTries = 0, fullscreenTimer, gamePress = null;
		function offerFullscreen() {
			fullscreenButton.hidden = page.failed || signal.aborted || !document.fullscreenEnabled || !!document.fullscreenElement || !fullscreenWanted || !fullscreenRefused || !!document.pointerLockElement;
		}
		document.addEventListener("pointerlockchange", offerFullscreen, { signal });
		function goFullscreen(waited = false) {
			clearTimeout(fullscreenTimer);
			const attempt = captureAttempt, active = navigator.userActivation?.isActive !== false;
			if (attempt && (attempt.asking || attempt.timer !== void 0 && !attempt.escape && !(attempt.menu && waited)) && active && --fullscreenTries > 0) {
				fullscreenTimer = setTimeout(() => goFullscreen(true), 250);
				return;
			}
			fullscreenTries = 0;
			if (active && acceptsGameInput() && !document.hidden) enterFullscreen();
		}
		function askForMouse() {
			if (page.touchCapture || document.pointerLockElement || captureAttempt) return;
			waitForMovement();
			if (captureAttempt) requestCapture(captureAttempt, rawMouse);
		}
		async function enterFullscreen() {
			if (!fullscreenWanted || fullscreenAsking || !document.fullscreenEnabled || document.fullscreenElement) return;
			if (captureAttempt?.menu) captureAttempt.activation = null;
			fullscreenAsking = true;
			try {
				await document.documentElement.requestFullscreen();
			} catch {}
			fullscreenAsking = false;
			const granted = !!document.fullscreenElement;
			if (page.failed || !fullscreenWanted) {
				if (granted) await document.exitFullscreen().catch(() => {});
				return;
			}
			fullscreenButton.textContent = fullscreenRefused && !granted ? "Try Full Screen Again" : "Full Screen";
			fullscreenRefused = !granted;
			offerFullscreen();
			if (!granted) return;
			canvas.focus();
			askForMouse();
			try {
				await keyboard?.lock(["Escape"]);
			} catch {}
		}
		fullscreenButton.onclick = () => enterFullscreen();
		function pressedGame() {
			if (!fullscreenWanted || document.fullscreenElement || !document.fullscreenEnabled) return;
			if (fullscreenRefused && document.pointerLockElement) return;
			askForMouse();
			fullscreenTries = 16;
			goFullscreen();
		}
		const intoGame = (event) => event.isTrusted && !startCard.active;
		window.addEventListener("pointerdown", (event) => {
			gamePress = intoGame(event) && event.target === canvas && event.button === 0 ? event.pointerId : null;
		}, { signal });
		window.addEventListener("pointerup", (event) => {
			const whole = gamePress !== null && gamePress === event.pointerId && event.target === canvas;
			gamePress = null;
			if (whole && intoGame(event)) pressedGame();
		}, { signal });
		window.addEventListener("keydown", (event) => {
			if (event.key === "Escape") {
				clearTimeout(fullscreenTimer);
				fullscreenTries = 0;
			}
			if (intoGame(event) && event.target === canvas && !event.repeat && !event.isComposing && !event.altKey && !event.ctrlKey && !event.metaKey && !/^(?:Escape|F\d+)$/.test(event.key)) pressedGame();
		}, { signal });
		function configureFullscreen(wanted) {
			toldScreen = page.engine.toldWidth ? {
				width: page.engine.toldWidth,
				height: page.engine.toldHeight ?? 0
			} : null;
			page.engine.toldWidth = 0;
			fullscreenWanted = wanted;
			if (!wanted) fullscreenRefused = false;
			offerFullscreen();
			if (!wanted && document.fullscreenElement) document.exitFullscreen().catch(() => {});
		}
		signal.addEventListener("abort", () => {
			setGameMouseCapture(false, false);
			watchRecording.hidden = freesMouse.hidden = true;
			configureFullscreen(false);
		});
		document.addEventListener("fullscreenchange", () => {
			lookAtScreen();
			if (document.fullscreenElement) return;
			keyboard?.unlock?.();
			offerFullscreen();
			if (!acceptsGameInput() || document.hidden || document.pointerLockElement) return;
			refreshHiddenCursor();
			waitForMovement();
		});
		return {
			get wantsMouse() {
				return gameWantsMouse;
			},
			refreshHiddenCursor,
			callbacks: {
				setGameMouseCapture,
				recordingStarted,
				recordingCamera(on) {
					recordingCamera = on;
				},
				showRecording,
				configureFullscreen
			}
		};
	}
	// src/game/home.ts
	function acquireHome(mount, waiting, mounted) {
		if (!navigator.locks) return Promise.reject(/* @__PURE__ */ new Error("This browser needs Web Locks to protect saved player profiles."));
		return new Promise((resolve, reject) => {
			let waited = false;
			const notice = setTimeout(() => {
				waited = true;
				waiting("The game is running in another tab. It starts here when you quit it there.");
			}, 500);
			async function hold() {
				await navigator.locks.request("cod2-player-home", async () => {
					clearTimeout(notice);
					if (waited) waiting();
					await mount();
					resolve();
					mounted();
					await new Promise(() => {});
				});
			}
			hold().catch((error) => {
				clearTimeout(notice);
				reject(error);
			});
		});
	}
	async function mountHome(engine, legacy, path) {
		if (legacy) {
			legacy.mkdirTree(path);
			legacy.mount(legacy.filesystems.IDBFS, { autoPersist: true }, path);
			try {
				await new Promise((resolve, reject) => {
					legacy.syncfs(true, (error) => {
						if (error) reject(error);
						else resolve();
					});
				});
			} catch (error) {
				legacy.unmount(path);
				throw error;
			}
			return;
		}
		let root;
		try {
			root = await navigator.storage.getDirectory();
		} catch (error) {
			if (error instanceof DOMException && error.name === "QuotaExceededError") throw error;
			throw new Error("Could not open browser storage for game files and profiles. Allow site storage in this browser, then reload.", { cause: error });
		}
		const mount = engine._cod2_mount_opfs?.bind(engine);
		if (!mount) throw new Error("Could not mount browser storage.");
		let status;
		try {
			status = await new Promise((resolve) => {
				engine.opfsMounted = resolve;
				const result = mount();
				if (result) resolve(result);
			});
		} finally {
			delete engine.opfsMounted;
		}
		if (status !== 0) throw new DOMException("Could not mount browser storage (" + status + ").", "UnknownError");
		const home = await root.getDirectoryHandle("home", { create: true });
		await Cod2Fs.discardAbandonedProfileWrites(home);
		return home;
	}
	// src/game/start.ts
	async function currentBuild(engineRecord) {
		const response = await HostedAssets.download("cod2-build.txt", {
			cache: "no-store",
			credentials: "omit",
			redirect: "error",
			signal: AbortSignal.timeout(1e4)
		});
		if (!response.ok) throw new Error("Could not check the game build. Reload to try again.");
		const record = (await response.text()).trim();
		if (!/^[a-f0-9]{64}\.[a-f0-9]{64}$/.test(record)) throw new Error("The game build record is incomplete. Reload to try again.");
		return record === engineRecord;
	}
	async function verifiedFile(name, expected) {
		const response = await HostedAssets.download(name, {
			cache: "no-cache",
			credentials: "omit",
			redirect: "error"
		});
		if (!response.ok) throw new Error("Could not load " + name + ". Reload to try again.");
		const bytes = await response.arrayBuffer();
		const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
		if (Array.from(digest, (b) => b.toString(16).padStart(2, "0")).join("") !== expected) throw new Error(name + " does not match this build. Reload to get the current files.");
		return bytes;
	}
	function checkGraphics() {
		const probe = document.createElement("canvas");
		probe.width = probe.height = 1;
		let gl;
		try {
			gl = probe.getContext("webgl2", {
				alpha: false,
				antialias: false,
				powerPreference: "high-performance"
			});
		} catch {}
		if (!gl || gl.isContextLost()) throw new Error("WebGL 2 is unavailable. Enable graphics acceleration or use a browser with WebGL 2, then reload.");
		gl.getExtension("WEBGL_lose_context")?.loseContext();
	}
	function watchBuild(engineRecord) {
		let checked = performance.now();
		function checkBuild() {
			if (document.hidden || performance.now() - checked < 6e4) return;
			checked = performance.now();
			currentBuild(engineRecord).then((current) => {
				if (!current) {
					const notice = document.getElementById("buildNotice");
					if (notice) notice.hidden = false;
					document.removeEventListener("visibilitychange", checkBuild);
				}
			}).catch(() => {});
		}
		document.addEventListener("visibilitychange", checkBuild);
	}
	async function loadEngine(engineRecord, engine, open, accept) {
		try {
			open(GameLaunch.prepare()?.home);
		} catch {}
		if (!globalThis.crypto?.subtle) throw new Error("Game file verification requires HTTPS or localhost.");
		if (!await currentBuild(engineRecord)) throw new Error("This page is out of date. Reload to get the current game.");
		if (!globalThis.crossOriginIsolated && document.querySelector("meta[name=\"cod2-threads\"]")) throw new Error("This build needs shared memory. The host must enable cross-origin isolation before you reload.");
		checkGraphics();
		const [js, wasm] = engineRecord.split(".");
		const [script, binary] = await Promise.all([verifiedFile("cod2.js", js), verifiedFile("cod2.wasm", wasm)]);
		const request = GameLaunch.prepare();
		accept(request, !!request && matchMedia("(pointer: coarse)").matches && !matchMedia("(any-pointer: fine)").matches && !matchMedia("(hover: hover)").matches && sessionStorage.getItem(request.scope + "touch") === "1");
		const source = URL.createObjectURL(new Blob([script], { type: "text/javascript" }));
		engine.mainScriptUrlOrBlob = source;
		engine.wasmBinary = new Uint8Array(binary);
		const element = document.createElement("script");
		element.src = source;
		document.head.append(element);
		watchBuild(engineRecord);
	}
	exports.acquireHome = acquireHome;
	exports.currentBuild = currentBuild;
	exports.installConnection = installConnection;
	exports.installHosting = installHosting;
	exports.installInput = installInput;
	exports.loadEngine = loadEngine;
	exports.mountHome = mountHome;
	exports.verifiedFile = verifiedFile;
	return exports;
})({});
