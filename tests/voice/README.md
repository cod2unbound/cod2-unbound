# Narrowband codec fixtures

These tests compile the engine's 15 Speex translation units with the actual
Release engine flags. They exercise synthetic narrowband packets and decoded
float PCM without starting the game, opening an audio device, or using game
data. The platform voice test covers the native audio callback; this fixture
covers the codec that callback test does not call.

From the repository root on arm64 macOS:

```sh
python3 tests/voice/run.py \
  --compile-db build-macos/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/voice-stock.json"
python3 tests/voice/run.py \
  --compile-db build-macos-codx/compile_commands.engine.json \
  --sanitizers \
  --output "$HOME/Library/Application Support/CoD2-native/voice-codx-sanitized.json"
```

The default regression needs Python 3.9+, the existing compiler/SDK, and an
engine compile database. It downloads and installs nothing. It remaps another
checkout's compile paths to this checkout, compiles temporary objects, and
deletes them on exit. Compilation runs under `taskpolicy -b nice -n 19`.
`--sanitizers` adds AddressSanitizer and UndefinedBehaviorSanitizer. Reports must
stay outside the repository, including reports made without the private oracle.

## Playback without microphone capture

```sh
taskpolicy -b nice -n 19 python3 tests/voice/playback_init.py \
  --compile-db build-macos/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/voice-init-stock"
```

Repeat with the CoD2x compile database and a fresh output directory. Add
`--baseline 7dac4d2` to reproduce the initialization failure. The fixture calls
the production `Voice_Init`, native unavailable recorder, `CL_VoicePacket`,
message readers, encode/decode wrappers, Speex, playback queues and native
`Render` callback. It never explicitly initializes DSound. A fixed independent
mode-5 synthetic packet must produce finite, nonzero mixer output for all 64
talkers. It checks mute/`cl_voice` gates, the 299 ms talk indicator boundary,
`+talk`/`-talk`, silent local input, microphone mixer call exclusion, two full
lifecycles, late packets and output-device failure. The fixture stands in for
an unavailable recorder; the native build has had real capture since
`136ffb3c`, so the old "capture is unavailable" stderr notice must not appear.
It also verifies that decode converts only the 160 produced samples and returns
320 PCM bytes. ASan/UBSan stay enabled throughout.

The output-device creation boundary is controlled, so no audio device opens.
The successful-recorder control checks capture and mixer call counts using a
synthetic recorder; it does not implement or test real microphone capture.
Dvar registration, command arguments and player mute lookup are fixture
boundaries. The receive entry is `CL_VoicePacket`, after connectionless command
dispatch; no UDP socket, live server, game, hardware sound or original PCM
parity is claimed. Temporary build files are removed; logs and a JSON receipt
remain in the private output directory.

## Playback rate, duration and pitch

```sh
taskpolicy -b nice -n 19 python3 tests/voice/playback_init.py --rate-contract \
  --compile-db build-macos/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/voice-rate-stock"
```

Repeat with the CoD2x database. `--baseline 26cf9bb` reproduces the 11025 Hz
failure. The same production receive/decode/queue/render path consumes 64 fixed
packets independently encoded by unmodified Xiph Speex 1.0.4 from a synthetic
512 Hz integer sine at 8192 Hz. The 10240 decoded samples must occupy 55125
44.1 kHz output frames (1.25 s), within one output frame; a windowed spectral
peak search must find 512 Hz within 0.25 Hz. Zero and negative recording-rate
globals must retain the same playback semantics through the fallback.

The separate rate fixture reuses the initialization fixture's controlled
capture boundary and calls the real digital-driver function with a test-owned
existing-output-unit sentinel, retaining format validation and the shared
default-rate update while skipping hardware creation. Native sample type,
playback-rate setting, PCM conversion, buffer queues, linear resampling and
`Render` are real. An unrelated
44.1 kHz sample must retain exactly 480 frames of constant stereo PCM before
voice startup, after startup and after shutdown; a newly allocated game sample
is also checked after startup. No audio device, game or UDP socket opens.
These checks establish rendered timing/pitch and that bounded
non-voice control; they do not establish original PCM, resampler or hardware
audio equivalence. The original Mac uses an AudioConverter for mixer-rate
conversion, while the native mixer uses linear interpolation.

The fixed packets need no external dependency to run. To regenerate them,
supply the same SHA-256-pinned official archive used by the codec corpus:

```sh
taskpolicy -b nice -n 19 python3 tests/voice/tone_packets.py \
  --source-archive /absolute/private/path/speex-1.0.4.tar.gz \
  --output /absolute/private/path/tone-packets.json
cmp tests/voice/tone_packets.json /absolute/private/path/tone-packets.json
```

## Server relay and routing

```sh
taskpolicy -b nice -n 19 python3 tests/voice/playback_init.py --relay-contract \
  --compile-db build-macos/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/voice-relay-stock"
```

Repeat with the CoD2x database and a fresh output directory. `--baseline
a94ecc4` reproduces the incorrect spectator team bypass. The fixture follows
production `Client_SendVoiceData`, `CL_WriteVoicePacket`, `SV_VoicePacket`,
`SV_UserVoice`, `G_BroadcastVoice`, server queue/send, `CL_VoicePacket`, Speex,
native playback queues and `Render`. It checks byte-preserving cross-client
relay, original local echo with the sender's entity number, ten-frame and
199/200 ms transmit boundaries, the 299/300 ms talk timeout, the spectator
team filter, intermission team bypass, free-team talkers, every session-state
pair with dead chat off/on, and global chat, server mute and `sendVoice` gates.
Mac 1.3 checks intermission state 3 before the team filter; unequal session
states require one participant to be dead and dead chat to be enabled.
The previous spectator bypass expectation was a mistaken interpretation of
that state check. ASan/UBSan
remain enabled. Networking, game entities, dvars and device creation are
controlled fixture boundaries; this opens no UDP socket or game window and
does not prove microphone capture or hardware playback.

## Independent expected values

`codec_probe.c` generates eight 160-sample input frames from an integer triangle,
a short saw, and unsigned 32-bit LCG noise initialized to 1. The driver calls
`srand(17)` before each encoder/decoder process. It uses the same public codec
API for separately loaded libraries. No engine implementation computes the
expected packet or PCM values in `fixtures.json`.

The principal reference is an unmodified build of the BSD-licensed official
[Xiph Speex 1.0.4 archive](https://downloads.xiph.org/releases/speex/speex-1.0.4.tar.gz).
Its SHA-256, checked against
[Xiph's checksum file](https://downloads.xiph.org/releases/speex/SHA256SUMS.txt), is
`d0708ab9d1a6ae6aa8f59cf7b8c37c1cf03fc2c2fe20401a03b08c57c9898630`.
Both that library and the bundled engine identify as `speex-1.0.4`, bitstream
version 4. The fixture contains:

- 64 independently encoded packets: eight frames in each of modes 1 through 8.
- 176 independently decoded frames: all eight modes with enhancement disabled,
  plus modes 2, 5 and 8 with enhancement enabled. Each configuration has a normal
  sequence and a sequence with two consecutive losses at indices 3 and 4,
  followed by recovery at indices 5 through 7.
- 64 independently encoded Speex 1.2.1 packets from the existing task-local
  GStreamer runtime, used to check incoming bitstream acceptance and finite
  output. Its library hash is recorded in `modern_provenance`; its PCM is not
  an original-game parity oracle.
- Header exhaustion/error cases and a synthetic saturation packet. The latter
  starts with the first mode-5 reference packet and sets global-gain bit positions
  35 through 39 to 1. Repeating it tests ordinary output, then following it with
  a lost frame or null-mode packet tests both other clipping paths.

The 55 checks require exact encoded packet bytes and bit counts, matching
decode return values and remaining-bit counts, and a maximum absolute PCM
error of 0.25 relative to independent 1.0.4 for all normal sequences with
enhancement disabled and loss sequences in modes 1 and 8. This PCM tolerance
permits scalar floating-point differences, including the verified Mac
comfort-noise floor; it is not a claim of bit-exact PCM. The initial-loss noise check and header/
saturation contracts were separately checked against the actual Mac 1.3 decoder.
The one-byte truncated mode-5 payload deliberately retains the original return
value 0 with `speex_bits_remaining == -1`; exhaustion before a complete frame
header returns -1. This is a compatibility fixture, not a general packet-fuzzing
or malformed-payload hardening change.

Original comb enhancement and three-tap loss history intentionally differ from
unmodified 1.0.4. The fixed corpus is unchanged: the remaining 1.0.4 PCM
comparisons are retained in `upstream_1_0_4_pcm` as observations with
`acceptance: false`. Their packet/status checks still run. PCM tolerance is
unchanged for the ten unaffected configurations, covering 80 frames.

Seven additional checks exercise the repaired behavior independently.
`compatibility_probe.c` calls the real comb helper with constant synthetic
excitation/history and known pitch taps. `contracts.py` evaluates the constant
raw output and smoothing through a closed-form expression, without using the
engine to generate an expectation. Four cases cover the RMS floor, the RMS
normalization denominator, negative outer taps and high-gain adjustment. The
helper output limit is 0.0003 sample units. Three pitch-history checks use the
first three fixed mode-6 packets: their seven-bit gain indices and tap values
were independently read from the published Xiph 1.0.4 `gain_cdbk_nb`, giving
frame averages 0.49609375, 0.947265625 and 0.970703125. These synthetic scalar
expectations contain no original binary tables or decoded original PCM.

The principal `codec_probe.c` driver and regeneration path remain unchanged.
See [the WS91 report](../../docs/macos-port/reports/WS91-voice-original-fidelity.md)
for the direct-call evidence, failing baseline and remaining differences.

## Regenerate the synthetic corpus

Regeneration is separate from running the tests. Supply the official archive
and the audited existing x86_64 Speex 1.2.1 library. `regenerate.py` pins both
hashes, builds unmodified 1.0.4 in a temporary directory, and builds the same
probe for arm64 and x86_64. The latter uses the Mac's existing Rosetta support.
It never builds or loads the engine codec and never reads an original game
binary. The source input, source hash, library hash, seed and compiler options
are recorded in the output.

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/voice/regenerate.py \
  --source-archive /absolute/private/path/speex-1.0.4.tar.gz \
  --modern-library /absolute/private/path/libspeex.1.dylib \
  --output /absolute/private/path/regenerated-fixtures.json
```

WS89 regenerated the committed corpus byte for byte, SHA-256
`ff6001e5ee477ce0d3b99f31b17f75394f54aa2e6db7de5dc9a777a1290fed75`.
The tests require neither external library afterward.

## Optional Mac 1.3 observation

`--mac-binary /absolute/private/path/cod2mp_mac_1.3_i386` adds observations from
actual original codec instructions using `mac_reference.py`. This needs an
already available, task-local Unicorn Python package; the runner never installs
it. The oracle accepts only the WS44-pinned binary hash. It executes codec
functions under bounded i386 CPU emulation and does not launch the application.

The loader maps original Mach-O segments in memory, follows original mode data,
and models the needed allocator/imports. Allocations are zeroed, matching the
audited allocator; free is a no-op in the bounded arena. `memmove`/`memcpy`
preserve overlap semantics. Math imports use current host libm through Python's
`math`, with cdecl/x87 return thunks, and random calls use current host libc
`rand`, seeded 17 for each sequence. Diagnostic `fprintf` calls are counted and
suppressed. Unknown imports, nonfinite output, and instruction/time/heap bounds
fail. The helper self-checks cover original RMS, signal multiplication, LSP
interpolation, double-return ABI and overlapping memory movement.

Historical Darwin libm/rand implementations, allocator placement and a full
Mac application environment are not reproduced. The optional report keeps
aggregate PCM errors and model metadata outside Git. Original packet data,
binary bytes, tables, disassembly and decoded original PCM are never embedded
in the fixture. Successful regression tests do not establish original PCM
parity. Two extra bounded original acceptance checks cover mode 5 with
enhancement enabled and mode 6 with enhancement disabled plus two losses.
They require matching status/bit counts, RMSE at most 15 sample units and
maximum error at most 64, for 57 checks when the oracle is enabled. These
limits detect the diagnosed errors while allowing the import-model and scalar
numerical differences already present in the enhancement-off control.
Other enhanced modes retain differences, as recorded in
[the WS91 report](../../docs/macos-port/reports/WS91-voice-original-fidelity.md).


## Recording queue

`recording_queue.py` compiles the actual `Record_QueueAudioDataForEncoding`
source with the selected engine flags and AddressSanitizer/UndefinedBehaviorSanitizer.
It feeds synthetic mono 16-bit PCM through 90 cases covering frame boundaries,
partial frames, gain, transmission gates, and modeled codec/network results.
It does not open a microphone. The queue is part of the macOS client build:
`groupvoice/record.c` has been compiled in since `136ffb3c`, fed by
`src/platform/macos_record.c` (see the next section).

```sh
python3 tests/voice/recording_queue.py \
  --compile-db /absolute/path/to/stock/compile_commands.json \
  --exact --output /absolute/private/path/recording-stock
```

Repeat with the CoD2x compile database. Omit `--exact` to use larger input buffers
and inspect incorrect sample values without an early allocation-boundary abort.
Output directories must be new and outside the repository.

Optional `--mac-binary /absolute/private/path/mac-mp-1.3-stabs.bin` executes the
owned, hash-pinned Mac i386 function through the existing Unicorn reference
harness and compares its observations with both the independent stream model
and native output. This optional path requires the dependencies used by
`mac_reference.py`; the default synthetic check does not need a game binary
or Unicorn. Original-derived observations remain private.

The finite domain uses a 160-sample frame and small PCM values that avoid
16-bit conversion overflow. Gains within the caller's 0.5–1.5 clamp are
covered; zero, negative, and 2.0 gains are additional direct-call stress cases.
Codec, network and talk-state services are models. The comparison covers
samples, partial buffers, volume, return values, offsets, encoded bytes and
service order. It does not establish actual codec/network behavior, arbitrary
inputs, unwinder behavior or whole-game fidelity. Floating-point controls are
pinned for this fixture, not asserted to match every engine runtime state.


## Microphone capture against a fake Core Audio

```sh
python3 tests/voice/capture_device.py \
  --compile-db build-macos/compile_commands.json \
  --output /absolute/private/path/capture
```

`capture_device.py` compiles the production `src/platform/macos_record.c`
with its engine flags and links it with `capture_device.c`, which defines
every Core Audio call the capture code makes (the input queue, its running
listener, the system's default-input listener), the permission check
`MacMicrophone_Allowed`, the engine's talk gate `Voice_SendVoiceData`, the
recording callback and the playback voices. The test links without
AudioToolbox and without `macos_microphone.m`, so no device opens and macOS
is never asked for microphone permission. The fake queue runs its own capture
thread that fills buffers with a running sample counter and calls the
production input callback, as the real queue does.

It runs the same cases twice, once with AddressSanitizer and
UndefinedBehaviorSanitizer and once with ThreadSanitizer (`--sanitizer`
selects one), and fails on any sanitizer report:

- permission refused: no device opens, the check is retried about every
  0.5 s while the talk key is held, and nothing is sent; once allowed, the
  device opens within the next retry;
- a 0.4 s open: no game frame waits for it (each frame must return within
  20 ms; the measured worst is under 0.1 ms), and a stop during the open
  returns at once while shutdown waits for it and closes the device;
- linger: the device closes 2 s after the talk key is released, with no gap
  in the captured samples, and does not open while nobody talks;
- two failed opens: retried at 0.5 s steps, opened on the third try, one line
  of log;
- the device goes away while talking (the queue stops by itself): closed and
  reopened once, and sound continues;
- the system's default input changes while talking: reopened on the new
  device, and a second change right after reopens at once (the 0.5 s wait is
  only for failed opens); a change while closed opens nothing, and the next
  talk uses the new device;
- a selected microphone uses its device UID and ignores changes to the default.
  Losing that device leaves input silent until it returns. Off never asks
  for permission, and the player can still hear other players.
- `winvoice_mic_mute`: 1 (the default) plays nothing back to the player; 0
  plays back exactly the samples that are sent; sending is the same either way.
- The selected input replays eight decoded frames of the synthetic mode 5
  Speex recording from `fixtures.json`. Every sample at the recording callback
  must match while the monitor is on, off and back on. Every sample heard
  through the monitor must match the corresponding sample sent to the game.

Only the compiler runs at background priority: the run sleeps more than it
computes, and background priority coalesces its timers by about a tenth of a
second, which stretches the 0.5 s retry. `--baseline 6df105e7` compiles the
0.4.0 capture code instead and fails at the slow open (a frame waited 0.4 s).
This proves the capture logic, not a real microphone, the permission prompt
or the menu bar's microphone indicator.

## Windows CRT random stream

The engine uses the original Windows 15-bit CRT generator. The original
`fixtures.json` remains the independent Xiph corpus generated with Darwin's
CRT. Three PCM cases consume random draws: both mode-1 configurations and the
mode-8 loss configuration. For those cases, `windows_crt_fixtures.json` supplies
independent Xiph 1.0.4 PCM under the Windows CRT contract. The maximum absolute
error limit remains 0.25; every packet/status check and the other PCM
expectations remain unchanged. Reports retain the Darwin comparisons and name
the active Windows CRT reference separately.

The separate profile compiles the pinned official Xiph archive without editing
its codec sources. A forced include supplies `RAND_MAX == 32767` and a small
CRT adapter. Its first 4096 seed-17 draws were compared to actual Windows 1.3
CRT instructions, and the profile PCM was independently reproduced by replacing
the adapter with that recorded draw table. Neither engine source nor original
game PCM generates these expected values.

```sh
python3 tests/voice/regenerate_windows_crt.py \
  --source-archive /absolute/private/path/speex-1.0.4.tar.gz \
  --output /absolute/private/path/windows_crt_fixtures.json
cmp tests/voice/windows_crt_fixtures.json /absolute/private/path/windows_crt_fixtures.json
```

The optional Mac oracle records its untouched Darwin-CRT PCM as informational
output. Its existing bounded acceptance checks additionally run the Mac decoder
with Windows-normalized random samples projected into the Mac import's 31-bit
range. The projection is checked for all 32768 legal Windows draw values. This
explicitly labeled mixed reference retains the 15 RMS / 64 maximum bounds;
it is not a claim of original Windows full-decoder or bit-exact PCM parity.
