/* Included by src/unix/linux_common.c in the browser build (COD2_HOSTED). */
    (void)activate;
    if (url && *url)
        EM_ASM({ Module['openGameURL'](UTF8ToString($0)); }, url);
