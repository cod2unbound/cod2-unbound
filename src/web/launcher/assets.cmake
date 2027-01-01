# Local launcher, artwork and fonts. The game itself remains a separate page.
# The launcher's screens are built ahead of time into dist/ (see README.md), so this step needs no Node.
set(WEB_EDITION "Original 1.3")
if(COD2_FEATURE_CFLAGS MATCHES "(^| )-DCOD2_CODX=1( |$)")
  set(WEB_EDITION "CoD2x")
endif()
set(WEB_STORAGE "cache")
if(COD2_WEB_WORKERFS)
  set(WEB_STORAGE "direct")
endif()
# The browser version has a number of its own. RELEASE_VERSION at the top belongs to the desktop launchers.
set(WEB_VERSION_FILE "${CMAKE_CURRENT_LIST_DIR}/../RELEASE_VERSION")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WEB_VERSION_FILE}")
file(STRINGS "${WEB_VERSION_FILE}" WEB_VERSION LIMIT_COUNT 1)
if(NOT WEB_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "src/web/RELEASE_VERSION must be N.N.N")
endif()
# Where crash reports and usage data go, from the environment of the build as for the desktop launchers. Without
# them the page has nowhere to send to, so it asks nothing and sends nothing. The values are never shown.
set(WEB_CRASH_REPORTS "$ENV{COD2_SENTRY_DSN}")
set(WEB_USAGE_KEY "$ENV{COD2_POSTHOG_KEY}")
# A stand-in on this computer for tests.
set(WEB_USAGE_ADDRESS "$ENV{COD2_USAGE_URL}")
if(WEB_CRASH_REPORTS AND NOT WEB_CRASH_REPORTS MATCHES "^https?://[A-Za-z0-9]+@[A-Za-z0-9.:-]+(/[A-Za-z0-9_-]+)*/[0-9]+$")
  message(FATAL_ERROR "COD2_SENTRY_DSN is not a project address.")
endif()
if(WEB_USAGE_KEY AND NOT WEB_USAGE_KEY MATCHES "^phc_[A-Za-z0-9_-]+$")
  message(FATAL_ERROR "COD2_POSTHOG_KEY is not a public project key.")
endif()
if(WEB_USAGE_ADDRESS AND NOT WEB_USAGE_ADDRESS MATCHES "^http://127\\.0\\.0\\.1:[0-9]+/?$")
  message(FATAL_ERROR "COD2_USAGE_URL is only for a stand-in on 127.0.0.1.")
endif()
set(launcher_dist "${CMAKE_CURRENT_LIST_DIR}/dist")
if(COD2_CODX_147)
  string(APPEND launcher_dist "147")
  if(NOT EXISTS "${launcher_dist}/index.html")
    message(FATAL_ERROR "Build the preview launcher in src/web/launcher with COD2_CODX_147=1 node scripts/build.mjs")
  endif()
  configure_file("${launcher_dist}/game_start.js" "${CMAKE_BINARY_DIR}/game_start.js" COPYONLY)
endif()
# How the page is split into files is the packager's own business, so whatever it made is taken.
file(GLOB launcher_files CONFIGURE_DEPENDS RELATIVE "${launcher_dist}" "${launcher_dist}/home*")
foreach(asset ${launcher_files})
  configure_file("${launcher_dist}/${asset}" "${CMAKE_BINARY_DIR}/${asset}" COPYONLY)
endforeach()
configure_file(src/web/launcher_servers.js "${CMAKE_BINARY_DIR}/launcher_servers.js" COPYONLY)
foreach(asset mark.svg wordmark.svg wordmark-ink.svg)
  configure_file("docs/brand/${asset}" "${CMAKE_BINARY_DIR}/${asset}" COPYONLY)
endforeach()
# The lists behind Configs, read when that page opens.
if(COD2_CODX_147)
  configure_file(launcher/Resources/ConfigCatalog147.json "${CMAKE_BINARY_DIR}/ConfigCatalog.json" COPYONLY)
else()
  configure_file(launcher/Resources/ConfigCatalog.json "${CMAKE_BINARY_DIR}/ConfigCatalog.json" COPYONLY)
endif()
foreach(asset ConfigRulesets.json ConfigOptimizer.json)
  configure_file("launcher/Resources/${asset}" "${CMAKE_BINARY_DIR}/${asset}" COPYONLY)
endforeach()
foreach(asset BigShouldersStencilDisplay.ttf OFL-BigShouldersStencilDisplay.txt
              CourierPrime-Regular.ttf CourierPrime-Bold.ttf OFL-CourierPrime.txt)
  configure_file("launcher/Resources/Fonts/${asset}" "${CMAKE_BINARY_DIR}/${asset}" COPYONLY)
endforeach()

# Identify the common launcher independently of the two game binaries.
file(SHA256 "${launcher_dist}/index.html" launcher_hashes)
foreach(asset ${launcher_files} ConfigCatalog.json ConfigRulesets.json ConfigOptimizer.json
              launcher_servers.js game_launch.js game_config.js game_transport.js
              hosted_assets.js cod2_fs.js player_key.js)
  file(SHA256 "${CMAKE_BINARY_DIR}/${asset}" asset_hash)
  string(APPEND launcher_hashes "${asset_hash}")
endforeach()
# The two programs of the Library are made by the build itself, so what they are made from stands for them.
foreach(source cmake/demofacts.cmake tools/demofacts/demofacts.c tools/demofacts/confined.c tools/demofacts/engine_parts.c
               cmake/mapplan.cmake tools/mapplan/mapplan.c tools/mapplan/map_plan.c tools/mapplan/archive.c
               src/PC/qcommon/demo_facts.c src/PC/qcommon/demo_facts.h src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c)
  file(SHA256 "${CMAKE_SOURCE_DIR}/${source}" source_hash)
  string(APPEND launcher_hashes "${source_hash}")
endforeach()
string(SHA256 WEB_LAUNCHER_REVISION "${launcher_hashes}${WEB_STORAGE}${WEB_VERSION}${WEB_CRASH_REPORTS}${WEB_USAGE_KEY}${WEB_USAGE_ADDRESS}")
file(WRITE "${CMAKE_BINARY_DIR}/launcher-revision.txt" "${WEB_LAUNCHER_REVISION}\n")
configure_file("${launcher_dist}/index.html" "${CMAKE_BINARY_DIR}/index.html" @ONLY)
