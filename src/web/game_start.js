// Generated from launcher/src/game by launcher/scripts/build.mjs.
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
	// src/game/client.ts
	function waitingFor(state, key) {
		switch (state) {
			case 3: return key ? "Waiting for CD key authorization…" : "Waiting for the server to respond…";
			case 4: return "Requesting a server slot…";
			case 5: return "Receiving game state…";
			case 6: return "Loading the map…";
			case 7: return "Waiting for the first game update…";
			default: return;
		}
	}
	function clientState(page) {
		return (state, address, downloading, receivingFromServer, map, mode, awaitingKey, refusedPassword, needsPunkBuster) => {
			const { Module: engine, gameLaunch, transport, overlay } = page;
			page.connectionState = state;
			gameLaunch?.answered?.(state, refusedPassword);
			if (receivingFromServer || state === 3 || state === 8) engine.dismissDownloadError?.();
			if (state === 8 && address && gameLaunch) {
				if (!page.failed) GameLaunch.remember(address, map, mode);
				page.joinedServer = address;
				page.cod2HostPanel?.prepare();
				page.endedServer = null;
			} else if (state < 5) {
				if (page.joinedServer) page.endedServer = {
					address: page.joinedServer,
					time: performance.now()
				};
				page.joinedServer = null;
			}
			if (state !== 8) page.voiceInput.reset();
			page.enableBackgroundHost();
			page.cod2HostPanel?.show();
			if (page.failed) return;
			const restore = engine.restoreLoadingPanel;
			engine.restoreLoadingPanel = !!downloading && (!!restore || overlay.style.display !== "none");
			const detail = waitingFor(state, awaitingKey);
			if (!downloading && (transport.socket || transport.workerRoute) && detail) {
				if (restore) overlay.style.display = "grid";
				page.setMsg(detail);
				if (page.cod2StartCard?.active) {
					const server = state === 3 && !awaitingKey && gameLaunch?.address;
					page.cod2StartCard.waiting(detail, state === 3 && !!awaitingKey, server ? () => transport.keyServer(server) : null);
				}
				return;
			}
			if (needsPunkBuster && gameLaunch?.address && page.cod2StartCard?.active) {
				page.refusedForPunkBuster();
				return;
			}
			if (state < 3 && page.cod2HostedServer?.idle && !page.hostedHostRelay) {
				page.awaitServer();
				return;
			}
			const revealing = overlay.style.display !== "none";
			overlay.style.display = "none";
			page.cod2StartCard?.close();
			page.cod2HostPanel?.show();
			page.canvas.focus();
			engine.showRecording?.(state);
			if (revealing) page.input.refreshHiddenCursor();
		};
	}
	// src/game/play.ts
	function matchHost(page, leaving, enableBackgroundHost) {
		return installHosting({
			transport: page.transport,
			get engine() {
				return page.Module;
			},
			get launch() {
				return page.gameLaunch;
			},
			get relay() {
				return page.hostedHostRelay ?? void 0;
			},
			get savedServer() {
				return page.cod2HostedServer;
			},
			get edition() {
				return page.GameEdition?.nameForEngine(page.Module);
			},
			get leaving() {
				return leaving();
			},
			get connectionState() {
				return page.connectionState;
			},
			get wantsMouse() {
				return page.input.wantsMouse;
			},
			acceptsGameInput: () => page.acceptsGameInput(),
			enableBackgroundHost,
			focus() {
				page.canvas.focus();
			},
			leaveFor(url) {
				page.leavingFor = url;
			},
			serverStuck: () => page.serverStuck(),
			showPanel(options) {
				const panel = new CoD2HostPanel(options);
				page.cod2HostPanel = panel;
				return panel;
			}
		});
	}
	function multiplayer(page) {
		const hosting = matchHost(page, () => connection.leaving, () => connection.enableBackgroundHost());
		const connection = installConnection({
			transport: page.transport,
			get engine() {
				return page.Module;
			},
			get connectionState() {
				return page.connectionState;
			},
			get failed() {
				return page.failed;
			},
			get localServerRunning() {
				return hosting.running;
			},
			get joinedServer() {
				return page.joinedServer ?? void 0;
			},
			get endedServer() {
				return page.endedServer ?? void 0;
			},
			set endedServer(server) {
				page.endedServer = server;
			},
			leaveHosted() {
				page.cod2HostedServer?.leave();
			},
			resetVoice() {
				page.voiceInput.reset();
			},
			routePlace() {
				const place = page.Module._cod2_web_route_place?.();
				return place ? UTF8ToString(place) || void 0 : void 0;
			},
			leaveHost() {
				hosting.control?.leave();
			},
			lostHost() {
				hosting.control?.disconnected();
			},
			serverEnded(reason, address) {
				page.cod2HostPanel?.serverEnded(reason, hosting.serverLink(address));
			}
		});
		const { enableBackgroundHost, finishDisconnect, backgroundFrameComplete } = connection;
		const { prepareHosting, localServerState, hostRelayState } = hosting;
		return {
			hosting,
			connection,
			callbacks: {
				clientState: clientState(Object.assign(page, { enableBackgroundHost })),
				enableBackgroundHost,
				connectionEventComplete: finishDisconnect,
				backgroundFrameComplete,
				prepareHosting,
				localServerState,
				hostRelayState,
				serverReport(rotation, roster) {
					hosting.control?.reported(rotation, roster);
				}
			}
		};
	}
	function gameQuit(page) {
		const preserveError = page.failed;
		page.Module.dismissDownloadError?.();
		page.inputEvents.abort();
		page.voiceInput.reset();
		page.failed = true;
		page.connection.stopBackgroundClock();
		page.cod2HostedServer?.running(false);
		page.hosting.quit();
		page.cod2HostPanel?.remove();
		const meter = document.getElementById("frameMeter");
		if (meter) meter.hidden = true;
		page.transport.suspended = true;
		if (page.connection.pending) page.connection.finishDisconnect();
		else page.transport.close();
		page.canvas.style.display = "none";
		page.overlay.style.display = "grid";
		page.showBar(false);
		if (preserveError) return;
		if (page.gameLaunch) {
			page.setMsg("Saving your profile…");
			return page.returnHome();
		}
		page.setMsg("Game closed.");
		const retry = document.getElementById("retry");
		if (retry) retry.hidden = false;
	}
	// src/game/launch.ts
	function passwordAnswer(launch, join, output) {
		let asked = false;
		return (state, refused) => {
			asked ||= state >= 3;
			if (!asked || state === 3 || state === 4) return;
			launch.answered = null;
			if (launch.address && (state >= 5 || refused)) new ServerPasswords().answered(launch.address, join, state >= 5).catch(() => {
				output.warn("The server password could not be kept or forgotten.");
			});
		};
	}
	async function prepareSavedServer(page, scope, id) {
		const text = await new ServerPasswords().take(id).catch(() => "");
		const hosted = page.isWasmfsBuild() ? CoD2HostedServer.read(text, {
			scope,
			storage: Cod2Fs.hosted
		}) : null;
		if (!hosted) throw new Error("The server could not be read. Start it again in Servers › Hosting.");
		if (!await hosted.claim()) throw new Error("“" + hosted.server.name + "” already runs in another tab of this browser.");
		const home = page.profile.home;
		const menus = home && await page.GameEdition?.ownMenus(home);
		hosted.mount(page.FS, menus ? [menus] : []);
		hosted.into(page.GAME_ARGS);
		hosted.stuck = () => page.serverStuck();
		page.cod2HostedServer = hosted;
	}
	async function prepareProfile(page) {
		const { Module: engine, gameLaunch: launch, GameEdition: edition, GAME_ARGS: args } = page;
		const { home } = page.profile;
		if (launch) try {
			engine.importedConfig = GameConfig.pending(launch.scope);
		} catch {
			page.setMsg("Could not read the pending config. Using the game profile.", true);
		}
		if (home && !await Cod2Fs.settleConnection(home, launch?.loadout) && launch?.loadout) throw new Error("The loadout chosen for this server is gone. Join again from the launcher.");
		if (home && !await Cod2Fs.settleWatched(home, launch?.copied).catch(() => false) && launch?.copied) throw new Error("The copy of this recording is gone. Watch it again from Library.");
		const extended = edition?.extended(engine) ?? false;
		await edition?.place(home, extended, page.installFiles, page.console.warn);
		if (!await page.hasActiveProfile()) {
			for (const [name, value] of Object.entries(GameConfig.firstRun)) if (!engine.importedConfig?.script.includes("seta " + name + " ")) args.push("+set", name, value);
		}
		if (edition && extended) args.push(...await edition.rawMouse(home, engine.importedConfig?.script, page.console.warn));
		args.push("+set", "com_introPlayed", "1");
		const binds = home && await Cod2Fs.advancedBinds(home);
		if (binds) args.push("+exec", binds);
		if (launch) args.push(...launch.args);
		if (launch?.hosted) await prepareSavedServer(page, launch.scope, launch.hosted);
		engine.prepareHosting?.();
		page.FS.chdir(page.FS_BASEPATH);
		try {
			const savedKey = await page.playerKeys.load();
			if (savedKey) engine.ccall("cod2_set_session_key", "number", ["string"], [savedKey]);
		} catch {
			page.keyStatus.textContent = "The saved key could not be loaded.";
		}
	}
	async function enterGame(page) {
		const { Module: engine, gameLaunch: launch } = page;
		await page.GameEdition?.localRoute(page.transport, page.console.warn);
		if (launch?.password) {
			const join = await new ServerPasswords().takeJoin(launch.password).catch(() => ({
				password: "",
				keep: false
			}));
			launch.answered = passwordAnswer(launch, join, page.console);
			if (!join.password || !engine.ccall("cod2_set_server_password", "number", ["string"], [join.password])) throw new Error("The server password could not be read. Join again from the launcher.");
		}
		page.watchDisplayRate();
		launch?.commit();
		if (page.cod2HostedServer) page.cod2HostedServer.launched = true;
		engine.callMain(page.GAME_ARGS);
	}
	async function startGame(page) {
		if (page.started) return;
		page.started = true;
		try {
			page.cod2StartCard?.progress(.5);
			page.canvas.style.display = "block";
			page.watchCanvasSize();
			page.showBar(false);
			page.showLoading({
				file: "",
				setup: false
			});
			const programs = document.getElementById("gpuPrograms");
			if (programs) programs.hidden = !!page.gameLaunch;
			page.setMsg("Preparing graphics…");
			await new Promise((resolve) => {
				requestAnimationFrame(() => {
					requestAnimationFrame(() => {
						resolve();
					});
				});
			});
			await prepareProfile(page);
			await enterGame(page);
		} catch (error) {
			if (error !== "unwind") {
				page.console.error(error);
				page.startupError(error);
			}
		}
	}
	// src/game/recovery.ts
	var actions = /* @__PURE__ */ new WeakMap();
	function setRecoveryAction(button, action) {
		if (!actions.has(button)) button.addEventListener("click", () => actions.get(button)?.());
		actions.set(button, action);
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
	// src/game/profile.ts
	async function closeRecord(engine, output) {
		try {
			await engine.gameClosed?.();
		} catch {
			output.warn("Could not finish the local session report.");
		}
	}
	function playerProfile(page) {
		let ready;
		let home;
		let saving;
		async function hasActiveProfile() {
			if (!home) return page.FS.analyzePath(page.FS_HOMEPATH + "/main/players/active.txt").exists;
			try {
				await (await (await home.getDirectoryHandle("main")).getDirectoryHandle("players")).getFileHandle("active.txt");
				return true;
			} catch (error) {
				if (error instanceof DOMException && error.name === "NotFoundError") return false;
				throw error;
			}
		}
		function setupHome() {
			ready ??= acquireHome(async () => {
				home = await mountHome(page.Module, page.isWasmfsBuild() ? void 0 : page.FS, page.FS_HOMEPATH);
			}, (detail) => {
				if (detail) page.setMsg("Waiting for the other game tab to close…");
				page.cod2StartCard?.send({ detail });
			}, () => page.Module.homeMounted?.()).catch((error) => {
				ready = void 0;
				throw error;
			});
			return ready;
		}
		function finishConfigImport() {
			if (page.Module.importedConfig?.saved) {
				page.Module.importedConfig.applied();
				page.Module.importedConfig = null;
			}
		}
		function configSaved() {
			const pending = page.Module.importedConfig;
			if (!pending?.read) return;
			pending.saved = true;
			if (page.isWasmfsBuild()) try {
				finishConfigImport();
			} catch {
				page.setMsg("Could not clear the pending config import.", true);
			}
		}
		async function save() {
			if (!page.isWasmfsBuild()) await new Promise((resolve, reject) => {
				page.FS.syncfs(false, (error) => {
					if (error) reject(error);
					else resolve();
				});
			});
			finishConfigImport();
			await closeRecord(page.Module, page.console);
			page.cod2HostedServer?.running(false);
			const destination = page.leavingFor || page.gameLaunch?.home;
			if (destination) location.replace(destination);
		}
		function retrySave() {
			returnHome();
		}
		function returnHome() {
			saving ??= save().catch(() => {
				saving = void 0;
				page.setMsg("Could not save your profile. Keep this tab open and try again.", true);
				const retry = document.querySelector("#retry");
				if (retry) {
					retry.textContent = "Retry Save";
					setRecoveryAction(retry, retrySave);
					retry.hidden = false;
				}
			});
			return saving;
		}
		return {
			get home() {
				return home;
			},
			setupHome,
			hasActiveProfile,
			configSaved,
			returnHome
		};
	}
	// src/game/failure.ts
	function reasonText(reason) {
		if (typeof reason === "object" && reason !== null && "message" in reason && typeof reason.message === "string" && reason.message.length > 0) return reason.message;
		return String(reason);
	}
	function reasonName(reason) {
		return typeof reason === "object" && reason !== null && "name" in reason && typeof reason.name === "string" ? reason.name : "Error";
	}
	function gameFailure(page) {
		function startupMessage(reason) {
			const message = reasonText(reason);
			if (/Can't create dvar '[^\r\n]*': 1280 dvars already exist/.test(message)) {
				if (page.GameBrand && page.gameLaunch?.home && page.gameLaunch.scope !== GameLaunch.scope) return page.GameBrand.tooManySettings;
				return "This config has too many settings for Original 1.3. Remove unused settings or use a smaller config.";
			}
			if (!globalThis.crossOriginIsolated && /SharedArrayBuffer|crossOriginIsolated/.test(message)) return "The game needs shared memory. Open the game page directly. If this continues, the host must enable cross-origin isolation.";
			if (reasonName(reason) === "QuotaExceededError" || /quota exceeded|disk full|no space (?:left|available)/i.test(message)) return "Browser storage is full. Free some space, then reload. Your profile will be kept.";
			if (/out of memory|allocation failed|cannot enlarge memory|failed to allocate|memory allocation failed/i.test(message)) return "The game ran out of memory. Close other tabs or apps, then reload.";
			return message;
		}
		function keepReason(reason) {
			const words = reasonName(reason) + ": " + reasonText(reason);
			page.console.error("[startup]", words);
			page.Module.gameWrote?.("The game could not start. " + words);
		}
		async function storageMessage(reason) {
			keepReason(reason);
			try {
				if (await Promise.race([Cod2Fs.tryStorage(), new Promise((resolve) => {
					setTimeout(resolve, 3e3);
				})]) === "room") return "This browser has no room left for CoD2 Unbound. Free some space on this computer, then launch again.";
			} catch {}
			return "This browser didn’t let CoD2 Unbound save files. Close other tabs with it, or restart the browser, then launch again.";
		}
		async function folderMessage(reason, handle) {
			const files = "Your game files could not be read. ";
			const message = startupMessage(reason);
			if (!(reason instanceof DOMException) || message !== reason.message) return [files + message, false];
			const opens = await Cod2Fs.folderOpens(handle);
			if (opens && Cod2Fs.refusedStorage(reason)) return [await storageMessage(reason), false];
			keepReason(reason);
			return [opens ? files + "Set up again to add them." : "CoD2 Unbound can’t open your Call of Duty 2 folder any more. Choose it again in Settings › Game Data › Set Up Again, then launch again.", true];
		}
		function startupError(reason, noKey = false, running = false) {
			page.inputEvents.abort();
			page.voiceInput?.reset();
			if (page.failed) return;
			page.failed = true;
			page.cod2HostPanel?.remove();
			const { Module: engine, gameLaunch, cod2HostedServer: saved } = page;
			const original = reasonText(reason);
			const server = saved?.failed(original);
			const needsKey = noKey === true || original.includes("EXE_ERR_INVALID_CD_KEY");
			if (running || saved?.broken) closeRecord(engine, page.console);
			else if (page.started && gameLaunch) {
				try {
					sessionStorage.setItem(gameLaunch.scope + "stopped", needsKey ? "key" : "1");
				} catch {}
				if (needsKey) closeRecord(engine, page.console);
				else engine.gameStopped?.(reason);
			}
			page.overlay.style.display = "grid";
			page.showBar(false);
			const message = needsKey ? "A valid CD key is required to join. Reload to open the game menu, enter your key in Multiplayer Options, then open the server link again." : startupMessage(reason);
			function tell(text) {
				page.setMsg(text, true);
				const card = page.cod2StartCard;
				if (server && !server.start) card?.open(gameLaunch?.home);
				card?.fail(needsKey ? "No CD key. The game needs one to join servers." : text, needsKey && "key", !needsKey && server && saved && text === original ? {
					...server,
					called: saved.server.name,
					log: saved.log.join("\n") + "\n"
				} : void 0);
				const retry = document.getElementById("retry");
				if (retry) {
					retry.textContent = "Reload";
					setRecoveryAction(retry, () => location.reload());
					retry.hidden = false;
					if (!card?.active) retry.focus?.();
				}
			}
			if (!needsKey && message === original && typeof reason === "object" && reason !== null && typeof Cod2Fs !== "undefined" && Cod2Fs.refusedStorage(reason)) storageMessage(reason).then(tell, () => tell(message));
			else tell(message);
		}
		return {
			startupMessage,
			folderMessage,
			startupError
		};
	}
	function serverFailure(page, report) {
		function stop(message) {
			report(message, false, true);
			page.gameCommand("quit");
		}
		let waiting = false;
		function awaitServer() {
			const saved = page.cod2HostedServer;
			if (waiting || !saved) return;
			waiting = true;
			let frames = 0;
			let over = false;
			window.addEventListener("beforeunload", () => {
				over = true;
			}, { once: true });
			const engine = page.Module;
			const look = () => {
				if (over || page.failed || !saved.idle) return;
				if (saved.missing || saved.broken || frames === 10) {
					stop("The server did not start.");
					return;
				}
				setTimeout(() => {
					if (over || page.failed || !saved.idle) return;
					engine.serverFrame = () => {
						engine.serverFrame = null;
						frames++;
						look();
					};
					engine._Sys_WebFrame();
				}, 500);
			};
			look();
		}
		let refusalWords = "";
		let refused = false;
		function hearRefusal(line) {
			if (/^PunkBuster must be Enabled/i.test(line)) {
				refusalWords = line.trim();
				if (refused) page.cod2StartCard?.send({ punkbuster: refusalWords });
			}
		}
		function refusedForPunkBuster() {
			refused = true;
			page.cod2StartCard?.send({ punkbuster: refusalWords });
			stop("This server needs PunkBuster");
		}
		function serverStuck() {
			stop("The server stopped with an error.");
		}
		return {
			awaitServer,
			hearRefusal,
			refusedForPunkBuster,
			serverStuck
		};
	}
	// src/game/link.ts
	function openGameURL(link, text, releasePage) {
		link.hidden = true;
		let url;
		try {
			url = new URL(text);
		} catch {
			return;
		}
		if (!["https:", "http:"].includes(url.protocol) || url.username || url.password) return;
		link.href = url.href;
		link.textContent = "Open " + url.host;
		link.onclick = () => {
			link.hidden = true;
		};
		if (url.href === releasePage && navigator.userActivation?.isActive) {
			link.click();
			return;
		}
		link.hidden = false;
	}
	// src/game/downloads.ts
	var failures = /* @__PURE__ */ new Map([
		[-1, "The transfer was interrupted or the file was invalid."],
		[-3, "We couldn’t install the file. Check for an existing file or low storage."],
		[-4, "We couldn’t reach the file host."],
		[-5, "No data arrived for 30 seconds."],
		[-6, "The file doesn’t match the version the game server asked for."],
		[-7, "The download was interrupted."],
		[-8, "The file arrived damaged. Join again to download it once more."],
		[-429, "The file host has too many requests at the moment. Wait a minute, then try again."]
	]);
	function downloadProgress(page) {
		const { overlay, notice, engine } = page;
		function schedule(text, delay, hideAfter) {
			let timer;
			const dismiss = () => {
				clearTimeout(timer);
				notice.hidden = true;
				notice.textContent = "";
				engine.dismissDownloadError = null;
			};
			engine.dismissDownloadError = dismiss;
			const show = () => {
				if (page.failed || overlay.style.display !== "none") {
					dismiss();
					return;
				}
				notice.textContent = text;
				notice.hidden = false;
				if (hideAfter) timer = setTimeout(dismiss, hideAfter);
			};
			if (!delay) show();
			else timer = setTimeout(show, delay);
		}
		return (path, percent) => {
			if (page.failed) return;
			engine.dismissDownloadError?.();
			page.showBar(!!path && percent >= 0);
			if (!path) {
				page.showLoading({ file: "" });
				return;
			}
			const file = path.slice(path.lastIndexOf("/") + 1).replace(/\.tmp$/, "");
			if (percent < 0) {
				page.showLoading({ file: "" });
				if (percent === -2 || percent === -9) {
					page.setMsg(percent === -2 ? "Not enough room for " + file + ". Free some space on this computer, then join again." : "Could not save " + file + ". Free some space on this computer or restart the browser, then join again.", true);
					return;
				}
				const reason = failures.get(percent) ?? "HTTP " + String(-percent);
				const message = "Could not download " + file + ". " + reason;
				page.setMsg(message, true);
				if (overlay.style.display === "none") schedule(message, percent === -3 ? 0 : 1e3, 8e3);
				return;
			}
			if (percent > 100) {
				page.setMsg("Checking server files…");
				page.setProgress(100, 100, file);
				schedule("Checking " + file + "…", 300);
				return;
			}
			page.setMsg("Downloading server files…");
			page.setProgress(percent, 100, file + " · " + String(percent) + "%");
		};
	}
	// src/game/words.ts
	var messages = /* @__PURE__ */ new Map([
		["Could not check the game build. Reload to try again.", ["Game version check failed", "We couldn’t check the game’s version. Reload to try again."]],
		["The game build record is incomplete. Reload to try again.", ["Incomplete build record", "The site didn’t send the game’s version. Reload to try again."]],
		["This page is out of date. Reload to get the current game.", ["Build record mismatch", "This page is out of date. Reload to get the latest version."]],
		["The game host is receiving too many requests. Wait a moment, then reload.", ["HTTP 429", "Too many requests at the moment. Wait a minute, then reload."]],
		["WebGL 2 is unavailable. Enable graphics acceleration or use a browser with WebGL 2, then reload.", ["WebGL 2 unavailable", "This browser can’t draw the game. Turn on graphics acceleration in its settings, or use a current Chrome, Brave, Edge or Firefox."]],
		["Could not open browser storage for game files and profiles. Allow site storage in this browser, then reload.", ["Could not open browser storage for game files and profiles", "This browser won’t let the site save files. Allow storage for this site, then reload."]],
		["Could not mount browser storage.", ["Browser storage mount failed", "We couldn’t open your saved files. Close other game tabs and reload."]],
		["This browser needs Web Locks to protect saved player profiles.", ["Web Locks unavailable", "This browser can’t keep your profile safe across tabs. Update it or try another browser."]],
		["This build needs shared memory. The host must enable cross-origin isolation before you reload.", ["Cross-origin isolation required for shared memory", "The site hasn’t given the game access to shared memory. Open the game in its own tab. If that doesn’t help, tell the site owner."]],
		["The game needs shared memory. Open the game page directly. If this continues, the host must enable cross-origin isolation.", ["Shared memory unavailable", "Open the game in its own tab. If it still can’t use shared memory, tell the site owner."]],
		["Game file verification requires HTTPS or localhost.", ["Insecure context for file verification", "Open the game over HTTPS so the browser can check its files."]],
		["Invalid multiplayer file list.", ["Invalid multiplayer file list", "The site sent a game file list we couldn’t read. Reload to try again."]],
		["Could not load the game files. Check your connection and restart the client.", ["Runtime script unavailable", "We couldn’t load the game files. Check your connection and reload."]],
		["Game files need browser storage. Allow site storage or try another browser, then reload.", ["Browser file storage unavailable", "This browser won’t let the site save files. Allow storage for this site, then reload."]],
		["Could not read the pending config. Using the game profile.", ["Pending config unreadable", "We couldn’t read your settings. The game will use your profile instead."]],
		["The server password could not be read. Join again from the launcher.", ["Server password handoff failed", "We couldn’t read the server password. Join again from the launcher."]]
	]);
	for (const file of ["cod2.js", "cod2.wasm"]) {
		messages.set("Could not load " + file + ". Reload to try again.", [file + " unavailable", "We couldn’t load a game file. Check your connection and reload."]);
		messages.set(file + " does not match this build. Reload to get the current files.", [file + " does not match this build", "The game files don’t match this version. Reload to get the latest files."]);
	}
	function startProblem(message) {
		const fixed = messages.get(message);
		if (fixed) return {
			cause: fixed[0],
			words: fixed[1]
		};
		const mount = /^Could not mount browser storage \((-?\d+)\)\.$/.exec(message);
		if (mount) return {
			cause: "Browser storage mount failed (" + mount[1] + ")",
			words: "We couldn’t open your saved files. Close other game tabs and reload."
		};
		const status = /^Could not read the multiplayer file list \(HTTP (\d{3})\)\.$/.exec(message);
		if (status) return {
			cause: "Multiplayer file list HTTP " + status[1],
			words: "We couldn’t get the list of game files. Check your connection and reload."
		};
		if (/^(?:Unexpected archive size|Incomplete download|Checksum mismatch) for /.test(message)) return {
			cause: message.split(" for ")[0],
			words: "A game file arrived incomplete or damaged. Reload to download it again."
		};
		if (message.startsWith("Download failed for ")) {
			const code = /\(HTTP (\d{3})\)\.$/.exec(message);
			return {
				cause: code ? "Game archive HTTP " + code[1] : "Game archive download failed",
				words: "We couldn’t download a game file. Check your connection and reload."
			};
		}
		return {
			cause: void 0,
			words: message
		};
	}
	// src/game/status.ts
	function installStatus(page) {
		const events = [];
		const stages = [
			[/^(Checking your|Scanning|Reading|Opening|Mounting|Preparing|Copying|Cached) /, "game files"],
			[/^Starting/, "starting game"],
			[/^(Waiting for server|Requesting a server|Receiving game|Waiting for the first)/, "connecting"],
			[/^Downloading /, "downloading"],
			[/^Loading /, "loading"],
			[/^Saving /, "saving profile"]
		];
		const failures = [
			[/out of memory/i, "out of memory"],
			[/storage|quota|free (?:some )?space|save files/i, "storage"],
			[/does not match this build|out of date|build record/i, "build mismatch"],
			[/too many requests/i, "host busy"],
			[/WebGL|graphics/i, "graphics"],
			[/could not download/i, "download"],
			[/could not save/i, "save failed"]
		];
		function recordStatus(text, error, cause) {
			const event = cause ?? (error ? failures : stages).find(([pattern]) => pattern.test(text))?.[1];
			const label = error ? "error - " + (event ?? "other") : event;
			if (!label || events.at(-1)?.label === label) return;
			if (events.length === 32) events.shift();
			events.push({
				ms: Math.round(performance.now()),
				label
			});
		}
		const saveLog = document.getElementById("saveLog");
		if (saveLog) setRecoveryAction(saveLog, () => {
			const lines = [
				"Multiplayer startup log",
				"Build " + page.engineRecord,
				"Runtime ready " + String(page.runtimeReady),
				"Game started " + String(page.started),
				...events.map((e) => String(e.ms) + " ms  " + e.label)
			];
			const link = document.createElement("a");
			link.download = "multiplayer-log.txt";
			link.href = URL.createObjectURL(new Blob([lines.join("\n") + "\n"], { type: "text/plain" }));
			try {
				link.click();
			} finally {
				setTimeout(() => URL.revokeObjectURL(link.href), 1e3);
			}
		});
		function setMsg(message = "", error = false) {
			if (page.card.active && message) page.log(error ? "warn" : "info", message);
			const problem = error ? startProblem(message) : void 0;
			recordStatus(message, error, problem?.cause);
			page.showLoading({
				message: problem?.words ?? message,
				error
			});
		}
		function showBar(showProgress) {
			page.showLoading({ showProgress });
		}
		function setProgress(done, total, file = "") {
			const fraction = total > 0 ? Math.max(0, Math.min(1, done / total)) : void 0;
			if (page.card.active && !page.started) {
				if (fraction !== void 0) page.card.progress(.05 + .4 * fraction);
				if (file) page.log("debug", file);
			}
			page.showLoading({
				file,
				percent: fraction === void 0 ? void 0 : 100 * fraction
			});
		}
		return {
			setMsg,
			showBar,
			setProgress
		};
	}
	function fmtMB(n) {
		return (n / 1048576).toFixed(1) + " MB";
	}
	function panelUpdates(overlay, render) {
		const root = document.documentElement;
		let pending;
		let scheduled = false;
		function hidden() {
			return overlay.style.display === "none" || root.classList.contains("starting");
		}
		function flush() {
			if (!pending || hidden()) return;
			const patch = pending;
			pending = void 0;
			render(patch);
		}
		const changes = new MutationObserver(flush);
		changes.observe(root, {
			attributes: true,
			attributeFilter: ["class"]
		});
		changes.observe(overlay, {
			attributes: true,
			attributeFilter: ["style"]
		});
		return (patch) => {
			pending = Object.assign(pending ?? {}, patch);
			if (hidden()) return;
			if (patch.error || "disabled" in patch || "setup" in patch || "picking" in patch) flush();
			else if (!scheduled) {
				scheduled = true;
				setTimeout(() => {
					scheduled = false;
					flush();
				}, 16);
			}
		};
	}
	// src/game/files.ts
	function gameFiles(page) {
		const progress = (info) => {
			if (info.phase === "scan") {
				page.setMsg("Checking your game folder…");
				page.showBar(false);
				return;
			}
			if (info.phase === "done") {
				page.showBar(false);
				return;
			}
			if (info.bytesTotal === void 0) return;
			page.showBar(true);
			const verb = info.phase === "skip" ? "Cached" : "Copying";
			page.setMsg(`${verb} ${info.fileIndex}/${info.fileCount}  (${fmtMB(info.bytesDone)} / ${fmtMB(info.bytesTotal)})`);
			page.setProgress(info.bytesDone, info.bytesTotal, info.fileName);
		};
		async function ready() {
			page.showBar(false);
			page.setMsg("Starting…");
			await page.startGame();
		}
		async function copy(files, verb) {
			page.fs.mkdirTree(page.base);
			page.fs.mkdirTree(page.home);
			let total = 0, done = 0, index = 0;
			for (const entry of files) total += "file" in entry ? entry.file.size : entry.size;
			page.showBar(true);
			for (const entry of files) {
				const path = page.base + "/" + entry.path;
				page.fs.mkdirTree(path.slice(0, path.lastIndexOf("/")));
				const file = "file" in entry ? entry.file : await Cod2Fs.readCached(entry);
				page.fs.writeFile(path, new Uint8Array(await file.arrayBuffer()), { canOwn: true });
				done += "file" in entry ? entry.file.size : entry.size;
				page.setMsg(`${verb} ${index + 1}/${files.length} (${fmtMB(done)})`);
				page.setProgress(done, total, entry.path);
				if (index % 8 === 0) await new Promise((resolve) => {
					setTimeout(resolve, 0);
				});
				index++;
			}
		}
		async function fromCache(meta) {
			await page.setupHome();
			page.select(meta.files, page.disk ? "/install" : void 0);
			if (page.disk) for (const file of meta.files) {
				const path = page.base + "/" + file.path;
				page.fs.mkdirTree(path.slice(0, path.lastIndexOf("/")));
				page.fs.symlink("/opfs/" + Cod2Fs.OPFS_ROOT + "/" + (file.storagePath || file.path), path);
			}
			else await copy(meta.files, "Opening");
			await ready();
		}
		async function mountDirect(files) {
			await page.setupHome();
			page.select(files, "/install");
			page.setMsg(`Opening ${files.length} game files…`);
			page.mountPicked(files);
			await ready();
		}
		async function fromHandle(handle) {
			if (page.direct) {
				page.setMsg("Reading your game files…");
				page.showBar(false);
				await mountDirect((await Cod2Fs.enumerateInstall(handle)).files);
			} else await fromCache(await Cod2Fs.ingestHandle(handle, progress));
		}
		async function fromInput(files) {
			const wanted = Cod2Fs.folderFiles(files);
			if (!wanted.length) throw new Error("We couldn’t find the game files in that folder. Choose your Call of Duty 2 folder.");
			if (page.direct) {
				await mountDirect(wanted);
				return;
			}
			if (page.disk) {
				await fromCache(await Cod2Fs.cacheFolderFiles(wanted, progress));
				return;
			}
			await page.setupHome();
			page.select(wanted);
			await copy(wanted, "Loading");
			await ready();
		}
		async function fromSite({ files }) {
			page.setMsg("Preparing game files…");
			page.showBar(true);
			await page.setupHome();
			page.select(files, page.disk ? "/hosted" : void 0);
			const folders = new Set(files.map((file) => file.path.slice(0, file.path.lastIndexOf("/"))));
			for (const folder of folders) page.fs.mkdirTree(page.base + "/" + folder);
			if (!page.disk) page.fs.mkdirTree(page.home);
			await HostedAssets.load(files, (file, bytes) => {
				const path = page.base + "/" + file.path;
				if (page.disk) page.fs.symlink("/opfs/" + HostedAssets.diskDirectory + "/" + file.sha256, path);
				else if (bytes) page.fs.writeFile(path, bytes, { canOwn: true });
				else throw new Error("The browser could not read a game file. Reload to try again.");
			}, (done, total, name) => page.setProgress(done, total, name), page.disk);
			page.showBar(false);
			await page.startGame();
		}
		return {
			fromCache,
			fromHandle,
			fromInput,
			fromSite
		};
	}
	async function chooseFolder(page) {
		const { controls, files } = page;
		const remembers = Cod2Fs.hasFsAccess();
		const cached = page.direct || !Cod2Fs.hasOpfs() ? null : await Cod2Fs.getCacheMeta();
		if (page.fromHome && cached?.files.length) {
			await files.fromCache(cached);
			return;
		}
		const saved = remembers ? await Cod2Fs.getSavedHandle() : void 0;
		const permission = saved ? await Cod2Fs.queryHandlePermission(saved) : void 0;
		let busy = false;
		function disable(disabled) {
			busy = disabled;
			page.showLoading({
				disabled,
				setup: true
			});
		}
		function failed(reason) {
			disable(false);
			page.showLoading({
				showProgress: false,
				file: ""
			});
			page.setMsg(reason instanceof Error && reason.message ? reason.message : String(reason), true);
		}
		function run(action) {
			if (!busy) action().catch(failed);
		}
		async function open(handle) {
			disable(true);
			try {
				await files.fromHandle(handle);
			} catch (error) {
				const [message, offerSetup] = await page.folderMessage(error, handle);
				failed(message);
				page.card.fail(message, offerSetup);
			}
		}
		async function pick() {
			if (!remembers) {
				page.showLoading({ picking: true });
				controls.input.click();
				return;
			}
			busy = true;
			let handle;
			try {
				handle = await Cod2Fs.pickDirectory();
			} catch (error) {
				if (error instanceof DOMException && error.name === "AbortError") return;
				throw error;
			} finally {
				busy = false;
			}
			await open(handle);
		}
		let resume;
		controls.pick.addEventListener("click", () => run(pick));
		controls.change.addEventListener("click", () => run(pick));
		controls.resume.addEventListener("click", () => {
			if (resume) run(resume);
		});
		controls.input.addEventListener("change", () => {
			const chosen = Array.from(controls.input.files ?? []);
			controls.input.value = "";
			if (chosen.length) run(async () => {
				disable(true);
				await files.fromInput(chosen);
			});
		});
		controls.clear.addEventListener("click", () => run(async () => {
			disable(true);
			await Cod2Fs.clearCache();
			resume = void 0;
			page.showLoading({
				resume: "",
				change: false,
				picking: false
			});
			await Cod2Fs.forgetHandle();
			page.setMsg("Cache cleared. Choose your game folder.");
			page.showLoading({ clear: false });
			disable(false);
		}));
		if (saved && permission === "granted") {
			page.showLoading({
				change: true,
				clear: true
			});
			await open(saved);
			return;
		}
		if (saved && permission === "prompt") {
			resume = async () => {
				disable(true);
				if (await Cod2Fs.requestHandlePermission(saved) === "granted") await open(saved);
				else if (cached) await files.fromCache(cached);
				else throw new Error("Allow access to your game folder or choose another folder.");
			};
			page.showLoading({
				resume: "Use This Folder",
				change: true,
				clear: true
			});
			page.setMsg("Allow access to “" + (saved.name || "your game folder") + "” again." + (cached ? " Without access, the game uses the copy in this browser." : ""));
			page.card.close();
		} else if (cached) {
			resume = async () => {
				disable(true);
				await files.fromCache(cached);
			};
			page.showLoading({
				resume: "Play from Cache",
				change: remembers,
				clear: true
			});
			page.setMsg("Play from the copy in this browser or choose a folder to update it.");
			page.card.close();
		} else {
			page.setMsg("Install Call of Duty 2 with Steam on a PC, then choose the folder you installed it in.");
			page.card.fail("Your game files aren’t in this browser. Set up again to add them.", true);
		}
		disable(false);
	}
	// src/game/display.ts
	function watchTouchViewport(canvas, signal, refit) {
		const view = window.visualViewport;
		let width = window.innerWidth, height = window.innerHeight, timer;
		function update() {
			canvas.style.setProperty("--visible-width", String(view?.width ?? window.innerWidth) + "px");
			canvas.style.setProperty("--visible-height", String(view?.height ?? window.innerHeight) + "px");
			canvas.style.setProperty("--visible-left", String(view?.offsetLeft ?? 0) + "px");
			canvas.style.setProperty("--visible-top", String(view?.offsetTop ?? 0) + "px");
			if (width !== window.innerWidth || height !== window.innerHeight) {
				width = window.innerWidth;
				height = window.innerHeight;
				clearTimeout(timer);
				timer = setTimeout(refit, 200);
			}
		}
		window.addEventListener("resize", update, {
			capture: true,
			signal
		});
		view?.addEventListener("resize", update, { signal });
		view?.addEventListener("scroll", update, { signal });
		signal.addEventListener("abort", () => clearTimeout(timer), { once: true });
		update();
	}
	function canvasSize(canvas, page) {
		let publishCanvasSize;
		function watchCanvasSize(refit) {
			const publish = page.publish();
			if (!publish || typeof ResizeObserver !== "function") return;
			const signal = page.signal();
			if (refit) watchTouchViewport(canvas, signal, refit);
			publishCanvasSize = () => {
				const rect = canvas.getBoundingClientRect();
				publish(rect.width, rect.height);
			};
			const observer = new ResizeObserver(publishCanvasSize);
			observer.observe(canvas);
			window.addEventListener("resize", publishCanvasSize, {
				capture: true,
				signal
			});
			document.addEventListener("fullscreenchange", publishCanvasSize, {
				capture: true,
				signal
			});
			signal.addEventListener("abort", () => {
				observer.disconnect();
				publishCanvasSize = void 0;
			}, { once: true });
			publishCanvasSize();
		}
		function fitCanvas(width, height) {
			const aspect = width / Math.max(1, height);
			canvas.style.setProperty("--canvas-width", String(100 * aspect) + "vh");
			canvas.style.setProperty("--canvas-height", String(100 / aspect) + "vw");
			canvas.style.setProperty("--canvas-aspect", String(aspect));
			publishCanvasSize?.();
		}
		return {
			watchCanvasSize,
			fitCanvas
		};
	}
	function watchDisplayRate(failed, report) {
		let last = NaN, elapsed = 0, candidate = 0, reported = 0, uncertain = 0;
		const intervals = [];
		function sample(now) {
			if (failed()) return;
			requestAnimationFrame(sample);
			const dt = now - last;
			last = now;
			if (document.hidden || !(dt > 0)) {
				elapsed = intervals.length = candidate = uncertain = 0;
				return;
			}
			intervals.push(dt);
			elapsed += dt;
			if (elapsed < 1e3) return;
			intervals.sort((a, b) => a - b);
			const median = intervals[intervals.length >> 1];
			const tolerance = intervals.every((ms) => Math.abs(ms - Math.round(ms)) < .001) ? 1.05 : .25;
			let count = 0, total = 0;
			for (const ms of intervals) if (Math.abs(ms - median) <= tolerance) {
				total += ms;
				++count;
			}
			const hz = (intervals.at(-1) ?? Infinity) < 100 && count >= intervals.length * .95 ? Math.round(1e3 * count / total) : 0;
			elapsed = intervals.length = 0;
			const stable = hz !== 0 && hz === candidate;
			candidate = hz;
			if (stable) uncertain = 0;
			else if (++uncertain < 3) return;
			const rate = stable ? hz : 0;
			if (rate !== reported) {
				report(rate);
				reported = rate;
			}
		}
		requestAnimationFrame(sample);
	}
	function frameMeter(overlay) {
		if (!new URLSearchParams(location.search).has("perf")) return;
		const label = document.getElementById("frameMeter");
		if (!label) return;
		let last = 0, times = [];
		return function(now = performance.timeOrigin + performance.now()) {
			if (document.hidden || overlay.style.display !== "none") {
				last = 0;
				times = [];
				label.hidden = true;
				return;
			}
			if (last) times.push(now - last);
			last = now;
			if (times.length < 60) return;
			const fps = 1e3 * times.length / times.reduce((a, b) => a + b, 0);
			const sorted = times.toSorted((a, b) => a - b);
			const p95 = sorted[Math.ceil(sorted.length * .95) - 1];
			label.hidden = false;
			label.textContent = fps.toFixed(1) + " FPS · p95 " + p95.toFixed(1) + " ms";
			times = [];
		};
	}
	function graphicsProgress(page) {
		const stages = /* @__PURE__ */ new Map();
		let failedStages = 0;
		let latestStage = "";
		let scheduled = false;
		function shaderResult(name, profile, ok) {
			const key = profile + "/" + name;
			if (stages.get(key) === false) failedStages--;
			stages.set(key, ok);
			if (!ok) failedStages++;
			latestStage = name;
			if (scheduled) return;
			scheduled = true;
			requestAnimationFrame(() => {
				scheduled = false;
				page.shaderLine.hidden = page.fromHome();
				page.shaderLine.textContent = `Material stages · ${stages.size - failedStages} loaded · ${failedStages} failed · ${latestStage}`;
			});
		}
		const programs = /* @__PURE__ */ new Map();
		function gpuProgramResult(name, linked, total) {
			programs.set(name, linked);
			const count = [...programs.values()].filter(Boolean).length;
			page.progress.max = total;
			page.progress.value = count;
			page.advance(.5 + .45 * count / Math.max(1, total));
			const names = [...programs].map(([program, ok]) => ok ? program : program + " failed");
			page.status.textContent = `${count}/${page.progress.max} linked · ${names.join(", ")}`;
		}
		return {
			shaderResult,
			gpuProgramResult
		};
	}
	// src/game/card.ts
	var LaunchCard = class {
		frame = null;
		target;
		value = 0;
		pending = {};
		keyTimer;
		generation = 0;
		keysSilent = false;
		open(home) {
			if (this.frame || !home) return;
			const url = new URL(home);
			url.search = "start";
			url.hash = "";
			const frame = document.createElement("iframe");
			this.frame = frame;
			frame.id = "startCard";
			frame.title = "Starting Call of Duty 2";
			frame.src = url.href;
			frame.addEventListener("load", () => {
				if (frame !== this.frame) return;
				try {
					this.target = frame.contentWindow?.cod2Start;
				} catch {
					this.close();
					return;
				}
				if (!this.target) {
					this.close();
					return;
				}
				this.send({});
			}, { once: true });
			document.documentElement.classList.add("starting");
			document.body.append(frame);
		}
		get active() {
			return !!this.frame;
		}
		send(patch) {
			Object.assign(this.pending, patch);
			if (!this.target) return;
			try {
				this.target.update(this.pending);
			} catch {
				this.close();
				return;
			}
			this.pending = {};
		}
		progress(value) {
			if (!this.frame || !(value > this.value)) return;
			const previous = Math.round(this.value * 100);
			this.value = Math.min(.97, value);
			if (Math.round(this.value * 100) !== previous) this.send({ progress: this.value });
		}
		step() {
			const current = Math.max(this.value, .5);
			this.progress(current + (.97 - current) * .15);
		}
		cancelWait() {
			clearTimeout(this.keyTimer);
			this.generation++;
		}
		waiting(detail, forKey = false, askKeys) {
			this.cancelWait();
			this.showSilence(false);
			this.send({
				detail,
				offerSetup: false
			});
			if (!forKey && askKeys) this.watchKeys(askKeys, this.generation, 1e4);
			if (forKey) this.keyTimer = setTimeout(() => {
				this.send({
					detail: "The server hasn’t accepted your CD key yet.",
					offerSetup: "key"
				});
			}, 2e4);
		}
		watchKeys(ask, generation, pause) {
			this.keyTimer = setTimeout(() => {
				this.checkKeys(ask, generation);
			}, pause);
		}
		async checkKeys(ask, generation) {
			let answer;
			try {
				answer = await ask();
			} catch {}
			if (generation !== this.generation) return;
			this.showSilence(answer === "silent");
			if (answer !== null) this.watchKeys(ask, generation, 2e3);
		}
		showSilence(keysSilent) {
			if (keysSilent !== this.keysSilent) {
				this.keysSilent = keysSilent;
				this.send({ keysSilent });
			}
		}
		fail(message, offerSetup = false, server) {
			if (!this.frame) return;
			this.cancelWait();
			this.send({
				failed: startProblem(message).words,
				offerSetup,
				server
			});
		}
		press(event) {
			try {
				if (!this.target?.press(event)) return;
			} catch {
				return;
			}
			event.preventDefault();
			event.stopImmediatePropagation();
		}
		close() {
			if (!this.frame) return;
			this.cancelWait();
			this.frame.remove();
			this.frame = null;
			this.target = void 0;
			this.value = 0;
			this.pending = {};
			this.keysSilent = false;
			document.documentElement.classList.remove("starting");
		}
	};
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
	// src/game/boot.ts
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
	// src/lib/targets.ts
	function isNode(target) {
		return target !== null && target !== void 0 && "nodeType" in target && typeof target.nodeType === "number";
	}
	function isElement(target) {
		return isNode(target) && target.nodeType === 1;
	}
	function isHtmlElement(target) {
		return isElement(target) && target.namespaceURI === "http://www.w3.org/1999/xhtml";
	}
	// src/game/runtime.ts
	function element(id, tag) {
		const found = document.getElementById(id);
		if (!found || tag && found.localName !== tag) throw new Error("Missing game control " + id);
		return found;
	}
	var loadError = "Could not load the game files. Check your connection and restart the client.";
	function watchErrors(page, report) {
		window.addEventListener("error", (event) => {
			if (!page.runtimeReady && isHtmlElement(event.target) && event.target.localName === "script") report(loadError);
			else if (!page.runtimeReady && event.filename && event.filename === window.Module.mainScriptUrlOrBlob) report(event.error || loadError);
			else if (page.started && event.error) report(event.error);
		}, true);
	}
	function keyControls(playerKeys, canvas, transport) {
		const keyStatus = element("keyStorageStatus");
		async function forget() {
			window.Module._cod2_forget_player_key();
			try {
				await playerKeys.forget();
				keyStatus.textContent = "Saved key removed.";
			} catch {
				keyStatus.textContent = "Could not remove the saved key from browser storage.";
			}
			canvas.focus();
		}
		element("forgetPlayerKey", "button").onclick = () => {
			forget();
		};
		return {
			keyStatus,
			callbacks: {
				rememberPlayerKey(value) {
					playerKeys.save(value).then(() => {
						keyStatus.textContent = "Key saved in this browser.";
					}, () => {
						keyStatus.textContent = "The key is available for this session only.";
					});
				},
				playerKeyMenu(open) {
					element("keyPrivacy").hidden = !open;
					if (!open) return;
					const relay = transport.routeURL;
					const recipients = relay ? "Multiplayer authorization sends your key through " + relay.host + " to cod2master.activision.com over UDP. The game server receives a key digest." : "No multiplayer relay is configured.";
					element("keyRecipients").textContent = "This browser stores your key encrypted. " + recipients;
				}
			}
		};
	}
	function buildArgs(page) {
		page.GAME_ARGS = [
			"+set",
			"fs_basepath",
			page.FS_BASEPATH,
			"+set",
			"fs_homepath",
			page.FS_HOMEPATH
		];
		page.Module.arguments = page.GAME_ARGS;
	}
	async function afterRuntime(page) {
		page.runtimeReady = true;
		const { Module: engine, transport, gameLaunch } = page;
		transport.onPacket = engine._cod2_web_packet_ready;
		const disk = page.isWasmfsBuild();
		const direct = typeof engine.mountPickedFiles === "function";
		if (disk) {
			if (!Cod2Fs.hasOpfs()) throw new Error("Game files need browser storage. Allow site storage or try another browser, then reload.");
			page.FS_BASEPATH = "/opfs/cod2";
			page.FS_HOMEPATH = "/opfs/home";
		}
		buildArgs(page);
		const hosted = await HostedAssets.manifest();
		page.gameRelay ||= await GameLaunch.siteRelay(gameLaunch?.relay ?? null) || hosted?.relay;
		transport.configureRuntime(page.gameRelay, engine);
		if (gameLaunch?.address) await transport.checkJoin(gameLaunch.address);
		const files = gameFiles({
			disk,
			direct,
			fs: page.FS,
			home: page.FS_HOMEPATH,
			get base() {
				return page.FS_BASEPATH;
			},
			select(installed, base) {
				page.installFiles = installed;
				if (base) {
					page.FS_BASEPATH = base;
					buildArgs(page);
				}
			},
			mountPicked(picked) {
				engine.mountPickedFiles?.(page.FS_BASEPATH, picked);
			},
			setupHome: page.setupHome,
			setMsg: (...args) => page.setMsg(...args),
			showBar: (...args) => page.showBar(...args),
			setProgress: page.setProgress,
			startGame: () => startGame(page)
		});
		if (hosted) {
			page.hostedHostRelay ||= hosted.hostRelay;
			await files.fromSite(hosted);
			return;
		}
		await chooseFolder({
			direct,
			fromHome: !!gameLaunch,
			files,
			card: page.cod2StartCard,
			controls: {
				pick: element("pickBtn", "button"),
				change: element("changeBtn", "button"),
				clear: element("clearBtn", "button"),
				resume: element("resumeBtn", "button"),
				input: element("folderInput", "input")
			},
			showLoading: (...args) => page.showLoading(...args),
			setMsg: (...args) => page.setMsg(...args),
			folderMessage: page.folderMessage
		});
	}
	function session() {
		const params = new URLSearchParams(location.search);
		return {
			gameLaunch: null,
			gameRelay: params.get("relay") ?? void 0,
			hostedHostRelay: params.get("hostRelay") ?? void 0,
			FS_BASEPATH: "/cod2",
			FS_HOMEPATH: "/cod2home",
			GAME_ARGS: [],
			installFiles: [],
			connectionState: 0,
			started: false,
			runtimeReady: false,
			failed: false
		};
	}
	function initialize(view, output, launcher, edition, brand) {
		const overlay = element("overlay");
		const showLoading = panelUpdates(overlay, view.mount(element("panel"), launcher));
		const canvas = element("canvas", "canvas");
		canvas.addEventListener("contextmenu", (event) => event.preventDefault());
		const inputEvents = new AbortController();
		const { watchCanvasSize, fitCanvas } = canvasSize(canvas, {
			publish: () => window.Module._cod2_web_canvas_size,
			signal: () => inputEvents.signal
		});
		fitCanvas(canvas.width, canvas.height);
		const engineRecord = document.querySelector("meta[name=\"cod2-engine-record\"]")?.content ?? "";
		const startCard = new LaunchCard();
		window.cod2StartCard = startCard;
		const state = {
			...session(),
			canvas,
			overlay,
			showLoading,
			inputEvents,
			watchCanvasSize() {
				watchCanvasSize(touchCapture ? () => window.Module._cod2_web_fit_display() : void 0);
			},
			GameEdition: edition,
			GameBrand: brand,
			cod2StartCard: startCard,
			get Module() {
				return window.Module;
			},
			get FS() {
				return FS;
			},
			get cod2HostPanel() {
				return window.cod2HostPanel;
			},
			set cod2HostPanel(value) {
				window.cod2HostPanel = value;
			},
			get cod2HostedServer() {
				return window.cod2HostedServer;
			},
			set cod2HostedServer(value) {
				window.cod2HostedServer = value;
			},
			isWasmfsBuild() {
				return typeof window.Module._cod2_mount_opfs === "function";
			},
			watchDisplayRate() {
				watchDisplayRate(() => state.failed, (rate) => window.Module._Sys_WebSetDisplayRate(rate));
			}
		};
		function acceptsGameInput() {
			return state.started && !state.failed && overlay.style.display === "none";
		}
		const status = installStatus({
			engineRecord,
			card: startCard,
			showLoading,
			log(level, message) {
				output[level]("[startup]", message);
			},
			get runtimeReady() {
				return state.runtimeReady;
			},
			get started() {
				return state.started;
			}
		});
		const voiceInput = typeof CoD2VoiceInput === "undefined" ? null : new CoD2VoiceInput(() => acceptsGameInput() && state.connectionState === 8 && document.hasFocus() && !document.hidden && document.pointerLockElement === canvas);
		Object.assign(window, { Module: { noInitialRun: true } });
		const base = Object.assign(state, status, {
			console: output,
			voiceInput,
			gameCommand(text) {
				network.hosting.gameCommand(text);
			}
		});
		const { startupError, folderMessage } = gameFailure(base);
		const server = serverFailure(base, startupError);
		setRecoveryAction(element("retry", "button"), () => location.reload());
		if (typeof GameLaunch === "undefined" || typeof HostedAssets === "undefined" || typeof HostedAssets.download !== "function" || typeof PlayerKeyStore === "undefined" || typeof CoD2GameTransport === "undefined" || !voiceInput || typeof Cod2Fs === "undefined") {
			startupError(loadError);
			return;
		}
		watchErrors(state, startupError);
		const graphics = graphicsProgress({
			shaderLine: element("shaders"),
			progress: element("gpuProgress", "progress"),
			status: element("gpuStatus"),
			fromHome: () => !!state.gameLaunch,
			advance: (value) => startCard.progress(value)
		});
		const transport = new CoD2GameTransport();
		const playerKeys = new PlayerKeyStore();
		const keys = keyControls(playerKeys, canvas, transport);
		const profile = playerProfile(base);
		let touchCapture;
		const input = installInput({
			canvas,
			signal: inputEvents.signal,
			voiceInput,
			startCard,
			acceptsGameInput,
			get engine() {
				return window.Module;
			},
			get connectionState() {
				return state.connectionState;
			},
			get failed() {
				return state.failed;
			},
			get touchCapture() {
				return touchCapture;
			},
			showHost() {
				state.cod2HostPanel?.show();
			}
		});
		const page = Object.assign(base, server, {
			startupError,
			folderMessage,
			profile,
			setupHome: profile.setupHome,
			hasActiveProfile: profile.hasActiveProfile,
			returnHome: profile.returnHome,
			transport,
			playerKeys,
			keyStatus: keys.keyStatus,
			voiceInput,
			input,
			acceptsGameInput
		});
		const network = multiplayer(page);
		const play = Object.assign(page, {
			hosting: network.hosting,
			connection: network.connection
		});
		function updateVisibility() {
			window.Module._Sys_WebSetPageHidden(document.hidden ? 1 : 0);
			network.connection.enableBackgroundHost();
		}
		const callbacks = {
			voiceInput,
			gameLifetime: inputEvents.signal,
			canvas,
			arguments: state.GAME_ARGS,
			gameTransport: transport,
			...network.callbacks,
			...input.callbacks,
			...keys.callbacks,
			...graphics,
			fitCanvas,
			renderFrame: frameMeter(overlay),
			openGameURL(text) {
				openGameURL(element("openGameLink", "a"), text, brand?.releasePage);
			},
			gameQuit() {
				return gameQuit(play);
			},
			serverError(reason, map) {
				state.cod2HostedServer?.broke(reason, map);
			},
			startupError,
			onAbort: startupError,
			configSaved: profile.configSaved,
			loadingStage(stage) {
				if (state.failed) return;
				status.setMsg("Loading " + stage.replace(/^\s*-\s*/, "") + "…");
				startCard.step();
			},
			print(line) {
				output.log(line);
				server.hearRefusal(line);
				window.Module.gameWrote?.(line);
				state.cod2HostedServer?.add(line);
			},
			printErr(line) {
				output.error(line);
				window.Module.gameWrote?.(line);
				state.cod2HostedServer?.add(line);
			},
			archiveProgress: downloadProgress({
				get failed() {
					return state.failed;
				},
				engine: window.Module,
				overlay,
				notice: element("downloadError"),
				showLoading,
				showBar: status.showBar,
				setProgress: status.setProgress,
				setMsg: status.setMsg
			}),
			onRuntimeInitialized() {
				document.addEventListener("visibilitychange", updateVisibility);
				updateVisibility();
				afterRuntime(page).catch(startupError);
			}
		};
		Object.assign(window.Module, callbacks);
		loadEngine(engineRecord, window.Module, (home) => startCard.open(home), (request, touch) => {
			state.gameLaunch = request;
			if (request && touch) {
				window.Module.touchViewport = true;
				touchCapture = TouchControls.install({
					scope: request.scope,
					canvas,
					module: window.Module,
					command: network.hosting.gameCommand,
					accepts: acceptsGameInput,
					signal: inputEvents.signal
				});
			}
			if (request) brand?.keepRecord(window.Module, request);
		}).catch(startupError);
	}
	exports.LaunchCard = LaunchCard;
	exports.acquireHome = acquireHome;
	exports.canvasSize = canvasSize;
	exports.chooseFolder = chooseFolder;
	exports.clientState = clientState;
	exports.currentBuild = currentBuild;
	exports.downloadProgress = downloadProgress;
	exports.enterGame = enterGame;
	exports.fmtMB = fmtMB;
	exports.frameMeter = frameMeter;
	exports.gameFailure = gameFailure;
	exports.gameFiles = gameFiles;
	exports.gameQuit = gameQuit;
	exports.graphicsProgress = graphicsProgress;
	exports.initialize = initialize;
	exports.installConnection = installConnection;
	exports.installHosting = installHosting;
	exports.installInput = installInput;
	exports.installStatus = installStatus;
	exports.loadEngine = loadEngine;
	exports.matchHost = matchHost;
	exports.mountHome = mountHome;
	exports.multiplayer = multiplayer;
	exports.openGameURL = openGameURL;
	exports.panelUpdates = panelUpdates;
	exports.passwordAnswer = passwordAnswer;
	exports.playerProfile = playerProfile;
	exports.serverFailure = serverFailure;
	exports.startGame = startGame;
	exports.verifiedFile = verifiedFile;
	exports.watchDisplayRate = watchDisplayRate;
	exports.watchErrors = watchErrors;
	return exports;
})({});
// export-begin: app
var GameBrand = (function(exports) {
	Object.defineProperty(exports, Symbol.toStringTag, { value: "Module" });
	// src/game/brand.ts
	var releasePage = "https://github.com/cod2unbound/cod2-unbound/releases";
	var guide = "https://cod2unbound.com/guides";
	var tooManySettings = "This config has too many settings for Original 1.3. Choose CoD2x on Home or use a smaller config.";
	function keepRecord(engine, launch, load = async (url) => {
		await import(url);
	}) {
		const early = [];
		engine.gameWrote = (line) => {
			if (early.length < 5e3) early.push(line);
		};
		const mounted = new Promise((resolve) => {
			engine.homeMounted = resolve;
		});
		async function connect() {
			await load(new URL("home-game-record.js", launch.home).href);
			const record = new CoD2GameRecord(launch.scope);
			for (const line of early) record.line(line);
			engine.gameWrote = (line) => record.line(line);
			engine.gameMinute = (text) => record.minute(text);
			engine.gameStopped = (reason) => {
				let minute = "";
				try {
					minute = engine.ccall("cod2_last_minute", "string", [], []);
				} catch {}
				record.stopped(reason, !!engine._cod2_set_local_identity, minute);
			};
			engine.gameClosed = () => record.closed();
			await mounted;
			record.open();
		}
		connect().catch(() => {
			engine.gameWrote = null;
		});
	}
	exports.guide = guide;
	exports.keepRecord = keepRecord;
	exports.releasePage = releasePage;
	exports.tooManySettings = tooManySettings;
	return exports;
})({});
// export-end
// export-begin: codx
var GameEdition = (function(exports) {
	Object.defineProperty(exports, Symbol.toStringTag, { value: "Module" });
	// src/game/edition.ts
	function detail(reason) {
		return reason instanceof Error ? reason.message : String(reason);
	}
	async function place(home, extended, files, warn) {
		if (!home) return;
		try {
			await Cod2Fs.cod2xFiles.place(home, extended && !Cod2Fs.cod2xFiles.isIn(files));
		} catch (error) {
			warn("CoD2x menus and icons: " + detail(error));
		}
	}
	async function rawMouse(home, script, warn) {
		try {
			if (home) await Cod2Fs.putRawMouseRight(home);
		} catch (error) {
			warn("Raw mouse in older profiles: " + detail(error));
		}
		try {
			const mode = await Cod2Fs.rawMouse(home, script);
			return mode === null ? [] : [
				"+set",
				"m_rinput",
				mode
			];
		} catch (error) {
			warn("Raw mouse: " + detail(error));
			return [];
		}
	}
	function ownMenus(home) {
		return Cod2Fs.cod2xFiles.placed(home);
	}
	async function localRoute(transport, warn) {
		if (!transport.acceptIdentity || !transport.routeURL || transport.pageHost !== "127.0.0.1") return;
		try {
			await transport.ensureRoute();
		} catch {
			warn("Local CoD2x relay unavailable. Continuing offline.");
		} finally {
			transport.close();
		}
	}
	function extended(engine) {
		return typeof engine === "object" && engine !== null && "_cod2_set_local_identity" in engine && !!engine._cod2_set_local_identity;
	}
	function nameForEngine(engine) {
		return extended(engine) ? "cod2x" : "stock";
	}
	exports.extended = extended;
	exports.localRoute = localRoute;
	exports.nameForEngine = nameForEngine;
	exports.ownMenus = ownMenus;
	exports.place = place;
	exports.rawMouse = rawMouse;
	return exports;
})({});
// export-end
