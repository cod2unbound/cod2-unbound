# Single-stage viewer

For the full local window with actors, films and saves, see the
[campaign window](window.md).

The page runs one stage locally in a WebAssembly instance. It uses the
campaign script VM, player movement, collision and map lightmaps. This is
a development view. It draws the static map geometry with WebGL 2, small color tiles from
the installed DXT mipmaps, and the fixed-function lightmap approximation.
Materials without a usable color tile use a neutral fallback. The page
does not yet draw animated actors, props, weapons or films. It has no
audio, persistent checkpoints or automatic stage changes. The native
window has the campaign menus and full scene renderer.

## Build

Start in the repository root with the Emscripten 4.0.16 environment
active. This option is off by default and is separate from the public
browser build.

```sh
emcmake cmake -S tools/campaign -B output/campaign-web \
  -DCOD2_CAMPAIGN=ON -DCOD2_CAMPAIGN_BROWSER=ON -DCMAKE_BUILD_TYPE=Release
cmake --build output/campaign-web --target campaign_browser -j3
```

Build the [native workers](../README.md#build-and-test) separately.
Set `GAME` to your own installation. Choose a new private file outside
the game and the page folder. The stage contains licensed game data.
Keep it local and out of source control.

```sh
python3 -B tools/campaign/browser_stage.py --build output/campaign \
  --data "$GAME" --map moscow --output output/moscow.spstage
node tools/campaign/browser/check.cjs output/campaign-web output/moscow.spstage
```

The check loads Moscow with the same loader and compiled module as the
page. It checks bad headers, world indices and 600 simulation ticks.
It does not create a graphics context.

## Play

Open `output/campaign-web/index.html` in a browser with WebGL 2.
Choose **Open stage** and select the file. The scripts and embedded
WebAssembly sit beside the page. No web server or connection is needed.

Click the view to capture the mouse. Move with WASD, turn with the
mouse or arrows and use E to interact. Press Space to jump, C to crouch
or Z to go prone. Answer training prompts with Y or N and choose a
difficulty with 1 through 4. Escape pauses the simulation. Restart opens
a fresh copy of the selected stage. Closing the page discards the session.
