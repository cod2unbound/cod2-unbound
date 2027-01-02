# Opt into a separate native executable without adding any sources, options
# or dependencies to the regular client and server targets.
if(NOT COD2_CAMPAIGN OR NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  return()
endif()
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_BINARY_DIR}/campaign" EXCLUDE_FROM_ALL)
function(campaign_native_client)
  if(EMSCRIPTEN AND COD2_CAMPAIGN_BROWSER AND COD2_WEB_DIRECT_FILES AND NOT COD2_FEATURE_CFLAGS MATCHES "COD2_CODX=1")
    set(client cod2)
  elseif(COD2_FEATURE_CFLAGS MATCHES "COD2_CODX=1" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The campaign window needs a plain 64-bit configuration")
  elseif(TARGET cod2_macos)
    set(client cod2_macos)
  elseif(TARGET cod2_linux)
    set(client cod2_linux)
  elseif(TARGET cod2_win32 AND COD2_WIN32_D3D9)
    set(client cod2_win32)
  else()
    message(FATAL_ERROR "Enable the native client (Direct3D 9 on Windows and Linux)")
  endif()
  set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
  get_target_property(sources ${client} SOURCES)
  # The presentation check clocks the native mixer itself. Do not start
  # a hardware output callback alongside it, even on non-SDL hosts.
  list(FILTER sources EXCLUDE REGEX "/platform/macos_audio[.]c$")
  list(APPEND sources "${dir}/briefing_audio.c")
  list(FILTER sources EXCLUDE REGEX "/PC/win32/snd_driver[.]c$")
  list(APPEND sources "${dir}/briefing_driver.c")
  list(FILTER sources EXCLUDE REGEX "/PC/snd[.]c$")
  list(APPEND sources "${dir}/sound_clock.c")
  # Count elapsed time, not the driver's submitted buffers. The latter
  # include queued sound and stop advancing during a silent film tail.
  list(FILTER sources EXCLUDE REGEX "/PC/win32/cinematics[.]c$")
  set(film "${CMAKE_BINARY_DIR}/campaign_film.c")
  file(GENERATE OUTPUT "${film}" CONTENT
    "#define SND_RawSamplesTime SpFilmMilliseconds\n#define SND_EndRawSamples SpFilmStop\n#include \"PC/win32/cinematics.c\"\n")
  list(APPEND sources "${film}")
  list(FILTER sources EXCLUDE REGEX "/(unix/linux_common|PC/qcommon/common|PC/bgame/bg_(pmove|jump|mantle|weapons))\\.c$")
  if(MINGW)
    list(FILTER sources EXCLUDE REGEX "/(PC/qcommon/cm_mesh|win32/win_key)[.]c$")
    list(APPEND sources "${dir}/campaign_mesh.c")
  endif()
  # Isolate callbacks for weapon and player animation services without
  # setting any file properties on the multiplayer sources.
  foreach(unit pmove jump mantle weapons)
    set(file "${CMAKE_BINARY_DIR}/campaign_${unit}.c")
    file(GENERATE OUTPUT "${file}" CONTENT
      "#include \"unarmed.h\"\n#include \"PC/bgame/bg_${unit}.c\"\n")
    list(APPEND sources "${file}")
  endforeach()
  add_executable(campaign_client EXCLUDE_FROM_ALL ${sources}
    "${dir}/drive.c" "${dir}/drive_view.c" "${dir}/drive_events.c"
    "${dir}/entry.c" "${dir}/client.c" "${dir}/scene.c" "${dir}/picture.c" "${dir}/host.c"
    "${dir}/player.c" "${dir}/world.c" "${dir}/collision.c" "${dir}/unarmed.c"
    "${dir}/rig.c" "${dir}/arms.c" "${dir}/overlay.c" "${dir}/window_menu.c" "${dir}/window_controls.c" "${dir}/briefing.c" "${dir}/inventory.c" "${dir}/nav_collision.c" "${dir}/nav.c" "${dir}/nav_route.c")
  target_sources(campaign_client PRIVATE "${dir}/calls_vehicle.c" "${dir}/vehicle_collision.c" "${dir}/vehicle_view.c" "${dir}/calls_mix.c" "${dir}/calls_streak.c" "${dir}/vehicle_terrain.c")
  set_property(SOURCE "${dir}/host.c" APPEND PROPERTY COMPILE_OPTIONS -std=gnu11)
  target_sources(campaign_client PRIVATE "${dir}/save.c" "${dir}/save_fields.c" "${dir}/save_world.c"
    "${dir}/save_input.c" "${dir}/save_native.c")
  if(NOT EMSCRIPTEN)
    add_dependencies(campaign_client cod2_datagen campaign_controller campaign_menu campaign_progress)
    # export-begin: app
    set(assets "${CMAKE_SOURCE_DIR}/dotnet/CoD2Unbound.Windows/Assets")
    set(mark "${assets}/mark-48.png")
    if(APPLE)
      set(mark "${assets}/mark-372.png")
    endif()
    set(icon "${CMAKE_BINARY_DIR}/campaign_icon.h")
    add_custom_command(OUTPUT "${icon}"
      COMMAND "${Python3_EXECUTABLE}" -B "${dir}/window_icon.py" "${mark}" "${icon}"
      DEPENDS "${dir}/window_icon.py" "${mark}" VERBATIM)
    target_sources(campaign_client PRIVATE "${icon}")
    set_property(SOURCE "${dir}/scene.c" APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_BINARY_DIR}")
    set_property(SOURCE "${dir}/scene.c" APPEND PROPERTY COMPILE_DEFINITIONS SP_WINDOW_ICON=1)
    if(MINGW)
      set(resource "${CMAKE_BINARY_DIR}/campaign_icon.rc")
      file(GENERATE OUTPUT "${resource}" CONTENT "1 ICON \"${assets}/mark.ico\"\n")
      set_property(SOURCE "${resource}" PROPERTY OBJECT_DEPENDS "${assets}/mark.ico")
      target_sources(campaign_client PRIVATE "${resource}")
    endif()
    # export-end
  endif()
  foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES
               LINK_OPTIONS LINK_LIBRARIES LINK_DIRECTORIES BUILD_RPATH)
    get_property(value TARGET ${client} PROPERTY ${prop})
    set_property(TARGET campaign_client PROPERTY ${prop} "${value}")
  endforeach()
  if(client STREQUAL "cod2_linux")
    # The native Linux target enables cancellation cleanup on these C
    # frames with a predicate specific to its own target name.
    set_property(SOURCE src/platform/macos_threads.c src/Mac/DirectX_9/COpenGLVAO.c
      APPEND PROPERTY COMPILE_OPTIONS "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,campaign_client>:-fexceptions>")
  endif()
  if(APPLE)
    # Test bundles link with CMAKE_BUILD_WITH_INSTALL_RPATH=ON so the
    # executable never searches the build machine for its VM or SDL.
    set_target_properties(campaign_client PROPERTIES INSTALL_RPATH
      "@executable_path/campaign;@executable_path/../../Helpers/CoD2 Game.app/Contents/Frameworks")
  endif()
  if(NOT APPLE)
    file(STRINGS "${CMAKE_SOURCE_DIR}/RELEASE_VERSION" version LIMIT_COUNT 1)
    set_property(SOURCE "${dir}/entry.c" APPEND PROPERTY COMPILE_DEFINITIONS COD2_RELEASE_VERSION="${version}")
  endif()
  if(MINGW)
    target_sources(campaign_client PRIVATE "${dir}/windows_io.c")
    target_link_options(campaign_client PRIVATE -municode -Wl,--stack,16777216)
    add_custom_command(TARGET campaign_client POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:campaign_vm>"
              "$<TARGET_FILE_DIR:campaign_client>" VERBATIM)
  endif()
  if(EMSCRIPTEN)
    include("${dir}/browser/client.cmake")
  else()
    target_sources(campaign_client PRIVATE "${dir}/window_sync.c")
    target_link_libraries(campaign_client PRIVATE campaign_vm z)
  endif()
  target_include_directories(campaign_client PRIVATE "${dir}")
  target_compile_definitions(campaign_client PRIVATE COD2_CAMPAIGN=1 CAMPAIGN_WINDOW=1)
endfunction()
cmake_language(DEFER CALL campaign_native_client)
