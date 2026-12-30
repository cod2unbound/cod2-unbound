/* Only the campaign presentation loop can drain a short RoQ packet. */
#include "PC/win32/snd_driver.c"
#include <SDL_timer.h>

static int stopping;

void SpFilmStop(void)
{
    stopping = 1;
}

void SpFilmFinish(int check, int skip, unsigned interval)
{
    if (!stopping) return;
    /* A picture can end between sound samples. Let the mixer finish the
       current interval before releasing the raw channel. The check has
       already mixed it synchronously. A skip never waits for playback. */
    if (!check && !skip && milesGlob.raw.handle) {
        Uint32 start = SDL_GetTicks();
        while (SDL_GetTicks()-start < interval && AIL_sample_status(milesGlob.raw.handle) == 4)
            SDL_Delay(1);
    }
    SND_EndRawSamples();
    stopping = 0;
}

void SpFilmDrain(void)
{
    /* SND_Update submits whole buffers. When the mixer has room and no
       complete block remains, pass the actual bytes of the short block
       before the next tick. The last audio packet can precede the last
       picture by over a second. Waiting for EOF loses that packet. */
    if (!milesGlob.raw.handle || !milesGlob.raw.bufUsed ||
        milesGlob.raw.bufReady[milesGlob.raw.readBuf] ||
        milesGlob.raw.readBuf != milesGlob.raw.writeBuf)
        return;
    int slot = AIL_sample_buffer_ready(milesGlob.raw.handle);
    if (slot < 0) return;
    int bytes = milesGlob.raw.bufUsed;
    AIL_load_sample_buffer(milesGlob.raw.handle, slot,
                           milesGlob.raw.buf + milesGlob.raw.readBuf * milesGlob.raw.bufSize,
                           bytes);
    milesGlob.raw.sampleTime += bytes * milesGlob.raw.bufRate;
    milesGlob.raw.bufUsed = 0;
    milesGlob.raw.readBuf = milesGlob.raw.writeBuf = (milesGlob.raw.readBuf + 1) % 32;
}
