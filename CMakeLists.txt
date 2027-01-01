# =============================================================================
# unified CMake build for all targets.
#
#   Native Linux (default):
#     cmake -S . -B build/native && cmake --build build/native -j
#       -> build/native/cod2_linux   build/native/cod2_lnxded
#
#   Web (WebAssembly, requires the Emscripten SDK):
#     emcmake cmake -S . -B build/web && cmake --build build/web -j
#       -> build/web/cod2.html (+ cod2.js / cod2.wasm / cod2_fs.js)
#
#   Windows (MinGW cross-compile, see tools/windows/README.md):
#     cmake -S . -B build/win32 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw32.cmake
#     cmake --build build/win32 -j
#       -> build/win32/cod2_win32_ded.exe          (headless, default)
#     add -DCOD2_WIN32_CLIENT=ON for the SDL2/GL client (fetches SDL2 at configure).
#     also add -DCOD2_WIN32_D3D9=ON to use system Direct3D 9.
#     cmake/toolchain-mingw64.cmake gives the same targets on x86_64.
#
# compile_commands.json is emitted for IDE/clangd use.
# =============================================================================
cmake_minimum_required(VERSION 3.16)

# Native-Windows MSVC client build (cl.exe). Set by the msvc-client preset;
# selects the cmake/win32-msvc.cmake path and suppresses the GCC-only -m32 seed
# and the global GAS ASM language (MSVC's blobs become C, not MASM).
option(COD2_WIN_MSVC "Native Windows build with MSVC/cl instead of MinGW" OFF)

# Native port targets use the reconstructed engine with typed data.
option(COD2_X64 "Select the native port build instead of the legacy i386 build" OFF)

# -m32 must be in effect when the native compiler is probed (multilib link
# tests). Seed it ONLY for the plain native 32-bit build — the MinGW (i686) and
# Emscripten toolchains are 32-bit/wasm already and must not see -m32, MSVC
# rejects it outright, and the x64 port wants the native 64-bit ABI.
if(NOT CMAKE_TOOLCHAIN_FILE AND NOT COD2_WIN_MSVC AND NOT COD2_X64)
  set(CMAKE_C_FLAGS_INIT   "-m32")
  set(CMAKE_ASM_FLAGS_INIT "-m32")
endif()

# The GAS .S blobs are a GNU-toolchain concern; the MSVC path uses C data.
if(COD2_WIN_MSVC)
  project(cod2 LANGUAGES C CXX)
else()
  project(cod2 LANGUAGES C ASM)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_C_STANDARD 99)

# MinGW builds the reconciled engine, on i686 or x86_64: COD2_X64 selects those
# engine paths, and pointer-width code keys off the real pointer size. The plain
# ILP32 path below stays selectable but compiles stale logic.
option(COD2_WIN32_LEGACY "MinGW: build the plain non-COD2_X64 path instead" OFF)
if(WIN32 AND DEFINED COD2_WIN32_REAL_D3D9)
  message(FATAL_ERROR
    "COD2_WIN32_REAL_D3D9 was removed. Drop it from the CMake cache and use "
    "-DCOD2_WIN32_CLIENT=ON -DCOD2_WIN32_D3D9=ON with the native MinGW build.")
endif()
if(WIN32 AND NOT MSVC AND NOT COD2_WIN32_LEGACY)
  set(COD2_X64 ON)
elseif(WIN32 AND COD2_WIN32_D3D9)
  message(FATAL_ERROR "COD2_WIN32_D3D9 requires the native MinGW build")
endif()

# git short hash for the crash-reporter build stamp.
if(NOT DEFINED COD2_GIT_HASH)
  execute_process(COMMAND git -C ${CMAKE_SOURCE_DIR} rev-parse --short HEAD
                  OUTPUT_VARIABLE COD2_GIT_HASH OUTPUT_STRIP_TRAILING_WHITESPACE
                  ERROR_QUIET)
endif()
if(NOT COD2_GIT_HASH)
  set(COD2_GIT_HASH "unknown")
endif()

# Common warning-demotions used on every toolchain (reconstructed C trips these).
set(COD2_WNO
  -Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration
  -Wno-error=implicit-int -Wno-error=int-conversion -Wno-error=return-mismatch)

set(COD2_SRC_DIR ${CMAKE_SOURCE_DIR}/src)

# The common native trace state must not add an object to legacy builds.
if(NOT COD2_X64)
  set_source_files_properties(src/PC/qcommon/port_debug.c PROPERTIES HEADER_FILE_ONLY TRUE)
  set_source_files_properties(
    # export-begin: codx
    src/PC/gfx_d3d/r_cod2x_film.c
    # export-end
    src/PC/gfx_d3d/rb_fxlayer.c
    src/PC/gfx_d3d/rb_scenetarget.c
    src/PC/gfx_d3d/rb_prepare.c
    PROPERTIES HEADER_FILE_ONLY TRUE)
  if(NOT EMSCRIPTEN)
    set_source_files_properties(src/PC/universal/com_random.c PROPERTIES HEADER_FILE_ONLY TRUE)
    set_source_files_properties(src/PC/qcommon/match_summary.c src/PC/qcommon/last_minute.c PROPERTIES HEADER_FILE_ONLY TRUE)
    set_source_files_properties(src/PC/qcommon/demo_facts.c PROPERTIES HEADER_FILE_ONLY TRUE)
  endif()
endif()

# export-begin: codx
# Opt-in follows COD2_FEATURE_CFLAGS; keep gate-off object/debug inputs unchanged.
if(COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
  add_compile_definitions(COD2_CODX=1)
  if(APPLE)
    link_libraries("-framework IOKit" "-framework CoreFoundation")
  endif()
else()
  set_source_files_properties(
    src/PC/qcommon/cod2x_identity.c src/PC/qcommon/cod2x_protocol.c
    src/PC/qcommon/cod2x_runtime.c PROPERTIES HEADER_FILE_ONLY TRUE)
endif()

# Full native client extensions never enter legacy object/debug inputs.
if(NOT (COD2_X64 AND COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)"))
  set_source_files_properties(
    src/PC/qcommon/cod2x_policy.c src/PC/qcommon/cod2x_features.c
    src/PC/qcommon/cod2x_text.c
    src/PC/qcommon/cod2x_demo.c src/PC/qcommon/cod2x_url.c src/PC/qcommon/cod2x_pose.c
    src/PC/cgame_mp/cg_cod2x_radar.c src/PC/server_mp/cod2x_server.c
    src/PC/game_mp/g_cod2x_wallbang.c src/PC/server_mp/cod2x_zpam.c
    src/PC/server_mp/cod2x_updater.c src/PC/qcommon/cod2x_http.c src/PC/qcommon/cod2x_http_parse.c src/PC/qcommon/cod2x_json.c
    src/PC/game_mp/g_cod2x_script.c src/PC/server_mp/cod2x_match.c src/PC/qcommon/cod2x_websocket.c
    src/PC/qcommon/cod2x_report.c src/PC/qcommon/cod2x_layer_start.c src/PC/qcommon/cod2x_layer_stop.c
    src/PC/qcommon/cod2x_vmix.c src/PC/cgame_mp/cg_cod2x_spectator.c
    src/PC/gfx_d3d/r_cod2x_xray.c
    PROPERTIES HEADER_FILE_ONLY TRUE)
endif()
# export-end

# export-begin: app
option(COD2_CODX_147 "Enable experimental CoD2x 1.4.7 support" OFF)
# Paired web builds share one launcher, even when the game is Original.
if(COD2_CODX_147 AND (NOT EMSCRIPTEN OR COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)"))
  if(NOT COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
    message(FATAL_ERROR "COD2_CODX_147 requires COD2_CODX (-DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1)")
  endif()
  add_compile_definitions(COD2_CODX_147=1)
else()
  set_source_files_properties(src/PC/ui_mp/ui_cod2x_menu.c src/PC/client_mp/cl_cod2x_data147.c
                             src/PC/game_mp/g_cod2x_board147.c src/PC/qcommon/cod2x_language147.c
    PROPERTIES HEADER_FILE_ONLY TRUE)
endif()
# export-end

# x64 port: expose COD2_X64 to the source so the ILP32 layout pins
# (COD2_ASSERT_FIELD/SIZE in cod2_defs.h) and other arch-specific code can adapt.
# Global so every target/branch below inherits it. No-op for the default 32-bit
# build. Placed before any target is created.
if(COD2_X64)
  add_compile_definitions(COD2_X64=1)
  # add_compile_definitions(COD2_GUARDHEAP=1)  # DIAGNOSTIC: guard-page Z_Malloc to catch heap overruns
endif()

# =============================================================================
if(EMSCRIPTEN)
# ----------------------------------------------------------------------------
# WEB (WebAssembly via Emscripten)
# ----------------------------------------------------------------------------
option(COD2_WEB_WASMFS  "OPFS-backed WASMFS variant (-pthread; needs COOP/COEP)" OFF)
option(COD2_WEB_WORKERFS "Read picked files directly on the game worker (-pthread; needs COOP/COEP)" OFF)

set(WEB_GEN ${CMAKE_SOURCE_DIR}/build/web_gen)

set(WEB_GEN_C
  ${WEB_GEN}/wasm_asm_replacements.c ${WEB_GEN}/bss.c
  ${WEB_GEN}/data.c ${WEB_GEN}/link_stubs.c
  ${WEB_GEN}/missing_c_syms.c ${WEB_GEN}/import_pointers.c)

# --- web source set (mirrors WEB_SRCS) ---------------------------------------
file(GLOB_RECURSE WEB_PC_C    RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/PC/*.c")
file(GLOB_RECURSE WEB_MAC_C   RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/Mac/*.c")
file(GLOB_RECURSE WEB_STUBS_C RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/stubs/*.c")
file(GLOB         WEB_ROOT_C  RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/*.c")
set(WEB_C ${WEB_PC_C} ${WEB_MAC_C} ${WEB_STUBS_C} ${WEB_ROOT_C})
# native asm-data .c, and the blobs replaced by the generated web versions.
list(FILTER WEB_C EXCLUDE REGEX "^src/(data|import_pointers|literals|bss|rodata|strings)\\.c$")
list(FILTER WEB_C EXCLUDE REGEX "^src/stubs/(link_stubs|missing_c_syms|zlib_alloc)\\.c$")
# the Linux platform layer + bundled zlib + web glue are added explicitly.
list(REMOVE_ITEM WEB_C src/stubs/cpp_trampoline.c src/Mac/Tools/MacMSS.c src/PC/qcommon/dl_main.c
  src/Mac/Main/mac_play_dsound.c src/Mac/Main/mac_record_dsound.c)
list(APPEND WEB_C
  src/win32/win_jpeg.c
  src/platform/macos_audio.c src/platform/macos_voice.c
  src/unix/linux_common.c src/unix/linux_input.c src/unix/linux_net.c src/unix/sysdiff_statehash.c
  src/PC/zlib/adler32.c src/PC/zlib/infblock.c src/PC/zlib/infcodes.c src/PC/zlib/inffast.c
  src/PC/zlib/inflate.c src/PC/zlib/inftrees.c src/PC/zlib/infutil.c src/PC/zlib/zutil.c
  src/web/web_download.c src/web/webgl2_compat.c src/web/wasm_aliases.c src/web/cod2_wasmfs_mount.c
  src/web/host_main_loop.c src/web/host_system.c src/web/match_history.c src/web/voice_input.c
  src/web/recording_player.c src/web/hosted_server.c src/web/goodbye.c src/web/fit_display.c
  src/web/match_files.c src/web/last_minute.c)

# export-begin: codx
if(COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
  set_source_files_properties(src/PC/gfx_d3d/r_cod2x_film.c src/PC/qcommon/cod2x_features.c
    src/PC/qcommon/cod2x_policy.c src/PC/qcommon/cod2x_demo.c
    src/PC/qcommon/cod2x_text.c src/PC/qcommon/cod2x_pose.c
    src/PC/cgame_mp/cg_cod2x_radar.c src/PC/cgame_mp/cg_cod2x_spectator.c
    src/PC/server_mp/cod2x_server.c src/PC/game_mp/g_cod2x_wallbang.c
    PROPERTIES HEADER_FILE_ONLY FALSE)
  if(COD2_CODX_147)
    set_source_files_properties(src/PC/qcommon/cod2x_json.c PROPERTIES HEADER_FILE_ONLY FALSE)
  endif()
  list(APPEND WEB_C src/web/cod2x_film.c src/web/cod2x_player_identity.c tools/shadergen/sha256.c)
endif()
# export-end
add_executable(cod2 ${WEB_C} ${WEB_GEN_C})
option(COD2_WEB_DRAW_TIMING "Log CPU draw submission times by rendering path" OFF)
if(COD2_WEB_DRAW_TIMING)
  target_sources(cod2 PRIVATE src/web/draw_timing.c)
  set_property(SOURCE src/web/draw_timing.c src/PC/gfx_d3d/rb_shade.c src/PC/gfx_d3d/r_rendercmds.c
    APPEND PROPERTY COMPILE_DEFINITIONS COD2_DRAW_TIMING=1)
endif()
option(COD2_WEB_NAME_SHADERS "Name each game shader the browser has no program for, once" OFF)
if(COD2_WEB_NAME_SHADERS)
  target_compile_definitions(cod2 PRIVATE COD2_NAME_SHADERS=1)
endif()
# Keep the native network reader bounds in both wasm32 editions.
target_compile_definitions(cod2 PRIVATE WEB_BUILD=1 SDL_DISABLE_IMMINTRIN_H COD2_FEATURE_NET_HARDENING=1)
# src/web/seams: the browser's blocks of shared files, which include them at
# their COD2_HOSTED seams (tools/web/move_host_blocks.py).
target_include_directories(cod2 PRIVATE
  ${COD2_SRC_DIR}/PC/speex ${COD2_SRC_DIR}/PC/zlib ${COD2_SRC_DIR}
  ${COD2_SRC_DIR}/headers ${CMAKE_SOURCE_DIR} ${COD2_SRC_DIR}/web/seams)
# Separate object files let wasm-ld compare the actual caller and callee types.
option(COD2_WEB_CHECK_SIGNATURES "Diagnose wasm function signature mismatches without LTO" OFF)
set(lto_options -flto)
if(COD2_WEB_CHECK_SIGNATURES)
  set(lto_options "")
  target_link_options(cod2 PRIVATE -Wl,--fatal-warnings)
endif()
target_compile_options(cod2 PRIVATE -sUSE_SDL=2 -w ${lto_options} ${COD2_WNO}
  -fno-strict-aliasing -fwrapv
  "$<$<NOT:$<CONFIG:Release>>:-gsource-map>")
set_source_files_properties(src/PC/qcommon/crash_handler.c PROPERTIES
  COMPILE_DEFINITIONS "COD2_GIT_HASH=\"${COD2_GIT_HASH}\"")

# A function that nobody defines ends the link, as on the other platforms (ERROR_ON_UNDEFINED_SYMBOLS is on by
# default). Otherwise the page starts and stops in the middle of a game, at the first call. There are no exceptions.
# A name that two files define ends it too: one of the two would be taken without a word.
set(WEB_LINK
  ${lto_options} -sUSE_SDL=2 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sFULL_ES3=1
  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB -sSTACK_SIZE=5242880
  -sFORCE_FILESYSTEM=1 "$<$<NOT:$<CONFIG:Release>>:-sASSERTIONS=1>" -sEXIT_RUNTIME=0
  -sEXPORTED_RUNTIME_METHODS=callMain,FS,ccall
  --shell-file ${COD2_SRC_DIR}/web/shell.html
  "$<$<NOT:$<CONFIG:Release>>:-g2>")
if(COD2_WEB_WORKERFS AND NOT COD2_WEB_WASMFS)
  set(COD2_WEB_DIRECT_FILES ON)
  set(COD2_WEB_WASMFS ON)
  set(COD2_WEB_WASMFS_GAME_WORKER ON)
endif()
if(COD2_WEB_WASMFS)
  option(COD2_WEB_WASMFS_GAME_WORKER "Run the WasmFS client on a game thread with a transferred canvas" OFF)
  target_sources(cod2 PRIVATE src/web/archive_hash.c tools/shadergen/sha256.c)
  target_compile_options(cod2 PRIVATE -DWEB_WASMFS -pthread)
  set(opfs_library "${COD2_SRC_DIR}/web/opfs_read.js")
  set_property(TARGET cod2 APPEND PROPERTY LINK_DEPENDS "${opfs_library}")
  set(web_exports "_main,_cod2_mount_opfs")
  if(COD2_WEB_DIRECT_FILES)
    set(direct_files "${COD2_SRC_DIR}/web/direct_files.js")
    set_property(TARGET cod2 APPEND PROPERTY LINK_DEPENDS "${direct_files}")
    list(APPEND WEB_LINK --post-js "${direct_files}")
    string(APPEND web_exports ",_wasmfs_create_js_file_backend,_wasmfs_create_file,_close")
  endif()
  list(APPEND WEB_LINK --js-library "${opfs_library}"
       -sWASMFS -pthread
       -sEXPORTED_FUNCTIONS=${web_exports})
  if(COD2_WEB_WASMFS_GAME_WORKER)
    list(APPEND WEB_LINK -sPTHREAD_POOL_SIZE=3 -sPROXY_TO_PTHREAD=1
         -sOFFSCREENCANVAS_SUPPORT=1 "-sOFFSCREENCANVASES_TO_PTHREAD=#canvas")
  else()
    list(APPEND WEB_LINK -sPTHREAD_POOL_SIZE=2)
  endif()
else()
  list(APPEND WEB_LINK -lidbfs.js)   # legacy MEMFS default (matches `make web`)
endif()
target_link_options(cod2 PRIVATE ${WEB_LINK})
include(src/web/mouse_motion.cmake)
if((COD2_WEB_WASMFS AND COD2_WEB_WASMFS_GAME_WORKER) OR COD2_WEB_WORKERFS)
  include(src/web/game_worker.cmake)
endif()
set_target_properties(cod2 PROPERTIES SUFFIX ".html"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# the browser-side loader sits next to cod2.html (shell.html loads it as a sibling).
include(src/web/game_launch.cmake)
set(WEB_ASSETS game_page.js game_start.js archive_writer.js player_key.js host_clock.js hosted_assets.js cod2_fs.js game_config.js game_transport.js game_host.js touch_controls.js voice_input.js launcher.css)
foreach(asset IN LISTS WEB_ASSETS)
  configure_file("${COD2_SRC_DIR}/web/${asset}" "${CMAKE_BINARY_DIR}/${asset}" COPYONLY)
endforeach()
set_property(TARGET cod2 APPEND PROPERTY LINK_DEPENDS
  "${COD2_SRC_DIR}/web/shell.html" "${COD2_SRC_DIR}/web/engine_record.cmake")
add_custom_command(TARGET cod2 POST_BUILD
  COMMAND ${CMAKE_COMMAND} "-DROOT=${CMAKE_BINARY_DIR}" -P "${COD2_SRC_DIR}/web/engine_record.cmake"
  BYPRODUCTS "${CMAKE_BINARY_DIR}/cod2-build.txt" VERBATIM)
# export-begin: app
include(cmake/demofacts.cmake)
cod2_add_web_demofacts()
include(cmake/mapplan.cmake)
cod2_add_web_mapplan()
if(COD2_CODX_147)
  # The recording reader is shared by the two game pages, like the launcher.
  target_compile_definitions(cod2_demofacts PRIVATE COD2_CODX_147=1)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${COD2_SRC_DIR}/web/menu-set147.js")
  file(READ "${COD2_SRC_DIR}/web/menu-set147.js" menu_set)
  file(APPEND "${CMAKE_BINARY_DIR}/cod2_fs.js" "\n${menu_set}")
endif()
include(src/web/launcher/assets.cmake)
# export-else
#| add_custom_command(TARGET cod2 POST_BUILD
#|   COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:cod2>" "${CMAKE_BINARY_DIR}/index.html"
#|   VERBATIM)
# export-end

# =============================================================================
elseif(APPLE AND COD2_X64)
# Native Apple LP64 build; all original platform paths remain unchanged.
include(${CMAKE_SOURCE_DIR}/cmake/macos-arm64.cmake)

# =============================================================================
elseif(COD2_X64 AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
# Native Linux LP64 build; shares the Apple LP64 engine source graph.
include(${CMAKE_SOURCE_DIR}/cmake/linux-x64.cmake)

# =============================================================================
elseif(WIN32 AND COD2_X64 AND NOT MSVC)
# MinGW build of the reconciled engine, on either Windows architecture.
include(${CMAKE_SOURCE_DIR}/cmake/windows-native.cmake)

# =============================================================================
elseif(WIN32 AND MSVC)
# ----------------------------------------------------------------------------
# WINDOWS / MSVC (cl.exe) -- additive native-Windows client build.
# Self-contained in cmake/win32-msvc.cmake so the MinGW path below is untouched.
# ----------------------------------------------------------------------------
include(${CMAKE_SOURCE_DIR}/cmake/win32-msvc.cmake)

# =============================================================================
elseif(WIN32)
# ----------------------------------------------------------------------------
# WINDOWS (MinGW cross-compile: cod2_win32_ded.exe / cod2_win32.exe)
# ----------------------------------------------------------------------------
option(COD2_WIN32_CLIENT "SDL2/GL client (needs static SDL2 libs) instead of the headless server" OFF)

# -Wreturn-mismatch is GCC 14; older MinGW compilers reject the -Wno-error form.
include(CheckCCompilerFlag)
check_c_compiler_flag(-Wno-error=return-mismatch COD2_WIN_HAS_RETURN_MISMATCH)
if(NOT COD2_WIN_HAS_RETURN_MISMATCH)
  list(REMOVE_ITEM COD2_WNO -Wno-error=return-mismatch)
endif()

# win32 C flags (mirror Makefile.win32 WCFLAGS); -fcommon is essential (tentative
# BSS defs in both bss.c and the reconstructed .c rely on the pre-GCC-10 merge).
add_compile_definitions(COD2_PORT_DEBUG=0)
add_compile_options(
  "$<$<COMPILE_LANGUAGE:C>:-w;-g;-msse;-fcommon;-DSDL_DISABLE_IMMINTRIN_H>"
  "$<$<COMPILE_LANGUAGE:C>:-include;${COD2_SRC_DIR}/headers/win32_compat.h>"
  "$<$<COMPILE_LANGUAGE:C>:-D_GNU_SOURCE=1;-DWIN32;-D_WIN32>"
  "$<$<COMPILE_LANGUAGE:C>:${COD2_WNO}>"
  "$<$<COMPILE_LANGUAGE:ASM>:-m32>")
include_directories(${COD2_SRC_DIR}/PC/speex ${COD2_SRC_DIR} ${COD2_SRC_DIR}/headers ${COD2_SRC_DIR}/win32/shims ${CMAKE_SOURCE_DIR})

# PE link: same seam aliases as Linux, but every C symbol carries PE's leading '_'.
set(COD2_WIN_LINK
  -static -static-libgcc -static-libstdc++
  -Wl,--allow-multiple-definition -Wl,--wrap,R_Error
  -Wl,--defsym,___mh_execute_header=0x1000
  -Wl,--defsym,_level_ptr=_level
  -Wl,--defsym,_g_entities_ptr=_g_entities
  -Wl,--defsym,_scr_const_ptr=_scr_const
  -Wl,--defsym,_playerCorpseInfo_ptr=_g_scr_data
  -Wl,--defsym,_g_renderer_ptr=_re
  -Wl,--defsym,_scrAnimPub_ptr=_scrAnimPub
  -Wl,--defsym,_scrCompPub_ptr=_scrCompilePub
  -Wl,--defsym,_scrParserPub_ptr=_scrParserPub
  -Wl,--defsym,_r_frontEndData_ptr=_rg
  -Wl,--defsym,_r_sys_ptr=_ri
  -Wl,--defsym,_r_limits_ptr=_vidConfig
  -Wl,--defsym,_sv_ptr=_sv
  -Wl,--defsym,_svs_ptr=_svs
  -Wl,--defsym,_cg_globUI=_legacyHacks
  -Wl,--defsym,_g_time=_imp_level_bgs
  -Wl,--defsym,_g_time_ptr=_imp_bgs)
set(COD2_WIN_LIBS ws2_32 winmm z stdc++ winpthread dbghelp)

if(COD2_WIN32_CLIENT)
  add_compile_definitions(W32_CLIENT)
  include_directories(${COD2_SRC_DIR}/win32/sdl2/include)
  list(APPEND COD2_WIN_LINK -L${COD2_SRC_DIR}/win32/sdl2/lib)
  list(APPEND COD2_WIN_LIBS SDL2 opengl32 imm32 ole32 oleaut32 version uuid
       setupapi shell32 dinput8 gdi32 advapi32 user32 kernel32 winmm ws2_32)
  set(W32_EXE cod2_win32)
else()
  add_compile_definitions(DEDICATED)
  set(W32_EXE cod2_win32_ded)
endif()
# source set (mirror WIN_C_SRCS): src/PC, src/Mac, src/stubs, src/win32, and
# src-root files, minus the native-asm
# data .c, cpp_trampoline, agl_stubs, and the bundled-zlib inflate split (use -lz).
file(GLOB_RECURSE W_PC_C    CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/PC/*.c")
file(GLOB_RECURSE W_MAC_C   CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/Mac/*.c")
file(GLOB_RECURSE W_STUBS_C CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/stubs/*.c")
file(GLOB_RECURSE W_WIN_C   CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/win32/*.c")
file(GLOB         W_ROOT_C  CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/*.c")
set(WIN_C ${W_PC_C} ${W_MAC_C} ${W_STUBS_C} ${W_WIN_C} ${W_ROOT_C})
list(FILTER WIN_C EXCLUDE REGEX "^src/(data|import_pointers|literals)\\.c$")
list(FILTER WIN_C EXCLUDE REGEX "^src/stubs/(cpp_trampoline|agl_stubs)\\.c$")
# MSVC-only shims: dirent_msvc.c would replace MinGW's opendir/readdir with an
# incompatible struct dirent.
list(FILTER WIN_C EXCLUDE REGEX "^src/win32/shims-msvc/")
# The platform layer of cmake/windows-native.cmake.
list(FILTER WIN_C EXCLUDE REGEX "^src/win32/win_(system|window|ded_stubs)\\.c$")
list(FILTER WIN_C EXCLUDE REGEX "^src/PC/zlib/(inflate|infblock|infcodes|inffast|inftrees|infutil|adler32|zutil)\\.c$")
list(APPEND WIN_C src/blobs/bss.c src/unix/sysdiff_statehash.c)
if(COD2_WIN32_CLIENT)
  list(APPEND WIN_C src/unix/linux_input.c)   # pure-SDL2 event pump, works on win32
else()
  list(REMOVE_ITEM WIN_C src/win32/gl_loader.c)  # client-only (real GL loader)
endif()

# ELF .S data blobs -> PE/COFF .S, then assemble (data/literals/import_pointers/vtables).
set(W32GEN ${CMAKE_SOURCE_DIR}/build/win_gen)
set(WIN_ASM_GEN ${W32GEN}/data.win.S ${W32GEN}/literals.win.S ${W32GEN}/import_pointers.win.S)
set_source_files_properties(${WIN_ASM_GEN} PROPERTIES LANGUAGE ASM)

# PE link aliases for C++ symbols stored in the (C-compiled) data blobs: the C
# compiler prefixes them to '___ZN...' (common syms, no address until link), so
# we point the '__ZN...' references at them with --defsym (an asm .set can't
# bind a common symbol). Generated at configure time from the blob sources.
file(STRINGS ${W32GEN}/cxx_defsyms_c.txt COD2_CXX_DEFSYMS_C)
file(STRINGS ${W32GEN}/cxx_defsyms_asm.txt COD2_CXX_DEFSYMS_ASM)
foreach(pair ${COD2_CXX_DEFSYMS_C} ${COD2_CXX_DEFSYMS_ASM})
  list(APPEND COD2_WIN_LINK -Wl,--defsym,${pair})
endforeach()

set_source_files_properties(src/PC/qcommon/crash_handler.c PROPERTIES
  COMPILE_DEFINITIONS "COD2_GIT_HASH=\"${COD2_GIT_HASH}\"")

add_executable(${W32_EXE} ${WIN_C} ${WIN_ASM_GEN})
target_link_options(${W32_EXE} PRIVATE ${COD2_WIN_LINK})
target_link_libraries(${W32_EXE} PRIVATE ${COD2_WIN_LIBS})
set_target_properties(${W32_EXE} PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR} SUFFIX ".exe")

# Optional, experimental: build the renderer as a swap-in DLL plus a DLL-loading
# engine exe. Only meaningful for the win32 client; built explicitly
# (cmake --build build-win32 --target gfxdll), never part of `all`.
#   -> gfx_d3d_mp_x86_s.dll        (renderer DLL, exports GetRefAPI)
#   -> cod2_win32_gfxdll.exe       (engine that LoadLibrary's it at runtime)
# The renderer<->engine bridge is PRE-GENERATED and committed under build/gfxdll/:
# lean_*.win.S are the engine data blobs sliced down to only the closure the
# renderer references (the rest -- and the ~2200 function refs that were no-op
# stubs -- dropped), plus the thunks/stubs/data/glue/defsyms for that lean
# boundary. Pure compile+link -- no scripts or build-time tools.
if(COD2_WIN32_CLIENT)
  file(GLOB GFXDLL_RENDERER CONFIGURE_DEPENDS
    ${COD2_SRC_DIR}/PC/gfx_d3d/*.c ${COD2_SRC_DIR}/Mac/DirectX_9/*.c)
  set(GFXDLL_UTIL
    ${COD2_SRC_DIR}/PC/qcommon/q_math.c       ${COD2_SRC_DIR}/PC/universal/assertive.c
    ${COD2_SRC_DIR}/PC/universal/com_convexhull.c ${COD2_SRC_DIR}/PC/universal/com_math.c
    ${COD2_SRC_DIR}/PC/universal/com_memory.c ${COD2_SRC_DIR}/PC/universal/com_shared.c
    ${COD2_SRC_DIR}/PC/universal/fft.c        ${COD2_SRC_DIR}/PC/universal/q_parse.c
    ${COD2_SRC_DIR}/PC/universal/q_shared.c   ${COD2_SRC_DIR}/PC/universal/surfaceflags.c
    ${COD2_SRC_DIR}/stubs/cpp_compat.c        ${COD2_SRC_DIR}/stubs/link_stubs.c
    ${COD2_SRC_DIR}/stubs/macos_compat.c      ${COD2_SRC_DIR}/stubs/material_state_maps.c
    ${COD2_SRC_DIR}/stubs/material_tech_names.c ${COD2_SRC_DIR}/stubs/missing_c_syms.c
    ${COD2_SRC_DIR}/win32/gl_loader.c         ${COD2_SRC_DIR}/blobs/bss.c)
  add_library(gfx_d3d_mp_x86_s SHARED
    build/gfxdll/force_thunks.s build/gfxdll/printfwd.c
    build/gfxdll/cpp_abi.s      build/gfxdll/glue.c
    ${GFXDLL_RENDERER} ${GFXDLL_UTIL}
    build/gfxdll/lean_data.win.S build/gfxdll/lean_literals.win.S
    build/gfxdll/lean_import_pointers.win.S
    build/gfxdll/thunks.s build/gfxdll/stubs.c build/gfxdll/data.c)
  set_source_files_properties(
    build/gfxdll/force_thunks.s build/gfxdll/cpp_abi.s build/gfxdll/thunks.s
    build/gfxdll/lean_data.win.S build/gfxdll/lean_literals.win.S
    build/gfxdll/lean_import_pointers.win.S
    PROPERTIES LANGUAGE ASM)
  file(STRINGS build/gfxdll/cxx_defsyms.txt GFXDLL_CXXDEF)
  set(GFXDLL_LINK -static -static-libgcc -Wl,--allow-multiple-definition
                  -Wl,--defsym,___mh_execute_header=0x1000)
  foreach(p ${GFXDLL_CXXDEF})
    list(APPEND GFXDLL_LINK -Wl,--defsym,${p})
  endforeach()
  execute_process(COMMAND ${CMAKE_C_COMPILER} -print-file-name=libstdc++.a
                  OUTPUT_VARIABLE GFX_LSCPP OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${CMAKE_C_COMPILER} -print-file-name=libsupc++.a
                  OUTPUT_VARIABLE GFX_LSUP OUTPUT_STRIP_TRAILING_WHITESPACE)
  target_link_options(gfx_d3d_mp_x86_s PRIVATE ${GFXDLL_LINK}
    -L${COD2_SRC_DIR}/win32/sdl2/lib ${CMAKE_SOURCE_DIR}/build/gfxdll/gfxdll.def)
  target_link_libraries(gfx_d3d_mp_x86_s PRIVATE
    -Wl,-Bstatic SDL2 -Wl,-Bdynamic
    opengl32 gdi32 user32 kernel32 winmm imm32 ole32 oleaut32 version uuid
    setupapi shell32 dinput8 advapi32 hid ws2_32 ${GFX_LSCPP} ${GFX_LSUP})
  set_target_properties(gfx_d3d_mp_x86_s PROPERTIES
    PREFIX "" SUFFIX ".dll" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

  # the DLL-loading engine exe: the client, with the 3 loader TUs compiled
  # -DCOD2_GFX_DLL (CL_InitRef LoadLibrary's the DLL at runtime).
  add_library(gfxdll_loader OBJECT
    ${COD2_SRC_DIR}/PC/client_mp/cl_main_mp.c
    ${COD2_SRC_DIR}/PC/win32/gfx_v60_threads.c
    ${COD2_SRC_DIR}/PC/win32/gfx_dll_v60.c)
  target_compile_definitions(gfxdll_loader PRIVATE COD2_GFX_DLL)
  set(WIN_C_GFXDLL ${WIN_C})
  list(REMOVE_ITEM WIN_C_GFXDLL
    src/PC/client_mp/cl_main_mp.c src/PC/win32/gfx_v60_threads.c src/PC/win32/gfx_dll_v60.c)
  add_executable(cod2_win32_gfxdll
    ${WIN_C_GFXDLL} ${WIN_ASM_GEN} $<TARGET_OBJECTS:gfxdll_loader>)
  target_link_options(cod2_win32_gfxdll PRIVATE ${COD2_WIN_LINK})
  target_link_libraries(cod2_win32_gfxdll PRIVATE ${COD2_WIN_LIBS})
  set_target_properties(cod2_win32_gfxdll PROPERTIES
    SUFFIX ".exe" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

  add_custom_target(gfxdll DEPENDS gfx_d3d_mp_x86_s cod2_win32_gfxdll)
endif()

# =============================================================================
else()
# ----------------------------------------------------------------------------
# NATIVE Linux (cod2_linux + cod2_lnxded)
# ----------------------------------------------------------------------------
option(COD2_DEBUG "-O0, no hardening (gdb / canary-UB work; mirrors DEBUG=1)" OFF)
set(COD2_FEATURE_CFLAGS "" CACHE STRING "Pass-through feature gates, e.g. -DCOD2_PATCH_13=1")
set(COD2_WWWDL_LIBS "-l:libcurl.so.4" CACHE STRING "1.3 redirected-download backend lib")

# Architecture seam (COD2_X64): the original build is ILP32/x86 (-m32, /usr/lib32,
# 4-byte-stack-boundary). The x64 port uses the native LP64 ABI instead. Every
# value below defaults to the original 32-bit one so existing builds are byte-for-
# byte unchanged when COD2_X64=OFF.
if(COD2_X64)
  set(COD2_ARCH_CFLAGS "")                                 # native x86_64
  set(COD2_ARCH_LDFLAGS "")
  set(COD2_LIBSTDCPP "stdc++" CACHE STRING "C++ runtime")  # native libstdc++
  set(COD2_ARCH_LIBDIRS "")
else()
  set(COD2_ARCH_CFLAGS -m32 -mincoming-stack-boundary=2)
  set(COD2_ARCH_LDFLAGS -m32)
  set(COD2_LIBSTDCPP "/usr/lib32/libstdc++.so.6" CACHE STRING "32-bit libstdc++")
  set(COD2_ARCH_LIBDIRS -L/usr/lib32 -L/usr/lib/i386-linux-gnu)
endif()

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(SDL2 sdl2)
endif()
if(NOT SDL2_FOUND)
  set(SDL2_INCLUDE_DIRS /usr/include/SDL2)
  set(SDL2_LIBRARIES SDL2)
endif()

if(COD2_DEBUG)
  set(COD2_OPT_FLAGS -O0)
  set(COD2_HARDEN_CFLAGS "")
  set(COD2_HARDEN_LDFLAGS "")
else()
  set(COD2_OPT_FLAGS
      -O2 -fno-strict-aliasing -fwrapv -fno-strict-overflow
      -fno-delete-null-pointer-checks -D_FORTIFY_SOURCE=2)
  set(COD2_HARDEN_CFLAGS -fstack-protector-strong -fstack-clash-protection)
  set(COD2_HARDEN_LDFLAGS -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack)
endif()

separate_arguments(COD2_FEATURE_LIST UNIX_COMMAND "${COD2_FEATURE_CFLAGS}")

add_compile_options(
  "$<$<COMPILE_LANGUAGE:C>:${COD2_ARCH_CFLAGS};-fno-pie;-no-pie;-w;-g;-msse;-fno-omit-frame-pointer>"
  "$<$<COMPILE_LANGUAGE:C>:-DSDL_DISABLE_IMMINTRIN_H>"
  "$<$<COMPILE_LANGUAGE:C>:${SDL2_CFLAGS_OTHER}>"
  "$<$<COMPILE_LANGUAGE:C>:${COD2_OPT_FLAGS}>"
  "$<$<COMPILE_LANGUAGE:C>:${COD2_WNO}>"
  "$<$<COMPILE_LANGUAGE:C>:${COD2_HARDEN_CFLAGS}>"
  "$<$<COMPILE_LANGUAGE:C>:${COD2_FEATURE_LIST}>"
)
include_directories(${COD2_SRC_DIR}/PC/speex ${COD2_SRC_DIR} ${COD2_SRC_DIR}/headers ${CMAKE_SOURCE_DIR} ${SDL2_INCLUDE_DIRS})

add_link_options(${COD2_ARCH_LDFLAGS} -no-pie ${COD2_ARCH_LIBDIRS} -rdynamic ${COD2_HARDEN_LDFLAGS})

set(COD2_LINK_EXTRA
  -Wl,--wrap,R_Error
  -Wl,--defsym,__mh_execute_header=0x1000
  -Wl,--defsym,level_ptr=level
  -Wl,--defsym,g_entities_ptr=g_entities
  -Wl,--defsym,scr_const_ptr=scr_const
  -Wl,--defsym,playerCorpseInfo_ptr=g_scr_data
  -Wl,--defsym,g_renderer_ptr=re
  -Wl,--defsym,scrAnimPub_ptr=scrAnimPub
  -Wl,--defsym,scrCompPub_ptr=scrCompilePub
  -Wl,--defsym,scrParserPub_ptr=scrParserPub
  -Wl,--defsym,r_frontEndData_ptr=rg
  -Wl,--defsym,r_sys_ptr=ri
  -Wl,--defsym,r_limits_ptr=vidConfig
  -Wl,--defsym,sv_ptr=sv
  -Wl,--defsym,svs_ptr=svs
  -Wl,--defsym,cg_globUI=legacyHacks
  -Wl,--defsym,g_time=imp_level_bgs
  -Wl,--defsym,g_time_ptr=imp_bgs)

set(COD2_LIBS GL X11 m pthread dl z ${COD2_LIBSTDCPP} ${SDL2_LIBRARIES})
if(COD2_WWWDL_LIBS)
  separate_arguments(COD2_WWWDL_LIST UNIX_COMMAND "${COD2_WWWDL_LIBS}")
  list(APPEND COD2_LIBS ${COD2_WWWDL_LIST})
endif()

file(GLOB_RECURSE COD2_PC_C    CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/PC/*.c")
file(GLOB_RECURSE COD2_MAC_C   CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/Mac/*.c")
file(GLOB_RECURSE COD2_STUBS_C CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/stubs/*.c")
file(GLOB         COD2_ROOT_C  CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/*.c")
set(ALL_C ${COD2_PC_C} ${COD2_MAC_C} ${COD2_STUBS_C} ${COD2_ROOT_C})
file(GLOB_RECURSE COD2_PC_ASM    CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/PC/*.S")
file(GLOB_RECURSE COD2_STUBS_ASM CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/stubs/*.S")
file(GLOB         COD2_ROOT_ASM  CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} "${COD2_SRC_DIR}/*.S")
set(ALL_ASM ${COD2_PC_ASM} ${COD2_STUBS_ASM} ${COD2_ROOT_ASM})

list(FILTER ALL_C EXCLUDE REGEX "(^|/)(inflate|infblock|infcodes|inffast|inftrees|infutil|adler32|zutil)\\.c$")
list(FILTER ALL_C EXCLUDE REGEX "^src/(data|import_pointers|literals)\\.c$")
list(FILTER ALL_ASM EXCLUDE REGEX "^src/(data|import_pointers|literals|vtables)\\.S$|^src/stubs/cpp_trampoline\\.S$")

list(APPEND ALL_C
  src/blobs/bss.c src/unix/linux_common.c src/unix/linux_input.c src/unix/linux_net.c src/unix/sysdiff_statehash.c)

set(GEN_DIR ${CMAKE_SOURCE_DIR}/build/native_gen)
if(NOT EXISTS ${GEN_DIR}/import_pointers_native.c)
  message(FATAL_ERROR "missing ${GEN_DIR}/import_pointers_native.c (a prebuilt DATA_PORTABLE artifact)")
endif()
set(GEN_C ${GEN_DIR}/data32.c ${GEN_DIR}/literals32.c ${GEN_DIR}/import_pointers_native.c)
if(COD2_X64)
  include(cmake/datagen.cmake)
  cod2_generate_typed_blobs(GEN_C)
  list(REMOVE_ITEM ALL_C src/blobs/bss.c)
endif()

set_source_files_properties(src/PC/qcommon/crash_handler.c PROPERTIES
  COMPILE_DEFINITIONS "COD2_GIT_HASH=\"${COD2_GIT_HASH}\"")

set(COD2_DED_GUARDED src/Mac/Main/mac_main.c src/PC/qcommon/common.c)
list(REMOVE_ITEM ALL_C ${COD2_DED_GUARDED})

add_library(cod2_objs OBJECT ${ALL_C} ${ALL_ASM} ${GEN_C})

add_executable(cod2_linux $<TARGET_OBJECTS:cod2_objs> ${COD2_DED_GUARDED})
target_link_libraries(cod2_linux PRIVATE ${COD2_LIBS})
target_link_options(cod2_linux PRIVATE ${COD2_LINK_EXTRA})

add_executable(cod2_lnxded $<TARGET_OBJECTS:cod2_objs> ${COD2_DED_GUARDED})
target_compile_definitions(cod2_lnxded PRIVATE DEDICATED)
target_link_libraries(cod2_lnxded PRIVATE ${COD2_LIBS})
target_link_options(cod2_lnxded PRIVATE ${COD2_LINK_EXTRA})

set_target_properties(cod2_linux cod2_lnxded PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

endif()
