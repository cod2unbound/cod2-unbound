/* Included by src/platform/macos_audio.c in the browser build (COD2_HOSTED). */
#ifdef __EMSCRIPTEN_PTHREADS__
typedef struct {
    int frequency, bits, channels, flags;
    void *result;
} WebAudioOpenRequest;

static void OpenWebAudioOnPage(void *data)
{
    WebAudioOpenRequest *request = data;
    request->result = AIL_open_digital_driver(request->frequency, request->bits, request->channels, request->flags);
}
#endif
