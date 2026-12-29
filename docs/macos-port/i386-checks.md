# What the Linux i386 checks prove

The reference is `410342a8`. The two candidates are the browser snapshot
`3ccd234f` and the Linux merge `0a17e9949`. The native Linux build uses
a different data model. Its success cannot establish 32-bit equivalence.

## Two separate obstacles

* **Toolchain.** On 29 December 2026 the available Ubuntu 24.04 x86-64
  image had GCC 14.2.0 without multilib. Even `int main(void){return 0;}`
  failed to link with `gcc-14 -m32`. The linker lacked `Scrt1.o`, `crti.o`,
  `-lgcc` and `libgcc_s.so.1`. Both runs of `tools/ci/compare-x86.sh`
  exited 1 on the candidate compiler test, before reaching the base or
  reviewed build (reviewed revisions `f41680d6` and `568d5bdc` for the two
  candidates). No game object, including `g_main_mp.c.o` and
  `r_bsp_load_obj.c.o`, or linked program was available for comparison.
* **Source.** An isolated `gcc-14 -m32 -march=i686 -ffreestanding -c`
  check used the repository's i386 header stand-ins and GCC target
  limits in place of the missing libc headers. In all three snapshots,
  unchanged `g_main_mp.c` failed five `bgs_t` offset checks
  (`anim_user` through `AllocXAnim`, 740328 to 740344) and declared
  `SL_ConvertToString` with both unsigned int and unsigned short indices.
  The comparison already defines `__cdecl` and `__stdcall` as empty.
  These definitions leave all seven errors in place.
  Removing the assertions or editing a reference prototype would change
  what we are measuring. The earlier multilib run in #10 compared
  392 objects. Seven source files still failed and neither program linked.

## What to require meanwhile

For a change to the port, require a clean legacy comparison against the
reviewed differences, both platform guards and the two-version i386
syntax check (`python3 tools/ci/check-32bit-compile.py`). The latter
uses Clang and header stand-ins. It checks active includes and new errors
even in files with known failures. It does not check code generation,
system-library compatibility or the linked programs.

For #254 require the real `g_main_mp.c.o` from both unchanged inputs.
For #255 and #10 use the multilib packages in the `x86-reference` job,
the same compiler, mapped build paths and metadata, and a fresh output
directory per candidate. Run `bash tools/ci/compare-x86.sh 410342a8 HEAD OUT`
with each candidate in place of `HEAD`. Keep the input list, build logs,
unavailable objects and comparison status. Check every object and both
linked programs against the reviewed differences. Keep the job advisory
while any are missing. A partial comparison cannot certify equivalence.
