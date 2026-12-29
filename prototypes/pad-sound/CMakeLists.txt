# Fuzzy Turtle - prototype 4 : un son JUCE au toucher d'un pad Maschine
cmake_minimum_required(VERSION 3.22)
project(FuzzyPadSound VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE est telecharge automatiquement depuis GitHub au premier "cmake" (licence AGPLv3/commerciale ;
# notre code GPLv3 l'utilise sous AGPLv3, compatible).
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.5
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# hidapi (MacPorts sur Mac : "hidapi" ; Linux : "hidapi-hidraw")
find_package(PkgConfig REQUIRED)
pkg_search_module(HIDAPI REQUIRED IMPORTED_TARGET hidapi hidapi-hidraw)

# O1 : en-tetes communs avec DAW Pulses (instrument_format.h, une seule copie dans libs/fuzzy-core)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-core/include)
# FX1 : effets maison (calculs)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-audio/include)
# ED2 : Signalsmith Stretch (licence MIT), copie dans le depot ; SYSTEM : pas nos avertissements
include_directories(SYSTEM ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/third-party/signalsmith)

juce_add_console_app(fuzzy_pad_sound PRODUCT_NAME "Fuzzy Pad Sound"
    PLUGINHOST_AU TRUE)   # Mac : AU + les frameworks necessaires (CoreAudioKit...)
target_sources(fuzzy_pad_sound PRIVATE main.cpp)
# Plugins VST3 / AU (V5a) : JUCE_PLUGINHOST_* ; la boucle principale fait tourner les messages (fenetres)
target_compile_definitions(fuzzy_pad_sound PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_PLUGINHOST_LADSPA=0 JUCE_PLUGINHOST_LV2=0)
target_compile_definitions(fuzzy_pad_sound PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1)   # MP3 lu directement (sur Mac, le decodeur du systeme le lit deja)
if(APPLE)   # (au cas ou) frameworks des plugins AU et de leurs fenetres
    target_link_libraries(fuzzy_pad_sound PRIVATE "-framework CoreAudioKit" "-framework AudioUnit" "-framework AudioToolbox" "-framework Cocoa")
endif()
target_link_libraries(fuzzy_pad_sound
    PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Test du moteur sans carte son (cmake -DFUZZY_ENGINE_TESTS=ON) : notes tres rapides -> silence a la fin
option(FUZZY_ENGINE_TESTS "Compiler les tests du moteur" OFF)
if(FUZZY_ENGINE_TESTS)
    juce_add_console_app(engine_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Engine Tests")
    target_sources(engine_tests PRIVATE tests/stuck_notes_test.cpp)
    target_compile_definitions(engine_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(engine_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # Shift + MUTE et coupures sur un son plugin (faux plugin) : panic_tests
    juce_add_console_app(panic_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Panic Tests")
    target_sources(panic_tests PRIVATE tests/plugin_panic_test.cpp)
    target_compile_definitions(panic_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(panic_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # V6u : queue des effets coupes (faux effet echo) : fx_tails_tests
    juce_add_console_app(fx_tails_tests PLUGINHOST_AU TRUE PRODUCT_NAME "FX Tails Tests")
    target_sources(fx_tails_tests PRIVATE tests/fx_tails_test.cpp)
    target_compile_definitions(fx_tails_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(fx_tails_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # E3 : sorties separees (metronome, groupe, son, piste) : outputs_tests
    juce_add_console_app(outputs_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Outputs Tests")
    target_sources(outputs_tests PRIVATE tests/outputs_test.cpp)
    target_compile_definitions(outputs_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(outputs_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # BUS1 : 4 bus d'effets : bus_fx_tests
    juce_add_console_app(bus_fx_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Bus Fx Tests")
    target_sources(bus_fx_tests PRIVATE tests/bus_fx_test.cpp)
    target_compile_definitions(bus_fx_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(bus_fx_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # T2 : timeline du Multi Audio (tempo change, sauts, fondus) : clip_timeline_tests
    juce_add_console_app(clip_timeline_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Clip Timeline Tests")
    target_sources(clip_timeline_tests PRIVATE tests/clip_timeline_test.cpp)
    target_compile_definitions(clip_timeline_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(clip_timeline_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # D1 : longs fichiers lus depuis le disque : disk_stream_tests
    juce_add_console_app(disk_stream_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Disk Stream Tests")
    target_sources(disk_stream_tests PRIVATE tests/disk_stream_test.cpp)
    target_compile_definitions(disk_stream_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(disk_stream_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # NOR1 : normaliser un export : normalize_tests
    juce_add_console_app(normalize_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Normalize Tests")
    target_sources(normalize_tests PRIVATE tests/normalize_test.cpp)
    target_compile_definitions(normalize_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(normalize_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # ED1 : normaliser et fondus d'un pad : sound_edit_tests
    juce_add_console_app(sound_edit_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Sound Edit Tests")
    target_sources(sound_edit_tests PRIVATE tests/sound_edit_test.cpp)
    target_compile_definitions(sound_edit_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(sound_edit_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # M1 : memoire des samples (Reverse, samples remplaces) : sample_memory_tests
    juce_add_console_app(sample_memory_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Sample Memory Tests")
    target_sources(sample_memory_tests PRIVATE tests/sample_memory_test.cpp)
    target_compile_definitions(sample_memory_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(sample_memory_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # RC3 : plusieurs entrees MIDI (appareil, horloge) : midi_in_tests
    juce_add_console_app(midi_in_tests PLUGINHOST_AU TRUE PRODUCT_NAME "MIDI In Tests")
    target_sources(midi_in_tests PRIVATE tests/midi_in_test.cpp)
    target_compile_definitions(midi_in_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(midi_in_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # RC4b3 : plugin qui ne s'ouvre pas : l'emplacement est vide : plugin_replace_tests
    juce_add_console_app(plugin_replace_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Plugin Replace Tests")
    target_sources(plugin_replace_tests PRIVATE tests/plugin_replace_test.cpp)
    target_compile_definitions(plugin_replace_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(plugin_replace_tests
        PRIVATE juce::juce_audio_processors juce::juce_events
        PUBLIC juce::juce_recommended_config_flags)
    # P1a : fermeture, frequence sans recreer, banc d'essai : plugin_life_tests
    juce_add_console_app(plugin_life_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Plugin Life Tests")
    target_sources(plugin_life_tests PRIVATE tests/plugin_life_test.cpp)
    target_compile_definitions(plugin_life_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(plugin_life_tests
        PRIVATE juce::juce_audio_processors juce::juce_events
        PUBLIC juce::juce_recommended_config_flags)
    # P3a : assistants (un processus par plugin), memoire partagee, mesure : process_link_tests
    juce_add_console_app(process_link_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Process Link Tests")
    target_sources(process_link_tests PRIVATE tests/process_link_test.cpp)
    target_compile_definitions(process_link_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(process_link_tests
        PRIVATE juce::juce_audio_processors juce::juce_events
        PUBLIC juce::juce_recommended_config_flags)
    # P3b : un instrument dans son processus (faux plugin) : remote_plugin_tests
    juce_add_console_app(remote_plugin_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Remote Plugin Tests")
    target_sources(remote_plugin_tests PRIVATE tests/remote_plugin_test.cpp)
    target_compile_definitions(remote_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(remote_plugin_tests
        PRIVATE juce::juce_audio_processors juce::juce_events
        PUBLIC juce::juce_recommended_config_flags)
    # P2 : tempo, lecture, position donnes aux plugins : play_clock_tests
    juce_add_console_app(play_clock_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Play Clock Tests")
    target_sources(play_clock_tests PRIVATE tests/play_clock_test.cpp)
    target_compile_definitions(play_clock_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(play_clock_tests
        PRIVATE juce::juce_audio_processors juce::juce_events
        PUBLIC juce::juce_recommended_config_flags)
    # V6z : parametres des plugins (lire, changer, « touche » pour LEARN) : plugin_params_tests
    juce_add_console_app(plugin_params_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Plugin Params Tests")
    target_sources(plugin_params_tests PRIVATE tests/plugin_params_test.cpp)
    target_compile_definitions(plugin_params_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(plugin_params_tests
        PRIVATE juce::juce_audio_processors juce::juce_events
        PUBLIC juce::juce_recommended_config_flags)
    # FX1 : effets maison (Compressor, Transient, Filter) : fuzzy_effects_tests [dossier des images]
    juce_add_console_app(fuzzy_effects_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Fuzzy Effects Tests")
    target_sources(fuzzy_effects_tests PRIVATE tests/fuzzy_effects_test.cpp)
    target_compile_definitions(fuzzy_effects_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(fuzzy_effects_tests
        PRIVATE juce::juce_audio_processors juce::juce_events
        PUBLIC juce::juce_recommended_config_flags)
    # PF1 : Live FX, effets de jeu a la fin du master : live_fx_tests
    juce_add_console_app(live_fx_tests PRODUCT_NAME "Live FX Tests")
    target_sources(live_fx_tests PRIVATE tests/live_fx_test.cpp)
    target_compile_definitions(live_fx_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(live_fx_tests PRIVATE juce::juce_core PUBLIC juce::juce_recommended_config_flags)
    # Sons plugins : plugin_tests Plugin.vst3
    juce_add_console_app(plugin_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Plugin Tests")
    target_sources(plugin_tests PRIVATE tests/plugin_test.cpp)
    target_compile_definitions(plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(plugin_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
    # Instruments SFZ / Decent Sampler : instrument_tests fichier.sfz [notes]
    juce_add_console_app(instrument_tests PLUGINHOST_AU TRUE PRODUCT_NAME "Instrument Tests")
    target_sources(instrument_tests PRIVATE tests/instrument_test.cpp)
    target_compile_definitions(instrument_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(instrument_tests
        PRIVATE juce::juce_audio_devices juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_events juce::juce_osc PkgConfig::HIDAPI
        PUBLIC juce::juce_recommended_config_flags)
endif()
