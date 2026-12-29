// Expose only the directory selected by the offline Python controller.
Module['preRun'] = Module['preRun'] || [];
Module['preRun'].push(() => {
    const home = process.env.COD2_CAMPAIGN_HOME;
    if (home) ENV.COD2_CAMPAIGN_HOME = home;
});
