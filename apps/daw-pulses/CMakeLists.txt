# Fuzzy John DAW Pulses — application Qt 6 (premier squelette)
# Licence : GPLv3.
#
# Utilise :
#   - libs/fuzzy-control  : la Maschine MK3 / Maschine+ (pads, lumieres, ecrans)
#   - prototypes/pad-sound : le moteur audio JUCE (programme a part, pilote en OSC), range dans l'appli (RC1)
cmake_minimum_required(VERSION 3.22)
# Le numero de version est ecrit dans src/version.cpp (About) ; ici, il sert au paquet Mac
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp versionLine REGEX "kVersion.. = ")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" appVersion "${versionLine}")
project(FuzzyDawPulses VERSION ${appVersion} LANGUAGES CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)                 # images de l'interface (resources/resources.qrc)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)   # Mac : brew install qt

# La bibliotheque de la Maschine, compilee avec l'app (ses outils de test ne sont pas compiles)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-control
                 ${CMAKE_CURRENT_BINARY_DIR}/fuzzy-control EXCLUDE_FROM_ALL)

qt_add_executable(fuzzy-daw-pulses MACOSX_BUNDLE
    src/main.cpp
    resources/resources.qrc
    src/main_window.cpp src/main_window.h src/main_window_local.h
    # etape O3 : main_window.cpp decoupe par themes (parties de MainWindow)
    src/mw_preferences.cpp src/mw_project.cpp src/mw_maschine.cpp src/mw_maschine_modes.cpp src/mw_maschine_file.cpp src/mw_maschine_setlist.cpp src/mw_missing.cpp src/mw_plugins.cpp src/mw_outputs.cpp src/mw_project_plugins.cpp src/mw_process_test.cpp src/mw_notes.cpp src/mw_setlist.cpp src/mw_rename.cpp src/setlist.cpp src/setlist.h src/setlist_view.cpp src/setlist_view.h src/mw_maschine_mixer.cpp src/mw_maschine_grid.cpp src/mw_maschine_tracker.cpp src/mw_maschine_fx.cpp src/mw_maschine_scenefx.cpp src/mw_maschine_meters.cpp src/mw_maschine_browser.cpp src/mw_maschine_plugin.cpp src/mw_maschine_params.cpp src/mw_maschine_keys.cpp
    src/mw_midi_groups.cpp src/mw_maschine_settings.cpp src/mw_drums.cpp src/mw_drum_styles.cpp src/mw_drum_roles.cpp src/mw_drum_kits.cpp src/mw_drum_sounds.cpp src/mw_drum_files.cpp src/mw_pc_pads.cpp src/mw_transpose.cpp src/transpose_dialog.cpp src/transpose_dialog.h src/mw_help.cpp src/mw_keyboard.cpp
    src/mw_piano_roll.cpp src/mw_sounds.cpp src/mw_tracker.cpp src/mw_scenes_song.cpp src/mw_arp.cpp
    src/engine_link.cpp src/engine_link.h
    src/plugins.cpp src/plugins.h src/crash_report.cpp src/crash_report.h src/plugin_tester.cpp src/plugin_tester.h
    src/maschine_link.cpp src/maschine_link.h
    src/transport.cpp src/transport.h
    src/pad_grid.cpp src/pad_grid.h
    src/piano_keys.cpp src/piano_keys.h
    src/osc.cpp src/osc.h src/app_link.cpp src/app_link.h
    src/system_stats.cpp src/system_stats.h
    src/mixer_view.cpp src/mixer_view.h src/mixer_fx.cpp
    src/multi_view.cpp src/multi_view.h src/multi_tab.cpp src/export_audio.cpp src/note_repeat.cpp src/note_repeat.h
    src/sequencer.cpp src/sequencer.h
    src/pattern_view.cpp src/pattern_view.h
    src/tracker_view.cpp src/tracker_view.h
    src/step_view.cpp src/step_view.h
    src/drums_view.cpp src/drums_view.h
    src/drum_styles.cpp src/drum_styles.h src/drum_file.cpp src/drum_file.h
    src/dock_title_bar.cpp src/dock_title_bar.h
    src/pattern_bar.cpp src/pattern_bar.h
    src/scene_view.cpp src/scene_view.h
    src/scene_grid_view.cpp src/scene_grid_view.h
    src/palette_view.cpp src/palette_view.h
    src/song_view.cpp src/song_view.h src/song_columns.cpp
    src/project.cpp src/project.h
    src/loop_dialog.cpp src/loop_dialog.h
    src/piano_roll.cpp src/piano_roll.h
    src/generate_dialog.cpp src/generate_dialog.h
    src/midi_import.cpp src/midi_import.h
    src/keyboard_view.cpp src/keyboard_view.h src/chord_field.h src/elided_label.h src/pattern_list.cpp src/pattern_list.h src/live_notes.cpp src/live_notes.h src/live_fx.cpp src/live_fx.h src/song_audio.cpp src/mw_song_audio.cpp src/mw_tracks.cpp src/mw_song_end.cpp src/mw_buses.cpp src/mw_disk.cpp src/mw_convert.cpp src/mw_sound_edit.cpp src/mw_stretch_all.cpp src/mw_save_copies.cpp src/audio_main.cpp src/send_panel.cpp src/send_panel.h src/version.cpp src/version.h src/audio_blocks.h src/track_header.cpp src/track_header.h src/wave_loader.cpp src/wave_loader.h src/music_tables.h
    src/arp_view.cpp src/arp_view.h
    src/note_dialog.cpp src/note_dialog.h
    src/scale_menu.cpp src/scale_menu.h
    src/settings_dialog.cpp src/settings_dialog.h
    src/session.h)

set_target_properties(fuzzy-daw-pulses PROPERTIES
    OUTPUT_NAME "Fuzzy DAW Pulses"
    MACOSX_BUNDLE_BUNDLE_NAME "Fuzzy DAW Pulses"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.fuzzyturtle.dawpulses"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})

target_link_libraries(fuzzy-daw-pulses PRIVATE Qt6::Widgets Qt6::Network fuzzy_control)
# O1 : en-tetes communs avec le moteur (instrument_format.h, une seule copie)
target_include_directories(fuzzy-daw-pulses PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-core/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-audio/include)   # FX1 : la liste des effets maison
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(fuzzy-daw-pulses PRIVATE -Wall -Wextra)
endif()

# RC1 : le moteur audio est compile avec l'appli puis range dedans (Mac : Contents/Helpers) ; l'appli peut
# donc etre deplacee. Il reste un programme a part : un plugin qui plante ne ferme pas l'appli.
# -DFUZZY_BUNDLE_ENGINE=OFF : l'appli seule (elle cherche alors le moteur dans le depot).
option(FUZZY_BUNDLE_ENGINE "Compiler le moteur audio et le ranger dans l'application" ON)
if(FUZZY_BUNDLE_ENGINE)
    include(ProcessorCount)
    ProcessorCount(FUZZY_JOBS)
    if(FUZZY_JOBS LESS 1)
        set(FUZZY_JOBS 2)
    endif()
    if(APPLE)
        set(helpers "$<TARGET_BUNDLE_CONTENT_DIR:fuzzy-daw-pulses>/Helpers")
        set(kits "$<TARGET_BUNDLE_CONTENT_DIR:fuzzy-daw-pulses>/Resources/kits")
    else()
        set(helpers "$<TARGET_FILE_DIR:fuzzy-daw-pulses>/helpers")
        set(kits "$<TARGET_FILE_DIR:fuzzy-daw-pulses>/kits")
    endif()
    # (sans MAKEFLAGS : le moteur a son propre outil de compilation, make ou ninja)
    add_custom_target(engine_in_app ALL
        COMMAND ${CMAKE_COMMAND} -E env --unset=MAKEFLAGS --unset=MFLAGS --unset=MAKELEVEL
                ${CMAKE_COMMAND} -DENGINE_SRC=${CMAKE_CURRENT_SOURCE_DIR}/../../prototypes/pad-sound "-DDEST=${helpers}"
                -DKITS_SRC=${CMAKE_CURRENT_SOURCE_DIR}/../../prototypes/kits "-DKITS_DEST=${kits}" -DJOBS=${FUZZY_JOBS}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_engine.cmake
        COMMENT "Audio engine" VERBATIM)
    add_dependencies(engine_in_app fuzzy-daw-pulses)
endif()

# Logo (About et icone) si resources/logo.png existe
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/logo.png)
    target_sources(fuzzy-daw-pulses PRIVATE resources/logo.qrc)
    target_compile_definitions(fuzzy-daw-pulses PRIVATE FUZZY_HAS_LOGO)
endif()
# Icone du paquet Mac (Finder, Dock), faite a partir du logo SVG
if(APPLE AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/logo.icns)
    target_sources(fuzzy-daw-pulses PRIVATE resources/logo.icns)
    set_source_files_properties(resources/logo.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(fuzzy-daw-pulses PROPERTIES MACOSX_BUNDLE_ICON_FILE logo.icns)
endif()
