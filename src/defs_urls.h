#pragma once
#include "version.h"

// Two-level macro to stringize the numeric version definitions to a version
// string. See https://gcc.gnu.org/onlinedocs/cpp/Stringizing.html for details.
#define TO_STR(x) #x
#define TO_VERSION_STR(major, minor) \
    TO_STR(major)                    \
    "." TO_STR(minor)

// Icons used for the main window and dialogs
#define MUXXX_ICON_PATH ":/images/icons/scalable/apps/muxxx.svg"
#define MUXXX_LOGO_PATH ":/images/muxxx_logo.svg"

#define MUXXX_WEBSITE_URL       "https://www.mixxx.org"
#define MUXXX_WEBSITE_SHORT_URL "www.mixxx.org"
#define MUXXX_SUPPORT_URL       "https://www.mixxx.org/support/"
#define MUXXX_TRANSLATION_URL "https://explore.transifex.com/mixxx-dj-software/"
#define MUXXX_DONATE_URL "https://mixxx.org/donate"
#define MUXXX_TRADEMARK_URL "https://mixxx.org/trademark/"

#define MUXXX_CONTROLLER_FORUMS_URL \
    "https://mixxx.discourse.group/c/controller-mappings/10"

#define MUXXX_WIKI_URL "https://github.com/mixxxdj/mixxx/wiki"
#define MUXXX_WIKI_TROUBLESHOOTING_SOUND_URL \
    MUXXX_WIKI_URL "/troubleshooting#i-cant-select-my-sound-card-in-the-sound-hardware-preferences"
#define MUXXX_WIKI_HARDWARE_COMPATIBILITY_URL \
    MUXXX_WIKI_URL "/Hardware-Compatibility"
#define MUXXX_WIKI_AUDIO_LATENCY_URL \
    MUXXX_WIKI_URL "/Adjusting-Audio-Latency"
#define MUXXX_WIKI_CONTROLLER_MAPPING_FORMAT_URL \
    MUXXX_WIKI_URL "/Midi-Controller-Mapping-File-Format"
#define MUXXX_WIKI_MIDI_SCRIPTING_URL \
    MUXXX_WIKI_URL "/Midi-Scripting"

#define MUXXX_MANUAL_URL                        \
    "https://manual.mixxx.org/" TO_VERSION_STR( \
            MUXXX_VERSION_MAJOR, MUXXX_VERSION_MINOR)
#define MUXXX_MANUAL_SHORTCUTS_URL \
    MUXXX_MANUAL_URL "/chapters/controlling_muxxx.html#using-a-keyboard"
#define MUXXX_MANUAL_COMMANDLINEOPTIONS_URL \
    MUXXX_MANUAL_URL "/chapters/appendix/commandline_dev_tools.html"
#define MUXXX_MANUAL_CONTROLLERS_URL \
    MUXXX_MANUAL_URL "/chapters/controlling_muxxx.html#using-midi-hid-controllers"
#define MUXXX_MANUAL_CONTROLLERMANUAL_PREFIX \
    MUXXX_MANUAL_URL "/hardware/controllers/"
#define MUXXX_MANUAL_CONTROLLERMANUAL_SUFFIX ".html"
#define MUXXX_MANUAL_CONTROLS_URL \
    MUXXX_MANUAL_URL "/chapters/advanced_topics.html#muxxx-controls"
#define MUXXX_MANUAL_SOUND_URL \
    MUXXX_MANUAL_URL "/chapters/preferences/sound_hardware.html"
#define MUXXX_MANUAL_SOUND_API_URL \
    MUXXX_MANUAL_URL "/chapters/preferences/sound_hardware.html#sound-api"
#define MUXXX_MANUAL_LIBRARY_URL \
    MUXXX_MANUAL_URL "/chapters/preferences.html#library"
#define MUXXX_MANUAL_CUE_MODES_URL \
    MUXXX_MANUAL_URL "/chapters/user_interface.html#using-cue-modes"
#define MUXXX_MANUAL_SYNC_MODES_URL \
    MUXXX_MANUAL_URL "/chapters/djing_with_muxxx#sync-lock-with-dynamic-tempo"
#define MUXXX_MANUAL_TRACK_SEARCH_URL \
    MUXXX_MANUAL_URL "/chapters/library.html#finding-tracks-search"
#define MUXXX_MANUAL_MIC_MONITOR_MODES_URL \
    MUXXX_MANUAL_URL "/chapters/microphones"
#define MUXXX_MANUAL_MIC_LATENCY_URL \
    MUXXX_MANUAL_URL "/chapters/microphones#latency-compensation"
#define MUXXX_MANUAL_BEATS_URL \
    MUXXX_MANUAL_URL "/chapters/preferences.html#beat-detection"
#define MUXXX_MANUAL_KEY_URL \
    MUXXX_MANUAL_URL "/chapters/preferences.html#key-detection"
#define MUXXX_MANUAL_EQ_URL \
    MUXXX_MANUAL_URL "/chapters/preferences.html#equalizers"
#define MUXXX_MANUAL_BROADCAST_URL \
    MUXXX_MANUAL_URL "/chapters/livebroadcasting.html#configuring-muxxx"
#define MUXXX_MANUAL_VINYL_URL \
    MUXXX_MANUAL_URL "/chapters/vinyl_control.html#configuring-vinyl-control"
#define MUXXX_MANUAL_VINYL_TROUBLESHOOTING_URL \
    MUXXX_MANUAL_URL "/chapters/vinyl_control.html#troubleshooting"
#define MUXXX_MANUAL_SETTINGS_DIRECTORY_URL \
    MUXXX_MANUAL_URL "/chapters/appendix.html#settings-directory"
#define MUXXX_MANUAL_OUTPUT_AND_INPUT_DEVICES \
    MUXXX_MANUAL_URL "/chapters/preferences/sound_hardware#output-and-input-devices"
#define MUXXX_MANUAL_FILENAME   "Muxxx-Manual.pdf"
#define MUXXX_KBD_SHORTCUTS_FILENAME "Muxxx-Keyboard-Shortcuts.pdf"
