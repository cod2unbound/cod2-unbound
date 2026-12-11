# Native Apple platform. Typed engine data/import slots are supplied by WS2.
set(CMAKE_OSX_ARCHITECTURES arm64)
set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "Minimum native macOS version" FORCE)
# export-begin: app
option(COD2_MACOS_RELEASE "Require a portable pinned-SDL release build" OFF)
set(COD2_RELEASE_VERSION "" CACHE STRING "Release version override (empty uses RELEASE_VERSION)")
if(NOT COD2_RELEASE_VERSION)
  file(STRINGS "${CMAKE_SOURCE_DIR}/RELEASE_VERSION" COD2_RELEASE_VERSION LIMIT_COUNT 1)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/RELEASE_VERSION")
if(NOT COD2_RELEASE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "COD2_RELEASE_VERSION must be N.N.N")
endif()
# export-end
enable_language(CXX OBJC)
find_library(COD2_AUDIO_FRAMEWORK AudioToolbox REQUIRED)
find_library(COD2_COREAUDIO_FRAMEWORK CoreAudio REQUIRED)
find_library(COD2_GAMECONTROLLER_FRAMEWORK GameController REQUIRED)
find_library(COD2_FOUNDATION_FRAMEWORK Foundation REQUIRED)
find_package(SDL2 CONFIG REQUIRED)
# export-begin: app
if(COD2_MACOS_RELEASE)
  set(COD2_MACOS_SDL_PREFIX "" CACHE PATH "Pinned SDL install prefix for release bundles")
  if(NOT COD2_MACOS_SDL_PREFIX)
    message(FATAL_ERROR "Release bundles require COD2_MACOS_SDL_PREFIX; use scripts/package-release.sh")
  endif()
  set(CMAKE_SKIP_BUILD_RPATH TRUE)
  set(COD2_MACOS_APP_FRAMEWORK_ARGS --frameworks "${COD2_MACOS_SDL_PREFIX}")
  # A shipped program must not carry this machine's folders: file names in messages are
  # written relative to the source tree, and the linker leaves out the debug map, which
  # names every object file by its full path. Function names stay in the symbol table.
  add_compile_options("-ffile-prefix-map=${CMAKE_BINARY_DIR}=build" "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
  add_link_options(-Wl,-S)
endif()
# export-end
file(GLOB MACOS_PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/src/platform/*.[cm]" "${CMAKE_SOURCE_DIR}/src/platform/*.cpp")
set_property(SOURCE ${MACOS_PLATFORM_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
  -Werror=unguarded-availability -Werror=unguarded-availability-new)
find_library(COD2_OPENGL_FRAMEWORK OpenGL REQUIRED)
find_package(ZLIB REQUIRED)
find_library(COD2_CURL_LIBRARY curl REQUIRED)

file(GLOB_RECURSE MACOS_PC_C CONFIGURE_DEPENDS "${COD2_SRC_DIR}/PC/*.c")
file(GLOB_RECURSE MACOS_MAC_C CONFIGURE_DEPENDS "${COD2_SRC_DIR}/Mac/*.c")
file(GLOB_RECURSE MACOS_STUBS_C CONFIGURE_DEPENDS "${COD2_SRC_DIR}/stubs/*.c")
file(GLOB MACOS_ROOT_C CONFIGURE_DEPENDS "${COD2_SRC_DIR}/*.c")
set(MACOS_C ${MACOS_PC_C} ${MACOS_MAC_C} ${MACOS_STUBS_C} ${MACOS_ROOT_C})
# export-begin: app
# Metal providers belong only to the native client, never the dedicated graph.
list(FILTER MACOS_C EXCLUDE REGEX "/Mac/Metal/")
# export-end
# Use the SDK zlib, as in the native Linux build. No 32-bit data generators or ASM.
list(FILTER MACOS_C EXCLUDE REGEX "/PC/zlib/(inflate|infblock|infcodes|inffast|inftrees|infutil|adler32|zutil)\\.c$")
list(FILTER MACOS_C EXCLUDE REGEX "/(data|import_pointers|literals)\\.c$")
# Native replacements own these platform APIs; legacy stubs never intercept SDK calls.
list(FILTER MACOS_C EXCLUDE REGEX "/Mac/Tools/(MacDisplay|MacThreads|CCircularBuffer|CAudioRecorder|MacMSS[^/]*)\\.c$")
list(FILTER MACOS_C EXCLUDE REGEX "/stubs/(agl_stubs|audio_stubs|cpp_compat|cpp_trampoline|fx_override)\\.c$")
# The real CoreFoundation and IOKit must win: these stubs return 0 and would
# shadow the frameworks for every call made from this binary.
list(FILTER MACOS_C EXCLUDE REGEX "/stubs/(iokit_stubs|corefoundation_stubs)\\.c$")
list(APPEND MACOS_C src/unix/linux_common.c src/unix/linux_net.c src/unix/sysdiff_statehash.c
  src/platform/macos_system.c src/platform/macos_threads.c src/platform/macos_ring.c
  src/platform/macos_cpp_abi.cpp src/platform/macos_abs_symbols.c src/platform/macos_launch.c)
# These C frames propagate native C++ exceptions to their owning bridge/caller.
set_property(SOURCE src/platform/macos_threads.c src/Mac/DirectX_9/COpenGLVAO.c
  APPEND PROPERTY COMPILE_OPTIONS -fexceptions)
list(FILTER MACOS_C EXCLUDE REGEX "/Mac/Main/(mac_play_dsound|mac_record_dsound)\\.c$")
set(MACOS_DED_C ${MACOS_C})
list(FILTER MACOS_DED_C EXCLUDE REGEX "/(Mac/DirectX_9|PC/gfx_d3d|PC/cgame|PC/cgame_mp|PC/ui|PC/ui_mp|PC/EffectsCore|PC/client_mp|PC/groupvoice)/")
# Retain the CPU effect templates, lengths and server visibility implementation.
foreach(unit FxUtil Fxexport FxScheduler FxScheduler_load_obj FxTemplate FxSystem
    GenericParser2 FxChannel FxCurve FxCurve_load_obj FxMemMgr)
  list(APPEND MACOS_DED_C "${COD2_SRC_DIR}/PC/EffectsCore/${unit}.c")
endforeach()
list(FILTER MACOS_DED_C EXCLUDE REGEX "/PC/(snd|win32/cinematics)\\.c$")
list(FILTER MACOS_DED_C EXCLUDE REGEX "/Mac/Main/(mac_input|mac_decode|mac_sound)\\.c$")
# A dedicated build never loads the client sound driver or group voice output.
list(FILTER MACOS_DED_C EXCLUDE REGEX "/PC/win32/(snd_driver|win_voice)\\.c$")
# export-begin: codx
list(FILTER MACOS_DED_C EXCLUDE REGEX "/PC/qcommon/cod2x_(features|demo|url|vmix)\\.c$")
# export-end

# Typed LP64 data generated from the Mac binary's STABS (WS2, tools/datagen).
include(${CMAKE_SOURCE_DIR}/cmake/datagen.cmake)
cod2_generate_typed_blobs(MACOS_GEN_C)
list(APPEND MACOS_C ${MACOS_GEN_C})
# The verified blobs retain every client import for round-trip auditing. A
# dedicated-only view removes retention annotations so dead_strip follows the
# actual server graph, rather than pulling in renderer/voice/UI owners.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(MACOS_DED_GEN_DIR "${CMAKE_BINARY_DIR}/dedicated_gen")
set(MACOS_DED_GEN_C)
foreach(source ${MACOS_GEN_C})
  get_filename_component(name "${source}" NAME)
  list(APPEND MACOS_DED_GEN_C "${MACOS_DED_GEN_DIR}/${name}")
endforeach()
add_custom_command(OUTPUT ${MACOS_DED_GEN_C} "${MACOS_DED_GEN_DIR}/typed_types.h"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/server/dedicated_data.py"
    "${MACOS_DED_GEN_DIR}" ${MACOS_GEN_C}
  DEPENDS ${MACOS_GEN_C} "${CMAKE_SOURCE_DIR}/tools/server/dedicated_data.py"
  VERBATIM)
list(APPEND MACOS_DED_C ${MACOS_DED_GEN_C})

foreach(target cod2_macos cod2_macos_ded)
  if(target STREQUAL "cod2_macos_ded")
    add_executable(${target} ${MACOS_DED_C})
  else()
    add_executable(${target} ${MACOS_C})
  endif()
  # Both executables consume the same generated blobs. Finish their shared
  # producer before parallel Make targets can start compiling either view.
  add_dependencies(${target} cod2_datagen)
  target_include_directories(${target} PRIVATE
    ${COD2_SRC_DIR}/PC/speex ${COD2_SRC_DIR} ${COD2_SRC_DIR}/headers ${CMAKE_SOURCE_DIR})
  # Respect CMAKE_BUILD_TYPE optimization; Debug/unspecified still default to O0.
  # -fwrapv: the game's arithmetic was written for x86, where signed overflow
  # wraps (a server time near INT_MAX plus a delta byte, hashes, timers).
  target_compile_options(${target} PRIVATE -g -fcommon -ffp-contract=off
    -fno-strict-aliasing -fwrapv ${COD2_WNO}
    -Wshorten-64-to-32 -Wpointer-to-int-cast -Wint-to-pointer-cast
    -Wint-conversion -Wincompatible-pointer-types -Wvoid-pointer-to-int-cast
    -Wno-typedef-redefinition -Wno-duplicate-decl-specifier
    -ferror-limit=0)
  target_link_libraries(${target} PRIVATE ZLIB::ZLIB c++ "-framework IOKit" "-framework CoreFoundation" "-framework CoreServices")
  target_compile_features(${target} PRIVATE cxx_std_17)
  # export-begin: app
  target_compile_definitions(${target} PRIVATE COD2_RELEASE_VERSION="${COD2_RELEASE_VERSION}")
  # export-end
  # ld64 equivalents of the MinGW --defsym seam aliases in CMakeLists.txt.
  target_link_options(${target} PRIVATE
    "LINKER:-alias,_g_entities,_g_entities_ptr"
    "LINKER:-alias,_imp_bgs,_g_time_ptr"
    "LINKER:-alias,_scr_const,_scr_const_ptr"
    "LINKER:-alias,_sv,_sv_ptr"
    "LINKER:-alias,_svs,_svs_ptr")
endforeach()
# vidConfig lives in the renderer, which the dedicated server does not build.
target_link_options(cod2_macos PRIVATE "LINKER:-alias,_vidConfig,_r_limits_ptr")
target_sources(cod2_macos PRIVATE src/platform/macos_frame_trace.c)
target_sources(cod2_macos PRIVATE src/unix/linux_input.c src/platform/macos_display.c src/platform/macos_window.m
  src/platform/macos_rawmouse.m src/platform/macos_audio.c src/platform/macos_voice.c
  src/platform/macos_record.c src/platform/macos_microphone.m
  src/platform/macos_jpeg.c)
set_property(SOURCE src/platform/macos_rawmouse.m APPEND PROPERTY COMPILE_OPTIONS -fobjc-arc)
# export-begin: app
# Native object/resource/presentation providers; Classic remains the default.
target_sources(cod2_macos PRIVATE src/Mac/Metal/metal_core.m
  src/Mac/Metal/metal_dispatch.m src/Mac/Metal/metal_gpu.m
  src/Mac/Metal/metal_backend.m src/Mac/Metal/metal_frame.m
  src/Mac/Metal/metal_resources.m src/Mac/Metal/resource_formats.m
  src/platform/macos_metal_present.m)
set_property(SOURCE src/Mac/Metal/metal_gpu.m src/Mac/Metal/metal_frame.m
  src/Mac/Metal/metal_resources.m src/platform/macos_metal_present.m APPEND PROPERTY COMPILE_OPTIONS
  -fobjc-arc -Werror=unguarded-availability -Werror=unguarded-availability-new)
target_link_libraries(cod2_macos PRIVATE "-framework Metal" "-framework QuartzCore" "-framework IOSurface")
# export-end
# The renderer renders into the exact r_mode framebuffer; presentation scales it.
set_source_files_properties(src/PC/gfx_d3d/rb_state.c src/PC/gfx_d3d/r_screenshot.c PROPERTIES
  COMPILE_DEFINITIONS "glDrawBuffer=MacGL_DrawBuffer;glReadBuffer=MacGL_ReadBuffer")
target_link_libraries(cod2_macos PRIVATE SDL2::SDL2 ${COD2_OPENGL_FRAMEWORK} ${COD2_CURL_LIBRARY}
  ${COD2_AUDIO_FRAMEWORK} ${COD2_COREAUDIO_FRAMEWORK}
  ${COD2_GAMECONTROLLER_FRAMEWORK} ${COD2_FOUNDATION_FRAMEWORK}
  "-framework ImageIO" "-framework CoreGraphics" "-framework AppKit" "-framework AVFoundation")
# export-begin: app
# The client can render through libd3d9metal (mtld3d's Direct3D 9 on Metal) with
# the renderer's system-Direct3D-9 path, instead of the OpenGL device layer.
# COD2_D3D9METAL_DIR is the install prefix from scripts/build-d3d9metal.sh
# (include/d3d9metal.h, lib/libd3d9metal.dylib). The game's HLSL is compiled in
# process with libvkd3d-shader, from COD2_VKD3D_PREFIX (scripts/build-vkd3d.sh),
# or from COD2_D3D9METAL_DIR when that holds both libraries.
option(COD2_MAC_D3D9 "Client: render through libd3d9metal instead of OpenGL" OFF)
if(COD2_MAC_D3D9)
  if(NOT COD2_D3D9METAL_DIR)
    message(FATAL_ERROR "COD2_MAC_D3D9 needs COD2_D3D9METAL_DIR")
  endif()
  set(COD2_D3D9_VKD3D_DIR "${COD2_D3D9METAL_DIR}")
  if(COD2_VKD3D_PREFIX)
    set(COD2_D3D9_VKD3D_DIR "${COD2_VKD3D_PREFIX}")
  endif()
  target_sources(cod2_macos PRIVATE src/platform/mac_d3d9.c src/platform/mac_d3d9_view.m src/PC/gfx_d3d/rb_fxlayer.c src/PC/gfx_d3d/rb_scenetarget.c)
  set_property(SOURCE src/platform/mac_d3d9_view.m APPEND PROPERTY COMPILE_OPTIONS -fobjc-arc)
  target_compile_definitions(cod2_macos PRIVATE COD2_WIN32_D3D9=1 COD2_MAC_D3D9=1)
  set_property(SOURCE src/platform/mac_d3d9.c APPEND PROPERTY INCLUDE_DIRECTORIES
    "${COD2_D3D9METAL_DIR}/include" "${COD2_D3D9_VKD3D_DIR}/include")
  target_link_libraries(cod2_macos PRIVATE "${COD2_D3D9METAL_DIR}/lib/libd3d9metal.dylib"
    "${COD2_D3D9_VKD3D_DIR}/lib/libvkd3d-shader.1.dylib" "-framework QuartzCore" "-framework Metal")
  set_target_properties(cod2_macos PROPERTIES BUILD_RPATH "${COD2_D3D9METAL_DIR}/lib;${COD2_D3D9_VKD3D_DIR}/lib")
  # The backend paces itself with Apple's OpenGL fences. There is no OpenGL context on
  # this path, so they become always-finished stand-ins.
  set_property(SOURCE src/PC/gfx_d3d/rb_backend.c APPEND PROPERTY COMPILE_DEFINITIONS
    "glGenFencesAPPLE=MacD3D9_GenFences;glSetFenceAPPLE=MacD3D9_SetFence;glTestFenceAPPLE=MacD3D9_TestFence;glDeleteFencesAPPLE=MacD3D9_DeleteFences")
endif()
# export-end
# export-begin: app
# The app layer of the client is built with and without CoD2x: launch links from
# the launcher, the freeze watcher, crash reports in the game's home and the
# first-launch setup.
find_library(COD2_APPKIT_FRAMEWORK AppKit REQUIRED)
set_source_files_properties(src/PC/qcommon/cod2x_url.c PROPERTIES HEADER_FILE_ONLY FALSE)
set_property(SOURCE src/PC/qcommon/cod2x_url.c APPEND PROPERTY COMPILE_DEFINITIONS COD2_MAC_APP_URL=1)
target_sources(cod2_macos PRIVATE src/platform/cod2x_native.c
  src/platform/cod2x_native_macos.m src/platform/cod2x_native_shaders.m)
set_property(SOURCE src/platform/cod2x_native_macos.m src/platform/cod2x_native_shaders.m
  APPEND PROPERTY COMPILE_OPTIONS -fobjc-arc)
target_link_libraries(cod2_macos PRIVATE ${COD2_APPKIT_FRAMEWORK})
# export-else
#| # export-begin: codx
#| # CoD2x client platform layer: the freeze watcher and cod2x:// links.
#| if(COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
#|   find_library(COD2_APPKIT_FRAMEWORK AppKit REQUIRED)
#|   target_sources(cod2_macos PRIVATE src/platform/cod2x_native.c src/platform/cod2x_native_macos.m)
#|   set_property(SOURCE src/platform/cod2x_native_macos.m APPEND PROPERTY COMPILE_OPTIONS -fobjc-arc)
#|   target_link_libraries(cod2_macos PRIVATE ${COD2_APPKIT_FRAMEWORK})
#| endif()
#| # export-end
# export-end
# export-begin: codx
if(COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
  # export-begin: app
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  # export-end
  target_sources(cod2_macos PRIVATE src/platform/cod2x_native_mouse.c src/platform/cod2x_film_gl.c src/platform/cod2x_xray_gl.c)
  # export-begin: app
  # The shader generator builds the OpenGL shader cache from the game's HLSL at
  # setup time. It is a separate program so that libvkd3d-shader (LGPL) stays a
  # replaceable library and a compiler fault cannot take the game down.
  set(COD2_VKD3D_PREFIX "" CACHE PATH "libvkd3d-shader install prefix from scripts/build-vkd3d.sh")
  if(COD2_VKD3D_PREFIX)
    add_executable(cod2_shadergen tools/shadergen/shadergen.c tools/shadergen/sm2arb.c
      tools/shadergen/glclip.c tools/shadergen/sha256.c)
    set_target_properties(cod2_shadergen PROPERTIES OUTPUT_NAME cod2-shadergen C_STANDARD 11
      BUILD_RPATH "${COD2_VKD3D_PREFIX}/lib")
    target_compile_options(cod2_shadergen PRIVATE -Wall -Wextra -Wshadow)
    target_include_directories(cod2_shadergen PRIVATE "${COD2_VKD3D_PREFIX}/include")
    target_link_libraries(cod2_shadergen PRIVATE "${COD2_VKD3D_PREFIX}/lib/libvkd3d-shader.1.dylib" ZLIB::ZLIB)
    set(COD2_MACOS_APP_SHADERGEN_ARGS --shadergen "$<TARGET_FILE:cod2_shadergen>" --vkd3d "${COD2_VKD3D_PREFIX}")
    set(COD2_MACOS_APP_SHADERGEN_DEPENDS cod2_shadergen)
  endif()
  set(COD2_MACOS_APP "${CMAKE_BINARY_DIR}/CoD2 Unbound.app" CACHE PATH "Native app output path")
  file(GLOB COD2_LAUNCHER_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/launcher/*")
  add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/launcher/CoD2Launcher"
    COMMAND "${CMAKE_SOURCE_DIR}/scripts/build-launcher.sh" "${CMAKE_BINARY_DIR}/launcher"
    DEPENDS ${COD2_LAUNCHER_SOURCES} "${CMAKE_SOURCE_DIR}/scripts/build-launcher.sh"
      "${CMAKE_SOURCE_DIR}/tools/build-version.py" "${CMAKE_SOURCE_DIR}/RELEASE_VERSION"
      "${CMAKE_SOURCE_DIR}/src/platform/cod2x_native_setup.h"
      "${CMAKE_SOURCE_DIR}/src/platform/cod2x_native_shaders.m"
      "${CMAKE_SOURCE_DIR}/src/PC/qcommon/cod2x_url.c"
    COMMENT "Build Swift 6 native launcher (macOS 26)"
    VERBATIM)
  add_custom_target(cod2_launcher DEPENDS "${CMAKE_BINARY_DIR}/launcher/CoD2Launcher")
  add_custom_target(cod2_macos_app
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/cod2x/make_macos_app.py"
      "$<TARGET_FILE:cod2_macos>" "${COD2_MACOS_APP}" --replace --launcher "${CMAKE_BINARY_DIR}/launcher/CoD2Launcher" --version "${COD2_RELEASE_VERSION}" ${COD2_MACOS_APP_FRAMEWORK_ARGS} ${COD2_MACOS_APP_SHADERGEN_ARGS}
    DEPENDS cod2_macos cod2_launcher ${COD2_MACOS_APP_SHADERGEN_DEPENDS}
    COMMENT "Build and ad-hoc sign CoD2 Unbound.app"
    VERBATIM)
  # export-end
endif()
# export-end
target_compile_definitions(cod2_macos_ded PRIVATE DEDICATED)
# export-begin: codx
if(COD2_X64 AND COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
  # CoD2x's update check, zPAM downloads and script HTTP (src/PC/qcommon/cod2x_http.c).
  target_link_libraries(cod2_macos_ded PRIVATE ${COD2_CURL_LIBRARY})
endif()
# export-end
target_sources(cod2_macos_ded PRIVATE src/platform/macos_server.c)
target_link_options(cod2_macos_ded PRIVATE -Wl,-dead_strip)
set_source_files_properties(src/PC/qcommon/crash_handler.c PROPERTIES
  COMPILE_DEFINITIONS "COD2_GIT_HASH=\"${COD2_GIT_HASH}\"")

# export-begin: codx
# The CoD2x units link as one run, so a fault can be placed in or out of them.
include(${CMAKE_SOURCE_DIR}/cmake/cod2x-layer.cmake)
cod2x_layer_order(cod2_macos)
cod2x_layer_order(cod2_macos_ded)
# export-end
