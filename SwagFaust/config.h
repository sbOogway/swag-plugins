// The synth (SwagFaustSynth-vst3.vcxproj) is built from the same code, with SWAG_FAUST_SYNTH defined
#ifdef SWAG_FAUST_SYNTH
#define PLUG_NAME "SwagFaust Synth"
#define PLUG_UNIQUE_ID '7dks'
#define BUNDLE_NAME "SwagFaustSynth"
#define PLUG_CHANNEL_IO "0-2"
#define PLUG_TYPE 1
#define PLUG_DOES_MIDI_IN 1
#define VST3_SUBCATEGORY "Instrument|Synth"
#define CLAP_FEATURES "instrument", "synthesizer"
#define AAX_PLUG_CATEGORY_STR "Synth"
#else
#define PLUG_NAME "SwagFaust"
#define PLUG_UNIQUE_ID '7dke'
#define BUNDLE_NAME "SwagFaust"
#define PLUG_CHANNEL_IO "2-2"
#define PLUG_TYPE 0
#define PLUG_DOES_MIDI_IN 0
#define VST3_SUBCATEGORY "Fx"
#define CLAP_FEATURES "audio-effect"
#define AAX_PLUG_CATEGORY_STR "Effect"
#endif

#define PLUG_MFR "MattiaPapaccioli"
#define PLUG_VERSION_HEX 0x00010000
#define PLUG_VERSION_STR "1.0.0"
#define PLUG_MFR_ID 'Acme'
#define PLUG_URL_STR "https://iplug2.github.io"
#define PLUG_EMAIL_STR "spam@me.com"
#define PLUG_COPYRIGHT_STR "Copyright 2025 Acme Inc"
#define PLUG_CLASS_NAME SwagFaust

#define BUNDLE_MFR "MattiaPapaccioli"
#define BUNDLE_DOMAIN "com"

#define SHARED_RESOURCES_SUBPATH "SwagFaust"


#define PLUG_LATENCY 0
#define PLUG_DOES_MIDI_OUT 0
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 1
#define PLUG_HAS_UI 1
#define PLUG_WIDTH 1100
#define PLUG_MIN_WIDTH 700
#define PLUG_MAX_WIDTH 4000
#define PLUG_HEIGHT 680
#define PLUG_MIN_HEIGHT 400
#define PLUG_MAX_HEIGHT 3000
#define PLUG_FPS 60
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 0

#define AUV2_ENTRY SwagFaust_Entry
#define AUV2_ENTRY_STR "SwagFaust_Entry"
#define AUV2_FACTORY SwagFaust_Factory
#define AUV2_VIEW_CLASS SwagFaust_View
#define AUV2_VIEW_CLASS_STR "SwagFaust_View"

#define AAX_TYPE_IDS 'IEF1', 'IEF2'
#define AAX_TYPE_IDS_AUDIOSUITE 'IEA1', 'IEA2'
#define AAX_PLUG_MFR_STR "Acme"
#define AAX_PLUG_NAME_STR "SwagFaust\nIPEF"
#define AAX_DOES_AUDIOSUITE 1


#define CLAP_MANUAL_URL "https://iplug2.github.io/manuals/example_manual.pdf"
#define CLAP_SUPPORT_URL "https://github.com/iPlug2/iPlug2/wiki"
#define CLAP_DESCRIPTION "Write effects and synths in the Faust programming language"

#define APP_NUM_CHANNELS 2
#define APP_N_VECTOR_WAIT 0
#define APP_MULT 1
#define APP_COPY_AUV3 0
#define APP_SIGNAL_VECTOR_SIZE 64

#define ROBOTO_FN "Roboto-Regular.ttf"
