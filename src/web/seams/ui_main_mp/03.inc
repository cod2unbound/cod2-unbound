/* Included by src/PC/ui_mp/ui_main_mp.c in the browser build (COD2_HOSTED). */
static int UI_PlayerProfilesQsortCompare(const void *arg1, const void *arg2)
{
    int idx1 = *(const int *)arg1;
    int idx2 = *(const int *)arg2;
    int result;

    if (idx1 == idx2)
        return 0;

    result = I_stricmp(
        uiInfo->playerProfileName[idx1],
        uiInfo->playerProfileName[idx2]);

    if (uiInfo->playerProfileStatus.sortDir == 0)
        result = -result;

    return result;
}

static void UI_SelectCurrentMap(void)
{
    byte cstate[0x844];
    char szMap[0x40];
    int numMaps;
    int i;
    int visibleIndex;

    GetClientState((uiClientState_t *)cstate);
    if (*(int *)cstate != 8)
        return;

    {
        const char *serverInfo = CL_GetConfigString(0);
        if (!serverInfo[0])
            return;
        I_strncpyz(szMap, Info_ValueForKey(serverInfo, "mapname"), sizeof(szMap));
    }

    numMaps = sharedUiInfo.mapCount;
    if (numMaps <= 0)
        return;

    visibleIndex = 0;
    for (i = 0; i < numMaps; i++) {
        byte *entry = (byte *)&sharedUiInfo + i * 0xa4;

        if (!*(int *)(entry + 0x13f4))
            continue;

        if (I_stricmp(szMap, *(const char **)(entry + 0x1354)) == 0) {
            Menu_SetFeederSelection(&uiInfo->uiDC, 0, 4, visibleIndex, "createserver_maps");
            return;
        }

        visibleIndex++;
    }
}

static void UI_VerifyLanguage(void)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    UI_CheckTextLanguage();
#else
    int oldLanguage = Dvar_GetInt("loc_language");
    int newLanguage = Dvar_GetInt("ui_language");
    int verified = SEH_VerifyLanguageSelection(newLanguage);

    if (verified != newLanguage)
        Dvar_SetIntByName("ui_language", verified);

    Dvar_SetBoolByName("ui_languagechanged", oldLanguage != newLanguage);
#endif
}

static void UI_AddServerToFavoritesList(const char *name, const char *address)
{
    const char *message;
    const char *dvarMessage;
    int addResult;

    if (!name[0]) {
        message = UI_SafeTranslateString("EXE_FAVORITENAMEEMPTY");
        Com_Printf("%s\n", message);
        Dvar_SetStringByName("ui_favorite_message", "@EXE_FAVORITENAMEEMPTY");
        return;
    }

    if (!address[0]) {
        message = UI_SafeTranslateString("EXE_FAVORITEADDRESSEMPTY");
        Com_Printf("%s\n", message);
        Dvar_SetStringByName("ui_favorite_message", "@EXE_FAVORITEADDRESSEMPTY");
        return;
    }

    addResult = LAN_AddServer(2, name, address);
    if (addResult == 0) {
        message = UI_SafeTranslateString("EXE_FAVORITEINLIST");
        dvarMessage = "@EXE_FAVORITEINLIST";
    } else if (addResult == -1) {
        message = UI_SafeTranslateString("EXE_FAVORITELISTFULL");
        dvarMessage = "@EXE_FAVORITELISTFULL";
    } else if (addResult == -2) {
        message = UI_SafeTranslateString("EXE_BADSERVERADDRESS");
        dvarMessage = "@EXE_BADSERVERADDRESS";
    } else {
        message = UI_SafeTranslateString("EXE_FAVORITEADDED");
        dvarMessage = "@EXE_FAVORITEADDED";
    }

    Com_Printf("%s\n", message);
    Dvar_SetStringByName("ui_favorite_message", dvarMessage);
}

static Bool UI_GetOpenOrCloseMenuOnDvarArgs(const char **args, const char *cmd,
                                            char *dvarName, char *testValue, char *menuName)
{
    if (!String_Parse(args, dvarName, 0x400)) {
        Com_Printf("%s: invalid dvar name.\n", cmd);
        return 0;
    }

    if (!String_Parse(args, testValue, 0x400)) {
        Com_Printf("%s: invalid test value.\n", cmd);
        return 0;
    }

    if (!String_Parse(args, menuName, 0x400)) {
        Com_Printf("%s: invalid menu name.\n", cmd);
        return 0;
    }

    return 1;
}

static void UI_UpdateServerCount(void)
{
    int serverCount = LAN_GetServerCount((ui_netSource)->current.integer);
    if (serverCount != sharedUiInfo.serverStatus.serverCount) {
        sharedUiInfo.serverStatus.serverCount = serverCount;
        if (sharedUiInfo.serverStatus.numDisplayServers != 0) {
            sharedUiInfo.serverStatus.currentServer = -1;
            UI_BuildServerDisplayList(1);
        }
    }
}

void UI_FeederSelection(float feederID, int index)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (feederID == 50.0f) {
        UI_Cod2xRecordingSelect(index);
        return;
    }
    if (feederID == 51.0f) {
        UI_Cod2xBindSelect(index);
        return;
    }
    if (feederID == 52.0f) {
        UI_Cod2xProfileSelect(index);
        return;
    }
#endif
    if (feederID == 4.0f) {
        int mapVal = (ui_currentNetMap)->current.integer;
        int numMaps = sharedUiInfo.mapCount;
        int visCount, actual, i;

        if (mapVal >= 0 && mapVal < numMaps) {
            int cinHandle = sharedUiInfo.mapList[mapVal].cinematic;
            if (cinHandle >= 0) {
                CIN_StopCinematic(cinHandle);
                sharedUiInfo.mapList[mapVal].cinematic = -1;
            }
        }

        visCount = 0;
        actual = 0;
        for (i = 0; i < numMaps; i++) {
            if (sharedUiInfo.mapList[i].active != 0) {
                if (visCount == index) {
                    actual = i;
                    goto map_found;
                }
                visCount++;
            }
        }
        actual = 0;
    map_found:
        Dvar_SetInt(ui_currentMap, actual);
        Dvar_SetInt(ui_currentNetMap, actual);

    } else if (feederID == 2.0f) {
        char *name;
        char *p;

        serverStatus_t *status = &sharedUiInfo.serverStatus;
        if (index < 0 || index >= status->numDisplayServers)
            return;
        status->currentServer = index;
        if (ui_netSource->current.integer == 1 && LAN_GetServerPing(1, status->displayServers[index]) <= 0) {
            status->currentServerPreview = 0;
        } else {
            LAN_GetServerInfo(ui_netSource->current.integer, status->displayServers[index], info, 0x400);
            name = (char *)va("levelshots/%s", Info_ValueForKey(info, "mapname"));
            for (p = name; *p; p++)
                *p = ___tolower((int)(signed char)*p);
            status->currentServerPreview = CL_RegisterMaterialNoMip(name, 3);
        }
        if (sharedUiInfo.serverStatus.currentServerCinematic >= 0) {
            CIN_StopCinematic(sharedUiInfo.serverStatus.currentServerCinematic);
            sharedUiInfo.serverStatus.currentServerCinematic = -1;
        }

    } else if (feederID == 7.0f || feederID == 20.0f) {
        uiInfo->playerIndex = index;

    } else if (feederID == 9.0f) {
        sharedUiInfo.modIndex = index;

    } else if (feederID == 24.0f) {
        if (index >= 0 && index < uiInfo->playerProfileCount) {
            int sortedIdx = uiInfo->playerProfileStatus.displayProfile[index];
            const char *profileName = uiInfo->playerProfileName[sortedIdx];
            Dvar_SetString(ui_playerProfileSelected, profileName);
        }
    }
}

static void UI_GetGameTypesList(void)
{
    char szGameTypeList[0x1000];
    int iNumGameTypeScripts;
    int i;
    char *pszFileName;
    const char *pBuffParse;

    sharedUiInfo.numGameTypes = 0;
    sharedUiInfo.numJoinGameTypes = 0;

    *(const char **)((byte *)&sharedUiInfo + 4688) = String_Alloc("All");
    {
        int idx = sharedUiInfo.numJoinGameTypes;
        sharedUiInfo.joinGameTypes[idx].gameTypeName = "";
    }
    sharedUiInfo.numJoinGameTypes += 1;

    iNumGameTypeScripts = FS_GetFileList("maps/mp/gametypes", "gsc", 0, szGameTypeList, 0x1000);

    if (iNumGameTypeScripts > 0) {
        pszFileName = szGameTypeList;

        for (i = 0; i < iNumGameTypeScripts; i++) {
            int iLen = strlen(pszFileName);
            char *pszEnd;
            int numTypes;

            if (pszFileName[0] == '_') {
                pszFileName += iLen + 1;
                continue;
            }

            pszEnd = pszFileName + iLen;
            if (I_stricmp(pszEnd - 4, ".gsc") == 0) {
                pszFileName[iLen - 4] = '\0';
            }

            numTypes = sharedUiInfo.numGameTypes;
            if (numTypes == 32 || sharedUiInfo.numJoinGameTypes == 32) {
                Com_Printf("Too many game type scripts found! Only loading the first %i\n", 31);
                break;
            }

            sharedUiInfo.gameTypes[numTypes].gameType = String_Alloc(pszFileName);

            {
                int gt = sharedUiInfo.numGameTypes;
                const char *scriptName = sharedUiInfo.gameTypes[gt].gameType;
                int nameIdx = sharedUiInfo.numJoinGameTypes;
                sharedUiInfo.joinGameTypes[nameIdx].gameType = scriptName;
            }

            pBuffParse = GetMenuBuffer(va("maps/mp/gametypes/%s.txt", pszFileName));
            if (pBuffParse) {
                const char *parsed = Com_Parse(&pBuffParse);
                int gt2 = sharedUiInfo.numGameTypes;
                sharedUiInfo.gameTypes[gt2].gameTypeName = String_Alloc(parsed);
                {
                    const char *displayName = sharedUiInfo.gameTypes[sharedUiInfo.numGameTypes].gameTypeName;
                    int nameIdx2 = sharedUiInfo.numJoinGameTypes;
                    sharedUiInfo.joinGameTypes[nameIdx2].gameTypeName = displayName;
                }
            } else {
                int gt3 = sharedUiInfo.numGameTypes;
                *(const char **)((byte *)&sharedUiInfo + 4432 + gt3 * 8) = *(const char **)((byte *)&sharedUiInfo + 4428 + gt3 * 8);
                {
                    const char *displayName2 = sharedUiInfo.gameTypes[sharedUiInfo.numGameTypes].gameTypeName;
                    int nameIdx3 = sharedUiInfo.numJoinGameTypes;
                    sharedUiInfo.joinGameTypes[nameIdx3].gameTypeName = displayName2;
                }
            }

            sharedUiInfo.numGameTypes += 1;
            sharedUiInfo.numJoinGameTypes += 1;
            pszFileName = pszEnd + 1;
        }
    }

    if (sharedUiInfo.numGameTypes == 0) {
        Com_Error(0, "\x15No game type scripts found in maps/mp/gametypes folder");
    }

    /* Saved filters may come from an installation with more game types.
       Reset to All before either the server list or the label uses the index. */
    if ((unsigned int)ui_joinGameType->current.integer >= (unsigned int)sharedUiInfo.numJoinGameTypes)
        Dvar_SetInt(ui_joinGameType, 0);
}

void UI_Init(void)
{
    byte *legacyBase;
    int width, height;
    MenuList *menuList;
    int netGameTypeIdx;
    float mPitch;

    *(int *)uiInfo = 0;
    g_ingameMenusLoaded = 0;

    UI_LoadSoundAliases();

    Dvar_RegisterBool_mac("g_allowvote", 1, 0x1001);
    Dvar_RegisterBool_mac("cg_brass", 1, 0x1001);
    Dvar_RegisterBool_mac("cg_marks", 1, 0x1001);

    Dvar_RegisterString_mac("server1", "", 0x1001);
    Dvar_RegisterString_mac("server2", "", 0x1001);
    Dvar_RegisterString_mac("server3", "", 0x1001);
    Dvar_RegisterString_mac("server4", "", 0x1001);
    Dvar_RegisterString_mac("server5", "", 0x1001);
    Dvar_RegisterString_mac("server6", "", 0x1001);
    Dvar_RegisterString_mac("server7", "", 0x1001);
    Dvar_RegisterString_mac("server8", "", 0x1001);
    Dvar_RegisterString_mac("server9", "", 0x1001);
    Dvar_RegisterString_mac("server10", "", 0x1001);
    Dvar_RegisterString_mac("server11", "", 0x1001);
    Dvar_RegisterString_mac("server12", "", 0x1001);
    Dvar_RegisterString_mac("server13", "", 0x1001);
    Dvar_RegisterString_mac("server14", "", 0x1001);
    Dvar_RegisterString_mac("server15", "", 0x1001);
    Dvar_RegisterString_mac("server16", "", 0x1001);

    ui_netSource = Dvar_RegisterInt("ui_netSource", 0, 0, 2, 0x1001);
#if defined(COD2_CODX_147) && COD2_CODX_147
    UI_InitOptions147();
#else
    ui_smallFont = Dvar_RegisterFloat("ui_smallFont", 0.25f, 0.0f, 1.0f, 0x1001);
    ui_bigFont = Dvar_RegisterFloat("ui_bigFont", 0.4f, 0.0f, 1.0f, 0x1001);
    ui_extraBigFont = Dvar_RegisterFloat("ui_extraBigFont", 0.55f, 0.0f, 1.0f, 0x1001);
#endif
    ui_currentMap = Dvar_RegisterInt("ui_currentMap", 0, 0, 0x7fffffff, 0x1001);
    ui_gametype = Dvar_RegisterInt("ui_gametype", 3, 0, 0x7fffffff, 0x1001);
    ui_joinGameType = Dvar_RegisterInt("ui_joinGametype", 0, 0, 0x7fffffff, 0x1001);
    ui_netGameTypeName = Dvar_RegisterString_mac("ui_netGametypeName", "", 0x1001);
    ui_dedicated = Dvar_RegisterInt("ui_dedicated", 0, 0, 2, 0x1001);
    ui_currentNetMap = Dvar_RegisterInt("ui_currentNetMap", 0, 0, 0x7fffffff, 0x1001);
    ui_browserShowFull = Dvar_RegisterBool_mac("ui_browserShowFull", 1, 0x1001);
    ui_browserShowEmpty = Dvar_RegisterBool_mac("ui_browserShowEmpty", 1, 0x1001);
    ui_browserShowPassword = Dvar_RegisterBool_mac("ui_browserShowPassword", 1, 0x1001);
    ui_browserShowNoPassword = Dvar_RegisterBool_mac("ui_browserShowNoPassword", 1, 0x1001);
    ui_browserShowPure = Dvar_RegisterBool_mac("ui_browserShowPure", 1, 0x1001);
    ui_browserShowDedicated = Dvar_RegisterBool_mac("ui_browserShowDedicated", 0, 0x1001);
#    if COD2_IS_PATCH_13
    ui_browserShowPunkBuster = Dvar_RegisterInt("ui_browserShowPunkBuster", -1, (int)0x80000000, 0x7fffffff, 0x1001);
#    endif
    ui_browserMod = Dvar_RegisterInt("ui_browserMod", -1, -1, 0x7fffffff, 0x1001);
    ui_browserFriendlyfire = Dvar_RegisterInt("ui_browserFriendlyfire", -1, (int)0x80000000, 0x7fffffff, 0x1001);
    ui_browserKillcam = Dvar_RegisterInt("ui_browserKillcam", -1, (int)0x80000000, 0x7fffffff, 0x1001);
    ui_serverStatusTimeOut = Dvar_RegisterInt("ui_serverStatusTimeOut", 7000, 0, 0x7fffffff, 0x1001);
    ui_playerProfileCount = Dvar_RegisterInt("ui_playerProfileCount", 0, (int)0x80000000, 0x7fffffff, 0x1040);
    ui_playerProfileSelected = Dvar_RegisterString_mac("ui_playerProfileSelected", "", 0x1040);
    ui_playerProfileNameNew = Dvar_RegisterString_mac("ui_playerProfileNameNew", "", 0x1000);

    legacyBase = (byte *)imp_legacyHacksArray;
    (*(byte *)&((LegacyHacks *)legacyBase)->ui_newScriptMenu[0]) = 0;
    ((LegacyHacks *)legacyBase)->ui_newScriptMenuIndex = -1;
    (*(byte *)&((LegacyHacks *)legacyBase)->ui_scriptMenu[0]) = 0;
    ((LegacyHacks *)legacyBase)->ui_scriptMenuIndex = -1;
    ((LegacyHacks *)legacyBase)->ui_scriptMenuAllowResponse = 1;
    (*(byte *)&((LegacyHacks *)legacyBase)->ui_waitingScriptMenu[0]) = 0;
    ((LegacyHacks *)legacyBase)->ui_waitingScriptMenuIndex = -1;
    ((LegacyHacks *)legacyBase)->ui_waitingScriptMenuNoMouse = 0;

    String_Init();
    Menu_Setup(&uiInfo->uiDC);

    CL_GetScreenDimensions(&uiInfo->uiDC.screenWidth, &uiInfo->uiDC.screenHeight, (int *)&uiInfo->uiDC.screenAspect);

    width = uiInfo->uiDC.screenWidth;
    height = uiInfo->uiDC.screenHeight;

    if (width * 480 > height * 640) {
        *(float *)uiInfo = ((float)width + (float)height * -1.3333333730697632f) * 0.5f;
    } else {
        *(int *)uiInfo = 0;
    }

    Sys_Milliseconds();
    UI_GetGameTypesList();

    ui_netGameType = Dvar_RegisterInt("ui_netGametype", 0, 0, sharedUiInfo.numGameTypes - 1, 0x1001);
    /* A mod can change the list on reload. Re-registering the setting
     * alone keeps the old limit, so update it before restoring the choice. */
    if (sharedUiInfo.numGameTypes > 0) {
        dvar_t *netGameType = (dvar_t *)ui_netGameType;
        netGameType->domain.integer.max = sharedUiInfo.numGameTypes - 1;
        if (netGameType->current.integer > netGameType->domain.integer.max)
            Dvar_SetInt(ui_netGameType, netGameType->domain.integer.max);
    }

    UI_LoadArenas();

    menuList = UI_LoadMenus("ui_mp/menus.txt", 3);
    UI_AddMenuList(&uiInfo->uiDC, menuList);

    if (g_mapname[0] != '\0') {
        UI_MapLoadInfo(va("maps/mp/%s.csv", g_mapname));
    }

    UI_AssetCache();
    Menus_CloseAll(&uiInfo->uiDC);

    sharedUiInfo.serverHardwareIconList[0] = CL_RegisterMaterialNoMip("server_hardware_unknown", 3);
    sharedUiInfo.serverHardwareIconList[1] = CL_RegisterMaterialNoMip("server_hardware_linux_dedicated", 3);
    sharedUiInfo.serverHardwareIconList[2] = CL_RegisterMaterialNoMip("server_hardware_win_dedicated", 3);
    sharedUiInfo.serverHardwareIconList[3] = CL_RegisterMaterialNoMip("server_hardware_mac_dedicated", 3);
    sharedUiInfo.serverHardwareIconList[5] = CL_RegisterMaterialNoMip("server_hardware_win_listen", 3);
    sharedUiInfo.serverHardwareIconList[6] = CL_RegisterMaterialNoMip("server_hardware_mac_listen", 3);

    LAN_LoadCachedServers();

#if COD2_RECONCILED_UI && COD2_IS_PATCH_13
    if (sharedUiInfo.serverStatus.sortKey != 10) {
        sharedUiInfo.serverStatus.sortKey = 10;
#else
    if (sharedUiInfo.serverStatus.sortKey != 9) {
        sharedUiInfo.serverStatus.sortKey = 9;
#endif
        qsort(sharedUiInfo.serverStatus.displayServers, sharedUiInfo.serverStatus.numDisplayServers, 4, UI_ServersQsortCompare);
    }

    mPitch = Dvar_GetFloat("m_pitch");
    Dvar_SetBoolByName("ui_mousePitch", mPitch < 0.0f ? 1 : 0);

    sharedUiInfo.serverStatus.currentServerCinematic = -1;
    sharedUiInfo.previewMovie = -1;

    netGameTypeIdx = (ui_netGameType)->current.integer;
    Dvar_SetString(ui_netGameTypeName, sharedUiInfo.gameTypes[netGameTypeIdx].gameType);

    Dvar_RegisterBool_mac("ui_multiplayer", 1, 0x1040);
}

void UI_KeyEvent(int key, qboolean down)
{
    UI_KeyEvent_impl(key, down);
}

static void UI_BuildPlayerList(void)
{
    char cs[0x844];
    char name[0x20];
    int count;
    int n;

    GetClientState((uiClientState_t *)cs);
    count = atoi(Info_ValueForKey(CL_GetConfigString(0), "sv_maxclients"));
    memset(sharedUiInfo.playerClientNums, -1, 0x100);
    sharedUiInfo.playerCount = 0;

    for (n = 0; n < count; n++) {
        int playerCount;

        if (!GetClientname(n, name, 0x20))
            continue;

        playerCount = sharedUiInfo.playerCount;
        sharedUiInfo.playerClientNums[playerCount] = n;
        I_strncpyz(sharedUiInfo.playerNames[playerCount], name, 0x20);
        I_CleanStr(sharedUiInfo.playerNames[playerCount]);
        sharedUiInfo.playerCount = playerCount + 1;
    }
}

static int UI_ServersQsortCompare(const void *arg1, const void *arg2)
{
    int s1 = *(const int *)arg1;
    int s2 = *(const int *)arg2;

    /* Keep unanswered Internet addresses at the end in either sort direction.
       A reply may have arrived since the last pass through the filters. */
    if (ui_netSource->current.integer == 1) {
        int pending1 = LAN_ServerIsDirty(1, s1);
        int pending2 = LAN_ServerIsDirty(1, s2);
        if (pending1 != pending2)
            return pending1 - pending2;
        if (pending1)
            return s1 - s2;
    }
    return LAN_CompareServers(
        (ui_netSource)->current.integer,
        sharedUiInfo.serverStatus.sortKey,
        sharedUiInfo.serverStatus.sortDir,
        s1, s2);
}

static void UI_RemoveDuplicateFromFavorites(int serverIndex)
{
    int numServers = sharedUiInfo.serverStatus.numDisplayServers;
    int *displayServers = sharedUiInfo.serverStatus.displayServers;
    int i, j;

    if (numServers <= 0)
        return;

    for (i = 0; i < numServers; i++) {
        if (displayServers[i] == serverIndex)
            break;
    }
    if (i >= numServers)
        return;

    numServers--;
    sharedUiInfo.serverStatus.numDisplayServers = numServers;

    for (j = i; j < numServers; j++)
        displayServers[j] = displayServers[j + 1];
}

static void UI_BuildServerDisplayList(qboolean force)
{
    char info_buf[0x400];
    int count, i, clients, ping;
    serverStatus_t *status = &sharedUiInfo.serverStatus;
    int selected = -1;
    qboolean wasPending = 0;
    int netSource;

    if (!force) {
        if (uiInfo->uiDC.realTime <= sharedUiInfo.serverStatus.nextDisplayRefresh)
            return;
    }

    if (force == 2 && COD2_IS_PATCH_13)
        force = 0;

    clients = 0;

    {
        const char *motdString = Dvar_GetString("cl_motdString");
        int motdLen;

        I_strncpyz(sharedUiInfo.serverStatus.motd, motdString, 0x400);
        motdLen = strlen(sharedUiInfo.serverStatus.motd);
        if (motdLen == 0) {
            const char *translated = UI_SafeTranslateString("EXE_COD_MULTIPLAYER");
            Com_sprintf(sharedUiInfo.serverStatus.motd, sizeof(sharedUiInfo.serverStatus.motd), "%s - " COD2_VERSION_SHORT, translated);
            motdLen = strlen(sharedUiInfo.serverStatus.motd);
        }
        if (motdLen != sharedUiInfo.serverStatus.motdLen) {
            sharedUiInfo.serverStatus.motdLen = motdLen;
            sharedUiInfo.serverStatus.motdWidth = -1;
        }
    }

    if (force) {
        numclean = 0;
        sharedUiInfo.serverStatus.numDisplayServers = 0;
        sharedUiInfo.serverStatus.numPlayersOnServers = 0;
        netSource = (ui_netSource)->current.integer;
        sharedUiInfo.serverStatus.serverCount = LAN_GetServerCount(netSource);

        if (sharedUiInfo.serverStatus.currentServer >= 0)
            Menu_SetFeederSelection(&uiInfo->uiDC, 0, 2, 0, 0);

        LAN_MarkServerDirty((ui_netSource)->current.integer, -1, 1);
    }

    netSource = (ui_netSource)->current.integer;
    count = LAN_GetServerCount(netSource);

    if (LAN_WaitServerResponse(netSource) || (netSource == 0 && count == 0)) {
        sharedUiInfo.serverStatus.numDisplayServers = 0;
        sharedUiInfo.serverStatus.numPlayersOnServers = 0;
        sharedUiInfo.serverStatus.serverCount = LAN_GetServerCount((ui_netSource)->current.integer);
        /* Internet discovery signals completion on the game thread. Only
           an empty LAN scan needs the polling delay. */
        status->nextDisplayRefresh = uiInfo->uiDC.realTime + (netSource == 0 ? 500 : 0);
        return;
    }

    if (netSource == 1) {
        /* Only confirmed rows participate in the normal sorted insertion.
           Leave the others dirty so the client still queries them. */
        int kept = 0;
        if (status->currentServer >= 0 && status->currentServer < status->numDisplayServers) {
            selected = status->displayServers[status->currentServer];
            wasPending = LAN_ServerIsDirty(1, selected);
        }
        for (i = 0; i < status->numDisplayServers; ++i) {
            int id = status->displayServers[i];
            if (id < count && !LAN_ServerIsDirty(1, id))
                status->displayServers[kept++] = id;
        }
        status->numDisplayServers = kept;
    }

    qsort(status->displayServers, status->numDisplayServers, sizeof(int), UI_ServersQsortCompare);

    for (i = 0; i < count; i++) {
        if (!LAN_ServerIsDirty((ui_netSource)->current.integer, i))
            continue;

        ping = LAN_GetServerPing((ui_netSource)->current.integer, i);
        if (ping <= 0 && (ui_netSource)->current.integer != 2)
            continue;

        LAN_GetServerInfo((ui_netSource)->current.integer, i, info_buf, 0x400);
        clients = atoi(Info_ValueForKey(info_buf, "clients"));
        /* Favorites can retain their previous population while awaiting a
         * reply. Count it once, when this refresh gets a measured ping. */
        if (ping > 0)
            sharedUiInfo.serverStatus.numPlayersOnServers += clients;

        if (I_strnicmp(Info_ValueForKey(info_buf, "addr"), "000.000.000.000", 15) == 0)
            goto reject;
        if (!(ui_browserShowEmpty)->current.enabled && clients == 0)
            goto reject;
        if (!(ui_browserShowFull)->current.enabled &&
            clients == atoi(Info_ValueForKey(info_buf, "sv_maxclients")))
            goto reject;
        if (!(ui_browserShowPassword)->current.enabled &&
            atoi(Info_ValueForKey(info_buf, "pswrd")) != 0)
            goto reject;
        if (!(ui_browserShowNoPassword)->current.enabled &&
            atoi(Info_ValueForKey(info_buf, "pswrd")) == 0)
            goto reject;
        if ((ui_browserShowPure)->current.enabled &&
            atoi(Info_ValueForKey(info_buf, "pure")) == 0)
            goto reject;
        if ((ui_browserShowDedicated)->current.enabled &&
            (unsigned)(atoi(Info_ValueForKey(info_buf, "hw")) - 1) > 2)
            goto reject;
        if ((ui_browserMod)->current.integer >= 0 &&
            atoi(Info_ValueForKey(info_buf, "mod")) != (ui_browserMod)->current.integer)
            goto reject;
        if ((ui_browserFriendlyfire)->current.integer >= 0 &&
            atoi(Info_ValueForKey(info_buf, "ff")) != (ui_browserFriendlyfire)->current.integer)
            goto reject;
        if ((ui_browserKillcam)->current.integer >= 0 &&
            atoi(Info_ValueForKey(info_buf, "kc")) != (ui_browserKillcam)->current.integer)
            goto reject;
#if COD2_RECONCILED_UI && COD2_IS_PATCH_13
        if (ui_browserShowPunkBuster->current.integer >= 0 &&
            atoi(Info_ValueForKey(info_buf, "pb")) != ui_browserShowPunkBuster->current.integer)
            goto reject;
#endif

#if defined(COD2_CODX_147) && COD2_CODX_147
        if (!UI_JoinMatch(info_buf))
            goto reject;
#endif
        {
            int joinGTIdx = (ui_joinGameType)->current.integer;
            const char *joinGTName;
            /* A saved or typed value past the list filters as All (entry 0). */
            if (joinGTIdx < 0 || joinGTIdx >= sharedUiInfo.numJoinGameTypes)
                joinGTIdx = 0;
            joinGTName = sharedUiInfo.joinGameTypes[joinGTIdx].gameTypeName;
            if (joinGTName[0] != '\0') {
                const char *joinGTShort = sharedUiInfo.joinGameTypes[joinGTIdx].gameType;
                if (I_stricmp(Info_ValueForKey(info_buf, "gametype"), joinGTShort) != 0)
                    goto reject;
            }
        }

        if (ui_serverFilterType > 0) {
            const char *filterBaseName = *(const char **)((byte *)serverFilters + ui_serverFilterType * 8 + 4);
            if (I_stricmp(Info_ValueForKey(info_buf, "game"), filterBaseName) != 0)
                goto reject;
        }

        if ((ui_netSource)->current.integer == 2)
            UI_RemoveDuplicateFromFavorites(i);

        UI_BinaryInsertServer(i);

        if (ping > 0) {
            LAN_MarkServerDirty((ui_netSource)->current.integer, i, 0);
            numclean++;
        }
        continue;

    reject:
        /* A new favorite has no server info yet. The ping scheduler uses the
           dirty flag to decide which entries still need a query. */
        if (netSource != 2 || ping >= 0)
            LAN_MarkServerDirty(netSource, i, 0);
    }

    if (netSource == 1) {
        const int capacity = sizeof(status->displayServers) / sizeof(status->displayServers[0]);
        for (i = 0; i < count && status->numDisplayServers < capacity; ++i) {
            if (LAN_ServerIsDirty(1, i))
                status->displayServers[status->numDisplayServers++] = i;
        }
        /* Follow the directory entry, even when its first measured ping
           moves it ahead of the selection or a filter removes it. */
        if (selected >= 0) {
            status->currentServer = -1;
            for (i = 0; i < status->numDisplayServers; ++i) {
                if (status->displayServers[i] == selected) {
                    status->currentServer = i;
                    if (wasPending && !LAN_ServerIsDirty(1, selected))
                        UI_FeederSelection(2.0f, i);
                    break;
                }
            }
            if (status->currentServer < 0)
                status->currentServerPreview = 0;
        }
    }

    sharedUiInfo.serverStatus.refreshtime = uiInfo->uiDC.realTime;
}

int UI_FeederCount(float feederID)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    if (feederID == 50.0f)
        return UI_Cod2xRecordingCount();
    if (feederID == 51.0f)
        return UI_Cod2xBindCount();
    if (feederID == 52.0f)
        return UI_Cod2xProfileCount(&uiInfo->uiDC);
#endif
    if (feederID == 4.0f) {
        int gameType = (ui_netGameType)->current.integer;
        int numMaps = sharedUiInfo.mapCount;
        int count = 0;
        int i;

        if (numMaps <= 0)
            return 0;

        for (i = 0; i < numMaps; i++) {
            byte *entry = (byte *)&sharedUiInfo + i * 0xa4;
            *(int *)(entry + 0x13f4) = 0;
            if ((*(int *)(entry + 0x1368) >> gameType) & 1) {
                count++;
                *(int *)(entry + 0x13f4) = 1;
            }
        }
        return count;
    }

    if (feederID == 9.0f)
        return sharedUiInfo.modCount;

    if (feederID == 2.0f) {
        int serverCount = LAN_GetServerCount((ui_netSource)->current.integer);
        if (serverCount != sharedUiInfo.serverStatus.serverCount) {
            sharedUiInfo.serverStatus.serverCount = serverCount;
            if (sharedUiInfo.serverStatus.numDisplayServers != 0) {
                sharedUiInfo.serverStatus.currentServer = -1;
                UI_BuildServerDisplayList(1);
            }
        }
        return sharedUiInfo.serverStatus.numDisplayServers;
    }

    if (feederID == 13.0f)
        return sharedUiInfo.serverStatusInfo.numLines;

    if (feederID == 7.0f || feederID == 20.0f) {
        int curTime = uiInfo->uiDC.realTime;
        if (curTime > uiInfo->playerRefresh) {
            uiInfo->playerRefresh = curTime + 3000;
            UI_BuildPlayerList();
        }
        return sharedUiInfo.playerCount;
    }

    if (feederID == 24.0f)
        return uiInfo->playerProfileCount;

    return 0;
}

static void UI_DrawMapPreview(const rectDef_t *rect, const vec_t *color, int net)
{
    int map;
    int mapCount;
    MaterialHandle material;

    if (net) {
        map = (ui_currentNetMap)->current.integer;
    } else {
        map = (ui_currentMap)->current.integer;
    }

    mapCount = sharedUiInfo.mapCount;
    if (map < 0 || map >= mapCount) {

        if (net) {
            Dvar_SetInt(ui_currentNetMap, 0);
        } else {
            Dvar_SetInt(ui_currentMap, 0);
        }
        map = 0;
    }

    material = sharedUiInfo.mapList[map].levelShot;

    if (!material) {
        material = CL_RegisterMaterialNoMip("menu/art/unknownmap", 3);
    }

    UI_DrawHandlePic(rect->x, rect->y, rect->w, rect->h,
                     rect->horzAlign, rect->vertAlign,
                     color, material);
}

void UI_SetMap(const char *mapname, const char *gametype)
{
    I_strncpyz(g_mapname, mapname, 0x40);
    I_strncpyz(g_gametype, gametype, 0x40);
    if (g_mapname[0]) {
        UI_MapLoadInfo(va("maps/mp/%s.csv", g_mapname));
    }
}

void UI_OpenMenu_f(void)
{
    Menus_OpenByName(&uiInfo->uiDC, Cmd_Args(1));
}

void UI_CloseMenu_f(void)
{
    Menus_CloseByName(&uiInfo->uiDC, Cmd_Args(1));
}

void UI_MouseEvent(int dx, int dy)
{
    int *cursorX = &uiInfo->uiDC.cursorx;
    int *cursorY = &uiInfo->uiDC.cursory;

#if defined(COD2_CODX_147) && COD2_CODX_147
    UI_Cod2xCursorStep(cursorX, cursorY, dx, dy);
#else
    *cursorX += dx;
    if (*cursorX < 0)
        *cursorX = 0;
    else if (*cursorX > 640)
        *cursorX = 640;

    *cursorY += dy;
    if (*cursorY < 0)
        *cursorY = 0;
    else if (*cursorY > 480)
        *cursorY = 480;
#endif

    if (Menu_Count(&uiInfo->uiDC) > 0) {
        Display_MouseMove(&uiInfo->uiDC, 0, *cursorX, *cursorY);
    }
}

void UI_MouseEventAbsolute(int x, int y)
{
    int *cursorX = &uiInfo->uiDC.cursorx;
    int *cursorY = &uiInfo->uiDC.cursory;

    if (x < 0)
        x = 0;
    else if (x > 640)
        x = 640;

    if (y < 0)
        y = 0;
    else if (y > 480)
        y = 480;

#if defined(COD2_CODX_147) && COD2_CODX_147
    UI_Cod2xCursorReset();
#endif
    *cursorX = x;
    *cursorY = y;

    if (Menu_Count(&uiInfo->uiDC) > 0)
        Display_MouseMove(&uiInfo->uiDC, 0, *cursorX, *cursorY);
}

uiMenuCommand_t UI_GetActiveMenu(void)
{
    return uiInfo->currentMenuType;
}

qboolean UI_SetActiveMenu(int menu)
{
    byte *legacyBase;
    menuDef_t *pFocus;
    const char *errorMsg;

    if (Menu_Count(&uiInfo->uiDC) <= 0)
        return 0;

    if (menu != 9 && menu != 10)
        uiInfo->currentMenuType = menu;

    if ((unsigned int)menu > 11)
        return 0;

    switch (menu) {
    case 0:
        Key_SetCatcher(Key_GetCatcher() & ~8);
        Dvar_SetIntByName("cl_paused", 0);
        Menus_CloseAll(&uiInfo->uiDC);
        return 1;

    case 1:
        Key_SetCatcher(8);
        Menus_OpenByName(&uiInfo->uiDC, "main");
        errorMsg = Dvar_GetString("com_errorMessage");
        if (errorMsg[0] != '\0' && I_stricmp(errorMsg, ";") != 0) {
            Menus_OpenByName(&uiInfo->uiDC, "error_popmenu");
        }
        SND_FadeAllSounds(1.0f, 1000);
        return 1;

    case 2: {
        const char *cgMenuName = cg->scriptMainMenu;
        Key_SetCatcher(8);
        Menus_CloseAll(&uiInfo->uiDC);
        if (!Menus_OpenByName(&uiInfo->uiDC, cgMenuName)) {
            Menus_OpenByName(&uiInfo->uiDC, "main");
        }
        return 1;
    }

    case 3:
        Key_SetCatcher(8);
        Menus_OpenByName(&uiInfo->uiDC, "needcd");
        return 1;

    case 4:
        Key_SetCatcher(8);
        Menus_OpenByName(&uiInfo->uiDC, "badcd");
        return 1;

    case 5:
        Key_SetCatcher(8);
        Menus_OpenByName(&uiInfo->uiDC, "team");
        return 1;

    case 6:
    case 7:
        return 0;

    case 8:
        uiInfo->uiDC.cursorx = 0x27f;
        uiInfo->uiDC.cursory = 0x1df;
        Key_SetCatcher(8);
        (*(clientActive_t **)imp_cl)->displayHUDWithKeycatchUI = 1;
        Menus_CloseAll(&uiInfo->uiDC);
        Menus_OpenByName(&uiInfo->uiDC, "quickmessage");
        return 1;

    case 9:
    case 10:
        pFocus = Menu_GetFocused(&uiInfo->uiDC);
        if (pFocus) {
            int activeMenu = uiInfo->currentMenuType;
            if (activeMenu != 9 && activeMenu != 10)
                return 0;
        }

        legacyBase = (byte *)legacyHacks;
        if (pFocus) {
            if (I_stricmp(pFocus->window.name, ((LegacyHacks *)legacyBase)->ui_newScriptMenu) == 0)
                return 1;
        }

        uiInfo->currentMenuType = 9;

        if (menu == 10) {
            uiInfo->uiDC.cursorx = 0x27f;
            uiInfo->uiDC.cursory = 0x1df;
        }

        Key_SetCatcher(8);
        Menus_CloseAll(&uiInfo->uiDC);
        strcpy(((LegacyHacks *)legacyBase)->ui_scriptMenu, ((LegacyHacks *)legacyBase)->ui_newScriptMenu);
        ((LegacyHacks *)legacyBase)->ui_scriptMenuIndex = ((LegacyHacks *)legacyBase)->ui_newScriptMenuIndex;
        (*(byte *)&((LegacyHacks *)legacyBase)->ui_newScriptMenu[0]) = 0;
        ((LegacyHacks *)legacyBase)->ui_newScriptMenuIndex = -1;
        Menus_OpenByName(&uiInfo->uiDC, ((LegacyHacks *)legacyBase)->ui_scriptMenu);
        return 1;

    case 11:
        Key_SetCatcher(8);
        Menus_OpenByName(&uiInfo->uiDC, "player_profile");
        SND_FadeAllSounds(1.0f, 1000);
        return 1;
    }

    return 0;
}

qboolean UI_IsFullscreen(void)
{
    return Menus_AnyFullScreenVisible(&uiInfo->uiDC);
}

qboolean UI_AnyFullScreenMenuVisible(void)
{
    return Menus_AnyFullScreenVisible(&uiInfo->uiDC);
}

void UI_CloseAll(void)
{
    Menus_CloseAll(&uiInfo->uiDC);
}
