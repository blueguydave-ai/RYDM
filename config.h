#pragma once

#define PLUG_NAME "RYDM"
#define PLUG_MFR "waytoojayy"
#define RYDM_BACKGROUND_FN "background.jpg"\n#define RYDM_KNOB_FN "knob.png"\n\n#define PLUG_VERSION_HEX 0x00020100
#define PLUG_VERSION_STR "2.1.0"
#define PLUG_UNIQUE_ID 'RyD1'
#define PLUG_MFR_ID 'W2JY'
#define PLUG_URL_STR "https://github.com/blueguydave-ai/RYDM"
#define PLUG_EMAIL_STR ""
#define PLUG_COPYRIGHT_STR "Copyright 2026 waytoojayy"
#define PLUG_CLASS_NAME RYDM

#define BUNDLE_NAME "RYDM"
#define BUNDLE_MFR "waytoojayy"
#define BUNDLE_DOMAIN "com.waytoojayy"
#define SHARED_RESOURCES_SUBPATH "RYDM"

#define PLUG_CHANNEL_IO "1-1 1-2 2-2"
#define PLUG_LATENCY 16
#define PLUG_TYPE 0
#define PLUG_DOES_MIDI_IN 0
#define PLUG_DOES_MIDI_OUT 0
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 1
#define PLUG_HAS_UI 1
// Keep the supplied portrait artwork ratio (3548:4608 = 0.76997).
// 640x832 is substantially smaller than the previous 770x1000 window.
#define PLUG_WIDTH 640
#define PLUG_HEIGHT 832
#define PLUG_FPS 60
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 1
#define PLUG_MIN_WIDTH 600
#define PLUG_MIN_HEIGHT 780
#define PLUG_MAX_WIDTH 800
#define PLUG_MAX_HEIGHT 1040

#define VST3_SUBCATEGORY "Fx"
#define APP_NUM_CHANNELS 2
