/* Included by src/PC/client_mp/cl_main_mp.c in the browser build (COD2_HOSTED). */
/* An offline replay can control its camera independently of a live server.
 * Restore the viewer's original settings when leaving the demo. */
static struct {
    const char *name;
    int saved;
} demoCamera[] = {{"cg_draw2D", -1}, {"cg_drawGun", -1}, {"cg_thirdPerson", -1}};

int CL_AllowDemoCameraSetting(const dvar_t *dvar)
{
    if (!clientConnections[0].demoplaying)
        return 0;
    for (unsigned i = 0; i < sizeof(demoCamera) / sizeof(demoCamera[0]); ++i) {
        if (!strcmp(demoCamera[i].name, dvar->name)) {
            if (demoCamera[i].saved < 0)
                demoCamera[i].saved = dvar->current.enabled;
            return 1;
        }
    }
    return 0;
}

static void CL_RestoreDemoCamera(void)
{
    for (unsigned i = 0; i < sizeof(demoCamera) / sizeof(demoCamera[0]); ++i) {
        if (demoCamera[i].saved >= 0) {
            const dvar_t *var = Dvar_FindVar(demoCamera[i].name);
            if (var)
                Dvar_SetBool(var, demoCamera[i].saved);
            demoCamera[i].saved = -1;
        }
    }
}
