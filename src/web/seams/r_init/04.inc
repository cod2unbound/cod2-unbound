/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
    MAIN_THREAD_EM_ASM({
        const canvas = Module.canvas;
        if ($1) {
            canvas.style.removeProperty('filter');
            return;
        }
        const start = $0 >>> 1;
        // Match the native 8-bit ramp. Some SVG filters truncate even when a
        // float lands just below an integer. Stay inside the same rounding bin.
        const values = Array.from(HEAPU16.subarray(start, start + 256), x => {
            const level = Math.floor((x + 128) / 257);
            return level === 0 || level === 255 ? level / 255 : (level + 1 / 1024) / 255;
        }).join(' ');
        for (const channel of document.querySelectorAll('#displayGamma feComponentTransfer > *'))
            channel.setAttribute('tableValues', values);
        canvas.style.filter = 'url(#displayGamma)';
    }, gammaRamp, invGamma == 1.0f || (*(const dvar_t **)imp_r_ignoreHwGamma)->current.enabled);
