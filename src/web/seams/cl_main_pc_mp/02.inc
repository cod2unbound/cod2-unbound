/* Included by src/PC/client_mp/cl_main_pc_mp.c in the browser build (COD2_HOSTED). */
    cls.waitglobalserverresponse = 1;
    cls.pingUpdateSource = 1;
    MAIN_THREAD_EM_ASM({
        Module['gameTransport'].refreshServers(Module._cod2_web_directory_ready);
    });
    return;
