/* Included by src/PC/ui_mp/ui_main_mp.c in the browser build (COD2_HOSTED). */
    static int lastKeyMenu;
    menuDef_t *focused = Menu_GetFocused(&uiInfo->uiDC);
    int keyMenu = focused && focused->window.name && !I_stricmp(focused->window.name, "cdkey_menu");
    if (lastKeyMenu != keyMenu) {
        lastKeyMenu = keyMenu;
        Web_PlayerKeyMenu(keyMenu);
    }
