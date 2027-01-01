/* Leave private paths in the game. The existing link in the page lets
   the player choose when to open the corresponding launcher tab. */
int Sys_TrashRecording(const char *path)
{
    (void)path;
    return 0;
}

void Sys_RevealLocalFile(const char *path, int recording)
{
    (void)path;
    MAIN_THREAD_EM_ASM({
        const link = document.getElementById('openGameLink');
        if (!link) return;
        const home = new URL((location.pathname.includes('/stock/') || location.pathname.includes('/cod2x/')) ? '../index.html' : 'index.html', location.href);
        home.hash = $0 ? 'library/demos' : 'configs';
        link.href = home.href;
        link.textContent = $0 ? 'Open Library' : 'Open Configs';
        link.onclick = () => { link.hidden = true; };
        link.hidden = false;
    }, recording);
}
