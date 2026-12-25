/* Included by src/PC/gfx_d3d/r_screenshot.c in the browser build (COD2_HOSTED). */
        if (ri.Dvar_GetBool("qa_replayCaptureTime")) {
            extern r_backEndGlobals_t backEnd;
            ri.Printf(0, "[replay-capture] %s sceneTime=%d\n",
                      request->filename, backEnd.sceneDef.time);
        }
        if (!request->filename[0])
            R_LevelShot();
        else
