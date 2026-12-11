/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    Netchan_Init(EM_ASM_INT({ return crypto.getRandomValues(new Uint16Array(1))[0]; }));
