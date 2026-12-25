/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
    /* The game's table is from 2005. A card it doesn't know, and that is most of today's, gets glow, heat
     * distortion, soft smoke and shadows off. A browser that runs the game can draw them, so every card starts with
     * the table's best picture here, as the desktop's first start does. What the player imports or sets for the
     * start is read after this and stays in charge. */
    {
        static const char *const picture[][2] = {
            {"r_glow", "1"}, {"r_distortion", "1"}, {"r_rendererPreference", "none"}, {"r_zfeather", "1"},
            {"sc_enable", "1"}, {"r_dlightLimit", "4"}, {"fx_sort", "1"}, {"r_depthPrepassModels", "0"},
        };
        for (i = 0; i < (int)(sizeof(picture) / sizeof(*picture)); i++)
            Com_SetConfigureDvars(1, picture[i][0], picture[i][1]);
    }
