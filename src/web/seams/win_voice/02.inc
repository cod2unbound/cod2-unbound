/* Browser output uses the game mixer. Opening it never requests a microphone.
 * The wasm32 data image has no relocation for the original voice rate. */
    extern int g_sound_recordFrequency;
    extern int g_encoder_samplerate;
    g_encoder_samplerate = g_sound_recordFrequency;
    voice_recording_initialized = 0;
