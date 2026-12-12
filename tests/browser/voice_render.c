/* Reuse the game's SDL callback with a synthetic open device. */
#define AIL_open_digital_driver Test_OpenDriver
#include "platform/macos_audio.c"

void *VoiceRate_OpenDigitalDriver(int rate, int bits, int channels, int flags)
{
    output_device = 1;
    void *result = Test_OpenDriver(rate, bits, channels, flags);
    output_device = 0;
    return result;
}

int AudioOutput_Render(float *pcm, unsigned int frames, int *silent)
{
    Render(NULL, (Uint8 *)pcm, frames * 2 * sizeof(float));
    *silent = 1;
    for (unsigned int i = 0; i < frames * 2; ++i)
        if (fabsf(pcm[i]) > 0.000001f)
            *silent = 0;
    return 0;
}
