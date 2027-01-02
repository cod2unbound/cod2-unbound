# Local campaign window

This development target uses the browser client's WebGL 2 renderer, SDL
input, mixer and direct archive reads. The campaign runs on its own origin.
No website, launcher or ordinary client build includes this page.

## Build and prepare

Use the repository root, trusted local game files, and Emscripten 4.0.16
with its SDL2 port installed. Build the [native probes](../README.md#build-and-test)
first. Use a fresh browser build directory and the plain edition.

```sh
emcmake cmake -S . -B output/window-web -DCMAKE_BUILD_TYPE=Release \
  -DCOD2_CAMPAIGN=ON -DCOD2_CAMPAIGN_BROWSER=ON -DCOD2_WEB_WORKERFS=ON \
  -DCMAKE_PROJECT_INCLUDE="$PWD/tools/campaign/native.cmake"
cmake --build output/window-web --target campaign_client -j3
python3 -B tools/campaign/browser_catalogue.py --build output/campaign \
  --data "$GAME" --output output/local.spcampaign
python3 -B tools/campaign/browser/serve.py output/window-web/private
```

Open the printed loopback address in Chromium. Select all numbered and
localized .iwd files in the installation's main directory and the matching
.spcampaign file. Choose **Launch**. Keep the catalogue private. It contains
installed scripts, map entities, sound information and menu data. Rebuild
it after changing the game files or campaign tools. The server serves only
the page and its runtime. The browser reads the selected files directly.

## How it works

The outer page keeps the selected File objects while each menu or mission
gets a fresh frame, canvas and WebAssembly instance. The game pthread runs
the native window loop. A second pthread starts the campaign VM and advances
its script ticks. Only one writes the level at a time. The window freezes
the resulting frame before presenting it. The VM's compiler globals have
private names so the renderer can use the engine's own string and animation
tables in the same address space.

In live play the display takes one picture per animation callback. While
the page owns the pixel buffer, the game worker can sleep until the copy
finishes or the next 50 ms command is due. A hidden page rests and starts
its clock again when shown. This isolated page has no multiplayer loadout.
The browser controls presentation and refresh. Accelerated checks keep
their own command and drawing schedule.

The page holds a browser lock for the session. A save is acknowledged only
after its IndexedDB transaction completes. The campaign database keeps the
current and previous generations separately from multiplayer. The native
reader checks the format version, content identity and checksum and replays
the input before accepting a checkpoint. Return to the same origin, including
the port, for Continue. Use a dedicated test profile. Clearing its site data
also removes progress and window options. Controls, sound, subtitles and
Battle detail carry over between stages. Reduced Battle detail uses the
installed game’s configuration table. Changing the option leaves the current
checkpoint untouched and takes effect on a fresh mission.

The [single-stage viewer](README.md) is a separate geometry diagnostic.
It cannot validate this client's materials, actors, sound or progression.

## Verify the window

Run `python3 -B tools/campaign/browser/check_page.py` for the file and
symbol checks. For an integration test, use a fresh, muted Chromium profile.
Open the local page, select the two inputs and leave Launch untouched.
Run [check_window.js](check_window.js) as a DevTools snippet in the outer
page. It creates a disposable database, checks the menu and film mixer,
plays the Moscow opening, verifies Continue and credits, and checks that
an incompatible save is refused. It also walks the same 180 steps twice,
checking that 540 pictures keep the same commands and sounds and place
the camera between successive positions. It removes its test database
afterwards.

For a later checkpoint, load [check_resume.js](check_resume.js) in the
same outer page and call `await checkResume(training)`. Supply the encoded
string from `play.training_input` for a Regular Moscow recording that
reaches the checkpoint after tick 5225 by tick 5300. Keep recordings local.
The check reopens its own database and selects Continue. During replay
there are no draws to load models before a bullet trace needs them. The
VM asks the game thread to register those models on its WebGL context.

The client presents the worker's completed WebGL image at swap. SDL keeps
the original canvas for input. The worker reads back a frame into one
reusable RGBA buffer. On the next refresh the page copies it into one
reusable image for the display canvas. The worker never queues another
image while that buffer is in use. This bounds display memory even when
the synchronous game loop runs ahead of the browser.

For a controlled comparison, pass the same numeric `seed` (including zero),
`drive` tick limit and encoded `route` from `play.drive_route` to the check
object in `runStage`. Use the same game files, skill and mission on both
sides. Recorded input and drives default to seed 1 and the checked mixer's fixed
clock. Use `--drive-seed 1` for the matching native drive. With only a
`training` recording, the last input sets the final tick. Launch leaves the
test controls unset.
