# Joining a version 1.0 server

A server's version reply is useful for display. It cannot safely choose the
client's packet layout or select the player's game files.

## Loopback observation

On 30 December 2026 both arm64 Mac Release clients at `6b86fe0ea` ran with
private writable homes and only loopback traffic allowed. A UDP stand-in
bound to a free port on 127.0.0.1. The following steps reproduce the check
without an account or a public server. Do not log full connection strings.

1. Ping the bound address in the console. Answer the connectionless
   `getinfo` with `infoResponse`, echo the challenge and include
   `protocol=115` and `shortversion=1.0` in the info string.
2. Connect to that address. Both clients sent `getchallenge` with two
   arguments. Reply with `challengeResponse 43821`.
3. Read just the protocol number and presence of the extension field in
   `connect`. Both sent 118. Only CoD2x included `protocol_cod2x`.
4. Reply with the different-version error naming 1.0. Both clients
   reported the mismatch and could disconnect and quit.

The stand-in tests what today's clients send. It supplies no evidence
about what an unpatched server accepts after the challenge.

## Differences to resolve

| Area | Evidence in this tree | Check before enabling a join |
| --- | --- | --- |
| Handshake | The server maps 115 to 1.0. The older layout in `CL_CheckForResend` uses bare `getchallenge`, but the connect field still says 118. | Verify challenge arguments, response, connect fields and the first acknowledged message with the matching dedicated program. |
| State | `cod2_feature_config.h` selects 16,384 message bytes and 16,000 game-state string bytes for the older layout. Both limits are 131,072 in 1.3. | Verify config strings, baselines, delta fields and the first playable snapshot within the selected layout's bounds. |
| Fragments | The reconciled `net_chan_mp.c` uses 32-bit starts and 16-bit lengths. The reference branch uses a 16-bit start after the client port and a 32-bit server start. This selection is independent of the patch switch. | Check both directions, including exact fragment multiples, the empty terminator, missing and repeated fragments. |
| Downloads | The current game-channel path uses 2,048-byte blocks with a 16-bit number. The older layout omits web redirects and their special negative block value. | Confirm the block size and acknowledgements against a real peer. Compare all bytes including the last partial block across 32,768 and 65,536 blocks. Keep the existing size, path and disk-space checks. |

## Selection and files

The launcher must choose a verified version before connecting and keep it
through reconnects. A contradictory reply must leave that choice intact.
Keep silent favorites and recent servers visible with an unknown version.
Show the required version when hosting. Do this for Mac, Windows and the
browser, including the browser's data mount.

Identify an intact 1.0 installation from the player's own media using a
verified inventory for its language. A missing patch archive can also mean
damage or a different patch. Keep the data root, writable home, profiles,
mods and downloads separate from 1.3 and CoD2x. Test a mixed installation,
a missing archive and a reconnect after downloading a map. An unpatched
installation and matching dedicated program are still needed to verify
these points on an isolated network.
