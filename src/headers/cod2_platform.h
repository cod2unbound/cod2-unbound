#ifndef CLEAN_COD2_PLATFORM
#define CLEAN_COD2_PLATFORM

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>
#ifndef _WIN32
#include <netinet/in.h>
#endif
#include <pthread.h>
#include <stdio.h>
#include "cod2_feature_config.h"

/* Bytes including the terminator. Relative game and network names keep their
 * own limits. The shortest native limit for a complete path is macOS's. */
#define COD2_OSPATH 1024

/* The reconciled engine on Windows, under MinGW, on either architecture. */
#ifndef COD2_WINDOWS_NATIVE
#define COD2_WINDOWS_NATIVE 0
#endif

/* The default Windows client gets its UDP port from its first send.
 * Only hosting needs a well-known port for incoming connections. */
#if COD2_WINDOWS_NATIVE && !defined(DEDICATED)
#define COD2_CLIENT_AUTOBIND 1
#else
#define COD2_CLIENT_AUTOBIND 0
#endif

/* Engine paths, named for what they are rather than for the builds that take
 * them. Shared code tests these names and never a platform, so a new platform
 * is one line here; tools/web/name_capabilities.py rewrites platform pairs into
 * them. Each is always defined, as 0 or 1: test its value.
 *
 * COD2_RECONCILED: the reconciled engine, taken by every COD2_X64 build (Mac,
 * Linux, Windows) and by the browser build (wasm32). Pointer width and layout
 * keep testing COD2_X64. */
#if COD2_X64 || __EMSCRIPTEN__
#define COD2_RECONCILED 1
#else
#define COD2_RECONCILED 0
#endif

/* COD2_HOSTED: the engine runs inside a host's event loop and APIs: the
 * browser build. Files outside the host layer's own folder (src/web) test it
 * only at seams, where a whole function or one call is handed to the host
 * layer; cod2_host.h declares those functions. */
#if __EMSCRIPTEN__
#define COD2_HOSTED 1
#else
#define COD2_HOSTED 0
#endif

/* The original Linux and Windows hosts promote the stored vote weight
 * before multiplying. The Mac rounds the product to single precision. */
#if COD2_X64 && (COD2_WINDOWS_NATIVE || (defined(__linux__) && !COD2_HOSTED))
#define COD2_DOUBLE_VOTE_WEIGHT 1
#else
#define COD2_DOUBLE_VOTE_WEIGHT 0
#endif

/* COD2_FREEZE_WATCH: a thread of the CoD2x edition's game on Mac and Windows reports a main thread that
 * stands still. Work that takes long on purpose tells it that it goes on, with Sys_LoadingProgress. */
#if COD2_X64 && COD2_CODX && !defined(DEDICATED) && (defined(__APPLE__) || COD2_WINDOWS_NATIVE)
#define COD2_FREEZE_WATCH 1
#else
#define COD2_FREEZE_WATCH 0
#endif

/* COD2_RENDER_SCALE: the 3D scene can have a target smaller than the display
 * (r_renderScale), with the HUD and the menus at the display's size: the Metal
 * path and the browser build. The rules are shared; the targets are each one's. */
#if COD2_MAC_D3D9 || COD2_HOSTED
#define COD2_RENDER_SCALE 1
#else
#define COD2_RENDER_SCALE 0
#endif

/* COD2_LATE_QUERY: the graphics card says how much was visible only some frames
 * later, and a frame cannot wait for it: on Metal the wait would tie every
 * frame to the GPU's pace, in the browser the answer never comes while the
 * game runs. */
#if COD2_MAC_D3D9 || COD2_HOSTED
#define COD2_LATE_QUERY 1
#else
#define COD2_LATE_QUERY 0
#endif

/* COD2_HOST_VISIBLE: the storage class of a function that is local to its file
 * except in a COD2_HOSTED build, whose host layer calls it from outside. */
#if COD2_HOSTED
#define COD2_HOST_VISIBLE
#else
#define COD2_HOST_VISIBLE static
#endif

/* Menu and input behaviour shared by the reconciled engine and wasm32.
 * Layout, pointer conversion and platform APIs keep their own guards. */
#define COD2_RECONCILED_UI COD2_RECONCILED

/* Native builds use SDK declarations, never the i386 STABS copies. The name
 * predates the Linux and Windows ports, which take the same engine paths. */
#if ((defined(__APPLE__) || defined(__linux__)) && defined(COD2_X64)) || COD2_WINDOWS_NATIVE
#define COD2_APPLE_SDK 1
#if !COD2_WINDOWS_NATIVE
#include <sys/resource.h>
#endif
#if defined(__APPLE__)
#define COD2_MALLOC_HEADER <malloc/malloc.h>
#else
#define COD2_MALLOC_HEADER <malloc.h>
#endif
#else
#define COD2_APPLE_SDK 0
#endif

/* Native engine builds can start before a localization file is available. */
#define COD2_STARTUP_ENGLISH COD2_APPLE_SDK

/* COD2_SYSTEM_SDK: built against the system's SDK and C library instead of the
 * reconstructed i386 declarations: the native ports (COD2_APPLE_SDK) and the
 * browser build. */
#if COD2_APPLE_SDK || __EMSCRIPTEN__
#define COD2_SYSTEM_SDK 1
#else
#define COD2_SYSTEM_SDK 0
#endif

/* Spots a 64-bit pointer that passed through a 32-bit slot, zero or sign extended.
 * Every 32-bit pointer would look like one, so this is false there. It is false
 * with the system Direct3D 9 too: with d3d9.dll loaded, 64-bit Windows places
 * engine allocations below 4 GB. The Mac build that draws through Direct3D 9
 * keeps the check: its allocations stay above 4 GB. */
#if __SIZEOF_POINTER__ == 8 && (!COD2_WIN32_D3D9 || defined(__APPLE__))
#define COD2_POINTER_LOOKS_TRUNCATED(pointer) ((uintptr_t)(pointer) + 0x100000000ULL < 0x200000000ULL)
#else
#define COD2_POINTER_LOOKS_TRUNCATED(pointer) 0
#endif

#if defined(__i386__) && defined(__GNUC__) && !defined(__clang__) && !defined(__EMSCRIPTEN__) && !COD2_WINDOWS_NATIVE
#define COD2_GCC_X86_ABI 1
#else
#define COD2_GCC_X86_ABI 0
#endif

#if COD2_GCC_X86_ABI && defined(__APPLE_CC__)
#define COD2_APPLE_GCC_X86_ABI 1
#else
#define COD2_APPLE_GCC_X86_ABI 0
#endif

#if defined(__EMSCRIPTEN__) || ((defined(__APPLE__) || defined(__linux__)) && defined(COD2_X64)) || COD2_WINDOWS_NATIVE
#define __attribute_regparm__(n)
#define __attribute_sseregparm__
#else
#define __attribute_regparm__(n) __attribute__((regparm(n)))
#if COD2_GCC_X86_ABI
#define __attribute_sseregparm__ __attribute__((sseregparm))
#else
#define __attribute_sseregparm__
#endif
#endif

#if COD2_GCC_X86_ABI
#define COD2_REGPARM(n) __attribute__((regparm(n)))
#define COD2_SSEREGPARM __attribute__((sseregparm))
#define COD2_CDECL __attribute__((cdecl))
#define COD2_STDCALL __attribute__((stdcall))
#define COD2_FASTCALL __attribute__((fastcall))
#define COD2_FORCE_ALIGN_ARG_POINTER __attribute__((force_align_arg_pointer))
#define COD2_ALIGNED(n) __attribute__((aligned(n)))
#else
#define COD2_REGPARM(n)
#define COD2_SSEREGPARM
#define COD2_CDECL
#define COD2_STDCALL
#define COD2_FASTCALL
#define COD2_FORCE_ALIGN_ARG_POINTER
#define COD2_ALIGNED(n)
#endif

#if COD2_APPLE_GCC_X86_ABI
#define COD2_REGPARM_AND_STACKPARM __attribute__((regparmandstackparm))
#else
#define COD2_REGPARM_AND_STACKPARM
#endif

#endif
