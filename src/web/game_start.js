// Generated from launcher/src/game/start.ts by launcher/scripts/build.mjs.
var GameStart = (function(exports) {
	Object.defineProperty(exports, Symbol.toStringTag, { value: "Module" });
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
	exports.loadEngine = loadEngine;
	exports.mountHome = mountHome;
	exports.verifiedFile = verifiedFile;
	return exports;
})({});
