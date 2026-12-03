# How Old2Web launches CoD2 and what Unbound can reuse

Research snapshot, 3 December 2026. Scope is multiplayer on stock and CoD2x servers, with the original presentation, responsive loading and high frame rates.

## What happens when someone clicks Play

Old2Web can start for a player who has never selected a game folder. Its running host reported the multiplayer variant ready and all 15 files valid. I requested four bytes of its bootstrap IWD. The service returned HTTP 206, bytes 0–3 of 4,059, and the ZIP signature used by IWDs. The launcher markup also contains an installation form. The adapter checks whether the host has the files before launching. The form alone gives a misleading picture of the player experience. These checks cover the live public host, manifests and client source. A complete cold-cache match and the private server implementation were outside this measurement. [Host status](https://old2web.top/game-data/status?variant=cod2-mp) · [Data manifest](https://old2web.top/wasm-game-data.json) · [Client adapter](https://old2web.top/native-game-adapter.js)

1. The HTML loads a shared bootstrap, selects the CoD2 multiplayer variant and reads its configuration. The game adapter starts fetching the engine while checking the archive cache. It delays creating the engine heap until the asset preparation step finishes, reducing peak memory pressure. [Bootstrap](https://old2web.top/shared-shell/wasm-game-bootstrap.js) · [Game configuration](https://old2web.top/wasm-game.json) · [Adapter](https://old2web.top/native-game-adapter.js)
2. The operator has already compiled the game. I fetched the 867,002-byte JavaScript runtime and 2,673,965-byte Wasm module. Both SHA-256 digests matched the deployment manifest. The browser compiles the Wasm module for the local CPU and the graphics driver compiles the shaders. Maps, animations, sounds and textures arrive as separate data. The build manifest reports an unknown source revision, so the public GitHub checkout cannot identify the exact running source. [Build information](https://old2web.top/build-info.json) · [Generated JavaScript](https://old2web.top/cod2.js)
3. The 15 manifest entries total **1,234,613,813 bytes**. Three bootstrap, compatibility and localization entries together occupy 46,707 bytes. Twelve web IWDs account for the rest. The adapter checks local entries and downloads missing ones from same-origin file URLs. It supports streaming the response to the origin-private file system (OPFS), validating downloaded content in a worker and reading large stored archives in chunks. Its lazy-read cutoff is 128 MiB and its chunk cache limit is 32 MiB. Capability-dependent fallbacks can copy archives into memory. Lazy reads reduce resident memory. They do not establish that the launcher can start a first match after fetching only one map. [Data manifest](https://old2web.top/wasm-game-data.json) · [Download, verification and mounting code](https://old2web.top/native-game-adapter.js)
4. The distinction matters for first impressions. At a sustained 100 Mbit/s the listed payload alone takes about **99 seconds**. At 25 Mbit/s it takes **6 minutes 35 seconds**. These are arithmetic estimates before overhead, verification or startup. A repeat visit can reuse verified files. Browser storage can be evicted, so a warm start must tolerate a missing archive. [Data manifest](https://old2web.top/wasm-game-data.json) · [Browser storage behavior](https://developer.mozilla.org/en-US/docs/Web/API/Storage_API/Storage_quotas_and_eviction_criteria)
5. The adapter explicitly requests the engine's DX7 preference. The shipped Wasm imports graphics calls and game-network functions, including WebNet_Open, WebNet_Send and WebNet_Receive. Its generated JavaScript implements relay connections, supports a worker with shared queues and contains an optional unordered WebRTC data channel with zero retransmissions. WebSocket fallback exists. This establishes the implemented choices. I did not measure which transport a live session negotiated. Native server access depends on a gateway with a UDP-facing side. [Adapter](https://old2web.top/native-game-adapter.js) · [Network runtime](https://old2web.top/cod2.js) · [Emscripten networking](https://emscripten.org/docs/porting/networking.html)
6. Its progress display assigns 92 percent to downloading and the next seven points to mounting. It sets 100 before calling the native game entry point. Its performance meter, separately, checks whether the render backend actually submitted a frame and can use GPU timer queries. Both are revealing design choices. For Unbound, shader completion and first playable snapshot deserve their own milestones after file preparation. [Adapter](https://old2web.top/native-game-adapter.js)

## What other games teach us

| Project | How it gets into a browser | Lesson for Unbound |
| --- | --- | --- |
| [tonga54/cod2-wasm](https://github.com/tonga54/cod2-wasm) | Reconstructed CoD2, native dedicated servers, browser-specific content and gameplay changes. Its rendering work retains static vertex data on the GPU, moves packed-color swizzling into the vertex shader and reuses validated index bounds. | Closest performance comparison. Reproduce the renderer measurements with our own engine and assets. Its customized rules and archives require independent stock-server testing. [Performance captures](https://github.com/tonga54/cod2-wasm/blob/a0227c070b01b4adeb9c20c61f0a3bea3c3d3d26/docs/PERFORMANCE_2026-10-16.md) |
| [QuakeJS](https://github.com/inolen/quakejs) | Compiles ioquake3 with Emscripten. An offline repacker walks asset dependencies and emits map-specific PK3s that a separate HTTP service hosts. Its original WebSocket multiplayer uses compatible web builds at both ends. | Separate content delivery from match traffic. Reuse the map-dependency idea. Its original networking architecture does not meet the requirement to join an unchanged native CoD2 server. [Repacker](https://github.com/inolen/quakejs/blob/master/bin/repak.js) |
| [Sour](https://github.com/cfoust/sour) | Ports Sauerbraten to WebGL2 and proxies browser traffic over WebSocket. Its first packager traced file opens and missed demand-loaded content. Its replacement reads map faces and recursively reads configuration to resolve textures, models, sounds and skyboxes. | A single Toujane run cannot prove a package complete. Include dependencies from both factions, all loadouts, quality settings, effects and scripts. Use runtime file access to test an independently generated inventory. [Asset pipeline](https://github.com/cfoust/sour/blob/main/assets/README.md) |
| [BananaBread](https://github.com/kripken/BananaBread) | Ports the C++ Cube 2 engine through Emscripten with shader-based visuals including lightmaps, animated models and water. Its authors point to Sour for subsequent multiplayer work. | Browser graphics can preserve authored lighting and animation. Assess those passes separately from networking. The CPU engine port alone cannot demonstrate visual fidelity. |
| [OpenLara](https://github.com/XProger/OpenLara) | Its public WebGL build ships with a Tomb Raider demo level. | A fully playable, bounded first download can demonstrate fidelity better than an empty menu. For CoD2, the equivalent is an entire multiplayer round on one map, including the other team's assets and the map transition. |
| [Godot web export](https://docs.godotengine.org/en/stable/tutorials/export/exporting_for_web.html) | A general game engine ships an exported runtime and project pack. The web target uses WebGL2 and has single-threaded and threaded deployment options. Threaded deployment requires cross-origin isolation. | Treat shared-memory workers as a deployment decision. Verify the real host, audio startup, browser focus and input together. A local threaded benchmark establishes little about an embedded or differently hosted release. |

## Graphics and high frame rates

The most relevant published benchmark is the CoD2 fork's Carentan test. The author fixed the camera, weapon, resolution and quality settings, warmed up for 12 seconds and captured 600 frames per window in Chrome on an Apple M4 at 1280 × 720. In the last consecutive before/after pair, hip-fire rose from 138.6 to 177.0 FPS and aiming rose from 125.9 to 149.9. Aiming p95 frame time **worsened** from 10.86 to 12.14 ms. Browser refresh limits had been disabled for QA. The results show a concrete CPU opportunity and how an average can hide a regression. They are the author's measurements of that fork. Old2Web's 250 setting is an engine cap. Unbound has no validated FPS result from this investigation. [Test method and all runs](https://github.com/tonga54/cod2-wasm/blob/a0227c070b01b4adeb9c20c61f0a3bea3c3d3d26/docs/PERFORMANCE_2026-10-16.md) · [Live adapter defaults](https://old2web.top/native-game-adapter.js)

Our current indexed WebGL2 compatibility path scans the indices for their maximum, allocates a temporary vertex array, converts every vertex up to that maximum and streams it to the GPU on each draw. With ordinary triangles it also copies the index array before uploading. A static wall can pay this cost repeatedly. The first experiment I would run is to retain immutable BSP vertex and index buffers on the GPU, track mutations separately for dynamic geometry, and decode color channel layout in the shader. Measure packed bytes, uploaded bytes, draw count and CPU time per frame alongside framebuffer comparisons. A new graphics API would still pay for unnecessary CPU copying if this code ran ahead of it. [Local draw implementation](../../src/web/webgl2_compat.c) · [Emscripten graphics optimization guidance](https://emscripten.org/docs/optimizing/Optimizing-WebGL.html)

DX9 fidelity is a separate engineering target. Old2Web selects DX7 and therefore gives limited evidence about the more expensive DX9 passes. The local decompilation project records a native macOS comparison against Windows 1.3 across 20 views and four maps. Reuse its camera poses and images. Compare the opaque world and depth first, then lightmaps, decals, sky, character skinning, first-person weapon, alpha-tested foliage and effects. A black frame with a correct HUD can give excellent timings while drawing the wrong scene. The native reference is documented in the [decompilation README](../../../cod2-decomp/README.md).

For shader progress, count unique linked programs required for the selected map and report completed versus requested. Track asset bytes and server connection state separately. The current Toujane counter observed 152 stage events in the compatibility path. That count does not establish 152 distinct finished GPU programs. With KHR_parallel_shader_compile, issue independent compile/link requests together, poll completion on later frames and inspect errors after completion. Where the extension is absent, use smaller batches and allow the launcher to paint between them. Measure first-use stalls after spawn too, especially smoke, scopes and weapon changes. [Khronos extension specification](https://registry.khronos.org/webgl/extensions/KHR_parallel_shader_compile/) · [Local WebGL implementation](../../src/web/webgl2_compat.c)

## What I would build for 0.7

1. **One-click play on a provisioned host.** Give the launcher a versioned manifest of content the operator can serve. The player chooses a server and presses Play. The launcher checks its cache, downloads missing objects to temporary storage, verifies them, then atomically marks them ready. Keep a working cache usable across interrupted updates. The current picker remains useful for private installations. The scope of any public distribution of original game content is a separate deployment decision. The public Old2Web manifest demonstrates delivery mechanics.
2. **Preserve stock archive identity first.** For an unchanged pure server, replacing original IWDs with smaller ZIPs can change package names and checksums even if the contained assets are identical. Begin with verified original IWD byte streams. For faster cold joins, investigate serving ranges of those same immutable archives and caching them under the original identity. Measure the actual pure-check reads: if the engine needs a full archive before joining, model that transfer explicitly. Use curated map packs first on servers whose operator controls the matching packages. Prove mod precedence and map rotation before calling either path compatible.
3. **Keep the native dedicated server authoritative.** Preserve stock challenge, connect, gamestate, user commands, snapshots and pure checks. Start with one relay target under operator control. Compare WebSocket and an unreliable data channel with the same loss, jitter and RTT. Measure snapshot age, reliable-command recovery and input-to-visible-response during packet loss. Stock 1.3 and CoD2x each need their own successful test. A server-menu entry or an accepted connection proves only the corresponding step.
4. **Make the first map the fidelity benchmark.** Use Toujane for the existing live-server path and Carentan for comparison with published measurements. Capture the same camera and settings in native and browser builds, first with a fully drawn world. Run matched hip-fire, aiming, smoke and populated-server captures on real GPUs. Report resolution, render scale, antialiasing, browser, refresh rate, GPU, visible submitted FPS, CPU and GPU milliseconds, and p50/p95/p99 frame times. A 144 Hz display budgets 6.94 ms per frame, 240 Hz budgets 4.17 ms.
5. **Test the whole return visit.** Record cold network bytes and time to first controllable frame, warm bytes and time, peak heap and tab memory, plus behavior on cache eviction, interrupted transfer, relay disconnect, map rotation and browser focus changes. Validate audio, mouse capture, input, firing, hit response and scoreboard with a second client. These checks establish whether the game is playable in ways that a loading bar and a screenshot cannot.

## Current local evidence

The optimized Unbound Wasm client joined a native stock 1.3 dedicated server running Toujane with pure checks enabled. A clean Chrome profile downloaded the host-provisioned stock archives, entered the operator’s multiplayer key, selected a team and weapon, spawned, moved and fired. A visible Chrome window acquired pointer lock on a canvas click. The Web Audio output contained nonzero game samples. Captures show textured buildings, props, a sky and the first-person pistol. Native and browser screenshots still need a matched fidelity comparison.

Two isolated Chrome profiles subsequently joined the same match concurrently. Both spawned, fired and produced game audio. The dedicated server’s status response gained two player slots during the overlapping sessions.

The visible Chrome run at 1280×720 reported 59.9 submitted FPS and a 17.5 ms p95 frame time. At 1920×1080 headless Chrome reported 60.0 FPS and an 18.1 ms p95. Each reading covers 60 frame intervals during a live localhost session. The renderer follows the browser display callback. These measurements leave maximum refresh, crowded matches and internet latency open.

A separately compiled CoD2x client passed the protocol and revision checks on a native CoD2x dedicated server. The server returned “You have invalid HWID2” during admission. The browser has no native machine-identity provider. Full CoD2x gameplay, public deployments, voice and D3D9 material parity remain open.


## World material comparison

The first playable capture ran with picmip 2 and a WebGL surface program that multiplied diffuse color by a lightmap. Its launcher counted engine material stages. Those counts overstated how much of the original shader behavior the GPU executed.

The revised stock build requests mip level zero for diffuse, normal and specular textures. For opaque lightmapped world surfaces it selects the normal and specular textures by material semantic and the detail texture by name and authored tile scale. The surface program decodes the normal from alpha and green, reconstructs the tangent basis from screen-space derivatives, and combines normal relief and specular response with the map's sun direction and baked visibility. The launcher reports material stage loading and GPU program linking separately. This adapts the public cod2-wasm implementation at commit `00da3aca`. [Upstream material selection](https://github.com/tonga54/cod2-wasm/blob/00da3aca8bc88fe03c9c7033ed808ab938a980ce/downstream/wasm/web_materials.c) · [Upstream shader generation](https://github.com/tonga54/cod2-wasm/blob/00da3aca8bc88fe03c9c7033ed808ab938a980ce/scripts/patch-emscripten-gl.py)

A 1920×1080 Toujane session on the stock dedicated server exercised all three auxiliary maps. The comparison captures use the same standing position, view direction and full-resolution textures. A test-only WebGL hook disabled those three maps for the baseline capture and re-enabled them for the second capture. The clock and weapon animation kept advancing. The comparison covers world materials. Character and weapon lighting, shadow casting and native DX9 parity require separate comparisons.

## Windows 1.3 replay comparison

The stock browser release now loads the three BSP lightmap coefficient textures and the sunlight visibility texture separately. The shader looks up the four weights for the normal, evaluates each color channel, samples sunlight visibility and applies distance fog. The detail map uses the additive expression in the shipped shade.hlsl. The material lookup prefers the authored colorMap and the browser reads cached static-model vertex colors at offset 24 as RGBA.

The visual reference is the Windows 1.3 DXVK AA1 capture of vis_toujane.dm_1 at 1920×1080. The browser replay completed the same 672 timedemo frames after correcting the stock configstring opcode. The table reports mean absolute RGB channel error on the 0–255 scale across each full frame, including HUD differences.

| Toujane view | Previous browser | Revised browser |
| --- | ---: | ---: |
| Rooftop overview | 31.82 | 7.46 |
| Covered street | — | 6.18 |
| South courtyard | — | 9.07 |
| First-person weapon | — | 18.14 |

Only the overview had a camera-matched baseline from the previous build. The courtyard and weapon frames show the remaining differences in model lighting, especially the tree, crates and rifle. The replay refused the third-person camera command and hit an effects cleanup trap after the last frame. That camera and clean demo exit remain open. The live release separately joined the local stock dedicated server, spawned, moved, fired and produced nonzero audio. Its 60-frame sample at 1080p measured 60.0 FPS and an 18.1 ms p95 frame interval.

## Matched Mac replays and native CoD2x admission

The next comparison used the installed Mac stock multiplayer executable with its
bundled shader cache. Mac and Chrome played the same four demos at 1920 × 1080,
AA1 and picmip 0. Each run captured five named cameras, including the first-
and third-person views. Both renderers completed playback on Toujane, Carentan,
Burgundy and Breakout. Browser playback now restores the three local camera
settings when the demo ends. The launcher exposes the DX7 and DX9 preferences.

The DX9 treatment of fogged multiply decals was adding an entire texture to
the surface underneath. The retail shader adds only the fog contribution for
the portion darkened by the multiply pass. Correcting those two passes
preserved additive effects and reduced full-frame mean absolute RGB error:

| DX9 camera | Before decal fix | After decal fix |
| --- | ---: | ---: |
| Carentan overview | 47.15 | 8.69 |
| Burgundy first person | 89.59 | 8.48 |
| Breakout overview | 61.11 | 6.63 |

The DX7 material reader and draw backend now use the texture operations,
vertex layouts and lightmap coordinates requested by the game. DX7 model
passes receive the derived directional lights and ambient terms, and the
browser applies the material's 2× modulation. The first-person Toujane replay
caught a regression when only the texture operation was implemented. The gun
and truck became too bright. Connecting the actual DX7 lights brought the
full-frame error on that view down from 9.10 to 4.25.

The stock and CoD2x clients each joined a native dedicated server running on
this Mac in both renderers, selected a team and weapon, moved and fired with
audible output measured in the SDL audio buffers. The CoD2x server accepted
the Mac client's native identity through the loopback relay. An external
CoD2x host and a second remote player remain untested. The WebGL renderer
still differs in model highlights and dynamic shadows. A fixed replay with
one player does not exercise all particles, server mods or maps.

Rigid DX9 models now recover the assigned probe from the center coordinates in
the static-model lighting atlas. Dynamic models and rigid models sample the
normal and specular maps with the engine's specularity lookup. On the same
Toujane gun frame, adding rigid lighting took the RGB error from 7.17 to
6.37, with normal and specular sampling taking it to 6.35. Baked brightness,
moving cast shadows and the exact shape of material highlights can still
differ from the Mac image.

The local gallery opens each matched Mac and browser frame at full resolution.
It also reports each frame's RGB error. The test runner accepts the same demo
and camera script as the Mac runner. [Compare the captures](http://127.0.0.1:18747/comparison/)

### Original Linux server interoperability

The browser subsequently joined the original Linux i386 1.3 dedicated engine
and the published Linux CoD2x 1.4.6.8 server on an isolated OrbStack network.
The operator-selected UDP target was the VM address. Only the player-facing
HTTP launcher and WebSocket relay used loopback. The CoD2x Linux server ran
the official 1.3 executable and the release's libCoD2x.so, with pure checking
enabled. Its extracted 11,907-byte iw_CoD2x_01.iwd matched the repository's
embedded archive by SHA-256. The CoD2x manifest included that archive.
Both dedicated servers recorded a successful client connection. The CoD2x
first-person capture shows three rounds remaining in the revolver after the
firing sequence. Public-internet latency, public account services, and
arbitrary third-party server mods remain outside this private-network test.
[CoD2x Linux release](https://github.com/callofduty2x/CoD2x/releases/tag/v1.4.6.8)

### Browser frame pacing

Chrome schedules the client with requestAnimationFrame. The browser build now
uses the display callback by default and yields between frames when an explicit
cap is set. The competitive CoD2x cap still comes from the protocol settings.
At 1080p the 30 and 45 FPS tests measured 30.0 and 45.0 submitted FPS. The
95th-percentile frame intervals were 33.9 and 34.1 ms respectively on the
60 Hz desktop.

With display throttling disabled in a separate Chrome process on the Apple M6
Metal backend, a sample of 599 frame intervals after moving and firing on
Toujane gave the following results at 1920 × 1080. Each cell represents one
run. The slower DX9 tail is visible despite the increase in average FPS.

| Mode | Earlier FPS | Revised FPS | Earlier p95 | Revised p95 |
| --- | ---: | ---: | ---: | ---: |
| DX7 | 90.9 | 115.5 | 11.6 ms | 9.4 ms |
| DX9 | 90.9 | 94.4 | 11.2 ms | 13.1 ms |

Visible Chrome acquired pointer lock on a click after spawning, and the SDL
audio callback produced nonzero samples while firing. On the four-map Mac
comparison the mean of the 20 full-frame errors was 5.08 out of 255 in DX7 and
6.63 in DX9. The highest error in each mode was the Carentan street camera.
