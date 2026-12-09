# Fuzzy John DAW Pulses — application Qt 6 (premier squelette)
# Licence : GPLv3.
#
# Utilise :
#   - libs/fuzzy-control  : la Maschine MK3 / Maschine+ (pads, lumieres, ecrans)
#   - prototypes/pad-sound : le moteur audio JUCE (programme a part, pilote en OSC)
cmake_minimum_required(VERSION 3.22)
project(FuzzyDawPulses VERSION 0.2.0 LANGUAGES CXX)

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
    src/mw_preferences.cpp src/mw_project.cpp src/mw_maschine.cpp src/mw_keyboard.cpp
    src/mw_piano_roll.cpp src/mw_sounds.cpp src/mw_tracker.cpp src/mw_scenes_song.cpp src/mw_arp.cpp
    src/engine_link.cpp src/engine_link.h
    src/plugins.cpp src/plugins.h
    src/maschine_link.cpp src/maschine_link.h
    src/transport.cpp src/transport.h
    src/pad_grid.cpp src/pad_grid.h
    src/piano_keys.cpp src/piano_keys.h
    src/osc.cpp src/osc.h
    src/system_stats.cpp src/system_stats.h
    src/mixer_view.cpp src/mixer_view.h src/mixer_fx.cpp
    src/multi_view.cpp src/multi_view.h src/multi_tab.cpp src/export_audio.cpp src/note_repeat.cpp src/note_repeat.h
    src/sequencer.cpp src/sequencer.h
    src/pattern_view.cpp src/pattern_view.h
    src/tracker_view.cpp src/tracker_view.h
    src/step_view.cpp src/step_view.h
    src/pattern_bar.cpp src/pattern_bar.h
    src/scene_view.cpp src/scene_view.h
    src/scene_grid_view.cpp src/scene_grid_view.h
    src/palette_view.cpp src/palette_view.h
    src/song_view.cpp src/song_view.h
    src/project.cpp src/project.h
    src/loop_dialog.cpp src/loop_dialog.h
    src/piano_roll.cpp src/piano_roll.h
    src/generate_dialog.cpp src/generate_dialog.h
    src/midi_import.cpp src/midi_import.h
    src/keyboard_view.cpp src/keyboard_view.h src/music_tables.h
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
target_include_directories(fuzzy-daw-pulses PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-core/include)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(fuzzy-daw-pulses PRIVATE -Wall -Wextra)
endif()

# Version affichee dans About ; logo (About et icone) si resources/logo.png existe
target_compile_definitions(fuzzy-daw-pulses PRIVATE FUZZY_VERSION="${PROJECT_VERSION}")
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
