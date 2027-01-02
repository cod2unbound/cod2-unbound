# The test page has its own output. It does not enter the launcher bundle.
get_target_property(options campaign_client LINK_OPTIONS)
list(REMOVE_ITEM options --shell-file "${COD2_SRC_DIR}/web/shell.html"
  -sSTACK_SIZE=5242880 -sEXPORTED_RUNTIME_METHODS=callMain,FS,ccall -sPTHREAD_POOL_SIZE=3 -flto)
set_property(TARGET campaign_client PROPERTY LINK_OPTIONS "${options}")
get_target_property(flags campaign_client COMPILE_OPTIONS)
list(REMOVE_ITEM flags -flto)
set_property(TARGET campaign_client PROPERTY COMPILE_OPTIONS "${flags}")
target_compile_options(campaign_client PRIVATE -ffp-contract=off -O2)
target_compile_definitions(campaign_client PRIVATE SP_BROWSER_WINDOW=1 COD2_NAME_SHADERS=1)
target_link_libraries(campaign_client PRIVATE campaign_window_vm)
target_link_options(campaign_client PRIVATE -sSTACK_SIZE=16777216 -sDEFAULT_PTHREAD_STACK_SIZE=16777216
  -sPTHREAD_POOL_SIZE=4 -sEXPORTED_RUNTIME_METHODS=callMain,FS,ccall,ENV,HEAPU8
  -sINVOKE_RUN=0 -sENVIRONMENT=web,worker -O2 -g2)
set_target_properties(campaign_client PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/private")
target_sources(campaign_client PRIVATE "${dir}/browser/thread.c" "${dir}/progress.c")
set_property(SOURCE "${dir}/scene.c" "${dir}/briefing.c" APPEND PROPERTY COMPILE_DEFINITIONS
  SpMissionStart=SpThreadStart SpMissionTick=SpThreadTick SpMissionFinish=SpThreadFinish)
set_property(SOURCE "${dir}/rig.c" "${dir}/arms.c" APPEND PROPERTY COMPILE_DEFINITIONS
  CL_RegisterModel=SpThreadModel)
target_sources(campaign_client PRIVATE "${dir}/browser/control.c" "${dir}/browser/present.c")
target_link_options(campaign_client PRIVATE -Wl,--wrap=SDL_GL_SwapWindowDirect
  "SHELL:--post-js '${dir}/browser/present.js'")
set_property(TARGET campaign_client APPEND PROPERTY LINK_DEPENDS "${dir}/browser/present.js")
foreach(asset window.html window.js client.html client.js)
  configure_file("${dir}/browser/${asset}" "${CMAKE_BINARY_DIR}/private/${asset}" COPYONLY)
endforeach()
