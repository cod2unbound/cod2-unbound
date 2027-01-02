# qcommon/huffman module reconciliation

Updated 2026-11-04.

**13/19 reconciled: 12 equal, 1 fixed; 6 unchecked.** Mac 1.3 is the authority. All 19 entries have verdicts. The legacy preprocessed source is unchanged.

## Correction

**A leaf head slot retained a different node.** In `Huff_addRef`, Mac 0x191a6e stores the newly allocated internal node in the leaf's allocated head slot when the next list node exists with weight other than one. Native stored the leaf. The native path now copies Mac's store under `COD2_X64`. The preceding insertion normally makes that next node the weight-one internal node, so the corrected branch is not expected during normal tree training; it has not been runtime exercised.

## Comparison

`Huff_Init`, `Huff_addRef`, `increment`, both offset codecs and the recursive sender were read against Mac. The comparison included both node/list insertion paths, tree replacement, all equal-weight head and freelist transitions, adjacent-parent list correction, root-to-leaf output order, byte clearing and null-node receive behavior.

The Linux helper `send` corresponds to native/Mac `huffman_send`. The other static helper rows were checked in the Mac callers that inline them: bit reads at 0x191765, bit writes throughout 0x191b44–0x191fe0, head-slot allocation at 0x19180a/0x191943, freeing at 0x1917da and tree/list swaps at 0x1918a7/0x191843. Native pointer-width adaptations preserve these operations.

## Verification and limits

The arm64 Release `cod2_macos_ded` target compiled with two low-priority jobs. Both changed source files were preprocessed with `COD2_X64` undefined and compared with the base commit; the outputs are identical. The correction is compiled and reviewed, not runtime exercised. No new tests, CI suite or replays were run.

Six Linux-only interfaces remain unchecked: `Huff_Compress`, `Huff_Decompress`, `Huff_Receive`, `Huff_getBit`, `Huff_putBit` and `Huff_transmit`. There is no native body or call and no matching Mac text symbol. The fixed-tree offset paths were compared, but an exact Mac identity for these unused standalone interfaces was not established.

The supporting records are private.

## Integrated batch verification

Integrated source through `40d92c3` passed both dedicated builds and all local macOS CI steps 02–13, including both Release client builds, ABI audits and existing source fixtures. The first source-fixture run exposed an outdated locale-14 decimal-separator expectation; the existing fixture was corrected from period to comma against Mac and Windows evidence, then the focused fixture and complete source-fixture step passed. Scoped legacy preprocessing differences are confined to `linux-x86_64-port-on`; the download file also passed an explicit off-configuration check. Two independent reviews covered the six units' changed source and nearby callers against binary evidence, with no actionable findings. These reviews were not second whole-module audits.

Both 2,000-frame stock and CoD2x replays exactly match the fresh `819d282` baseline in players, state hashes and entities, and match each other. Against the original Linux recording, all six logic fields agree; maximum origin drift remains 0.11792 and maximum velocity drift 2.0. Unchanged traces do not establish coverage of each correction. Branches not reached by the recording remain compiled and reviewed.

The hosted ILP32 byte-comparison job cannot compare binaries: its unchanged `410342a` reference fails to compile GCC `__stdcall`/`__cdecl` declarations. The workflow already records that limitation and marks the job non-blocking; preprocessing equality is not binary-byte parity.

## Remaining-interface audit, 2026-11-05

The native source and test tree has no definition, declaration or caller for the six standalone names. Mac symbol and STABS inspection found only zero-address absolute `.eh` names for `Huff_Receive`, `Huff_getBit` and `Huff_putBit`; the remaining three have no named metadata. None has an executable or `FUN` identity.

Exact-entry disassembly of `Huff_offsetReceive` at 0x19171e–0x19179c confirms LSB-first traversal, right-on-one selection, the imported cursor and null-node path that leaves the caller offset uncommitted. `Huff_offsetTransmit` at 0x191fe0–0x192024 imports and exports an offset around the known-symbol parent path; `huffman_send` at 0x191b44–0x191fe0 clears new bytes and emits root-to-leaf bits. These operations do not establish the standalone return value, cursor synchronization, arbitrary bit argument or unknown-symbol behavior. The fixed-tree message wrappers at 0x17345e–0x17352a do not establish a standalone msg_t/offset codec with framing, tree updates, in-place capacity or final cursize semantics.

All six entries remain unchecked. No production defect was established, and no source or existing resolved verdict changed. Missing executable identities are not a claim that no inlined operation could exist elsewhere. No behavior was reconstructed from Linux; names and signatures served only as the search scope.

Stock and CoD2x Release objects for both translation units compiled from their configured client commands. Existing message and transport fixtures and the four existing message/Huffman regression inputs passed in both configurations under low-priority execution with at most two build jobs. These checks exercise the existing codecs, not the absent standalone interfaces. No tests, cases or assertions were added; no full CI or replay ran. Source is byte-identical to base 3e8413bc3d8bdf66d088a2c706a31b69195d29c0, so legacy/OFF diagnostics and line expansions are unchanged.

The supporting records are private.


## Original standalone operations

Original1.0 IDB bytes uniquely map the six unresolved helpers to original1.3: putBit/getBit at 0x8066158/0x80661c8, Receive at 0x8066854, transmit at 0x806698c, Decompress at 0x8066a4e and Compress at 0x8066cf8. Positive calls connect adaptive decompression to Receive at 0x8066c09 and adaptive compression to transmit at 0x8066e7f; transmit recursively sends NYT at 0x80669b4 before its literal bits. The complete compression bodies establish framing, temporary storage, new-tree initialization, per-symbol updates, copy-back and final-size behavior. They are distinct from the checked fixed-tree Mac message wrappers.

Fresh exact Mac offsetReceive and offsetTransmit bodies confirm the remaining API differences. Original Receive uses the existing global cursor and leaves output untouched on null while returning zero; Mac offsetReceive imports an offset and writes zero on null. The original bit wrappers synchronize cursor/offset for one arbitrary-bit argument or returned bit. Whole-symbol Mac wrappers do not establish that contract. Original transmit also owns the missing-symbol/NYT branch; Mac offsetTransmit sends a known-symbol parent path. All six remain unchecked, with no inference from missing calls. No source, native bounded-decoder policy or resolved verdict changed; no compilation, tests, CI or replay ran.
