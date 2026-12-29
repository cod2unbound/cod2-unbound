
#include "common_types.h"
#include "imports.h"


int g_current_decode_bandwidth_setting = 0x0;

#ifdef __cplusplus
extern "C" {
#endif
extern void *speex_decoder_init(const SpeexMode *mode);
extern int speex_decoder_ctl(void *state, int request, void *ptr);
extern int speex_encoder_ctl(void *state, int request, void *ptr);
extern void speex_decoder_destroy(void *state);
extern void speex_bits_init(SpeexBits *bits);
extern void speex_bits_destroy(SpeexBits *bits);
extern void speex_bits_read_from(SpeexBits *bits, char *buffer, int len);
extern int speex_decode(void *state, SpeexBits *bits, float *out);
#ifdef __cplusplus
}
#endif
extern void Com_Printf(const char *fmt, ...);

extern const void *speex_nb_mode_ptr;
extern const void *speex_wb_mode_ptr;
extern const void *speex_uwb_mode_ptr;
extern int *speex_quality_ptr;
#if COD2_RECONCILED
extern int g_encoder_samplerate;
#endif

extern void *g_decoder;
extern int g_current_decode_bandwidth_setting;
extern int g_decode_frame_size;
static SpeexBits decodeBits;

Bool Decode_Init(int bandwidthEnum)
{
    const void *mode;
    int tmp = 1;

    switch (bandwidthEnum) {
    case 0:
#if COD2_RECONCILED
        mode = imp_speex_nb_mode;
#else
        mode = speex_nb_mode_ptr;
#endif
        break;
    case 1:
#if COD2_RECONCILED
        mode = imp_speex_wb_mode;
#else
        mode = speex_wb_mode_ptr;
#endif
        break;
    case 2:
#if COD2_RECONCILED
        mode = imp_speex_uwb_mode;
#else
        mode = speex_uwb_mode_ptr;
#endif
        break;
    default:
        Com_Printf("Unknown bandwidth mode %i\n", bandwidthEnum);
        return 0;
    }

    g_decoder = speex_decoder_init( (const SpeexMode *)(mode));
    speex_decoder_ctl(g_decoder, 0, &tmp);
#if COD2_RECONCILED
    speex_decoder_ctl(g_decoder, 0x18, &g_encoder_samplerate);
#else
    speex_decoder_ctl(g_decoder, 0x18, speex_quality_ptr);
#endif
#if COD2_HOSTED
    speex_decoder_ctl(g_decoder, 3, &g_decode_frame_size);
#else
    speex_encoder_ctl(g_decoder, 3, &g_decode_frame_size);
#endif
    g_current_decode_bandwidth_setting = bandwidthEnum;
    speex_bits_init(&decodeBits);
    return 1;
}

void Decode_Shutdown(void)
{
    if (g_decoder) {
        speex_bits_destroy(&decodeBits);
        speex_decoder_destroy(g_decoder);
    }
    g_decoder = 0;
}

int Decode_Sample(char *buffer, int maxLength, short *out, int frame_size)
{
    float output[4096];
    int i, count;

    speex_bits_read_from(&decodeBits, buffer, maxLength);

    if (speex_decode(g_decoder, &decodeBits, output) != 0)
        return 0;

    count = frame_size * 2;
#if (defined(__APPLE__) && defined(COD2_X64)) || COD2_LINUX_CLIENT || COD2_HOSTED
    /* count is PCM bytes; Speex writes frame_size float samples. */
    for (i = 0; i < frame_size; i++) {
#else
    for (i = 0; i < count; i++) {
#endif
        out[i] = (short)(int)output[i];
    }

    return count;
}
