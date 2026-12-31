# Fuzzy Quick Audio Editor — editeur audio rapide (Qt 6 pour la fenetre, JUCE pour le son). Licence : GPLv3.
#
#   cmake -S apps/audio-editor -B apps/audio-editor/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"      (la premiere fois)
#   cmake --build apps/audio-editor/build -j8 && open "apps/audio-editor/build/Fuzzy Quick Audio Editor.app"
#
# -DFUZZY_EDITOR_TESTS=ON : compile aussi les tests (tests/run.sh). -DFETCHCONTENT_SOURCE_DIR_JUCE=DOSSIER : un JUCE deja la.
cmake_minimum_required(VERSION 3.22)
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp versionLine REGEX "kVersion.. = ")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" appVersion "${versionLine}")
project(FuzzyQuickAudioEditor VERSION ${appVersion} LANGUAGES C CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)

# Le meme JUCE que le moteur de DAW Pulses, sans ses fenetres
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.5
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# LAME, pour exporter en MP3
file(GLOB lameSources ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/third-party/lame/*.c)
add_library(editor_lame STATIC ${lameSources})
target_include_directories(editor_lame PUBLIC ../../libs/third-party/lame)
target_compile_definitions(editor_lame PRIVATE HAVE_CONFIG_H=1)
target_compile_options(editor_lame PRIVATE -w)

# Le son : une bibliotheque a part, sans Qt (audio.h ne montre rien de JUCE)
add_library(editor_audio STATIC src/audio.cpp src/audio.h src/edit.h src/song.h src/desk.h src/alignment.h src/loudness.h src/resample.h src/tagging.h)
target_include_directories(editor_audio SYSTEM PRIVATE ../../libs/fuzzy-audio/include)
target_compile_definitions(editor_audio PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_STANDALONE_APPLICATION=0)
target_link_libraries(editor_audio
    PRIVATE editor_lame juce::juce_audio_basics juce::juce_audio_devices juce::juce_audio_formats juce::juce_events
            juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Tout sauf main.cpp : partage avec les tests. system_stats vient de DAW Pulses (une seule copie)
set(EDITOR_SOURCES
    src/editor_window.cpp src/editor_window.h src/editor_look.cpp src/wave_view.cpp src/wave_view.h src/export_dialog.cpp src/export_dialog.h
    src/audio_dialog.cpp src/audio_dialog.h src/tracks_panel.cpp src/tracks_panel.h src/fx_panel.cpp src/fx_panel.h src/tempo_panel.cpp src/tempo_panel.h src/rescue.cpp src/rescue.h src/project_file.cpp src/project_file.h src/job.h src/style.h src/tool_icons.h src/version.cpp src/version.h resources/icons.qrc
    ../daw-pulses/src/system_stats.cpp ../daw-pulses/src/system_stats.h)
set(EDITOR_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-ui/include ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-audio/include)

qt_add_executable(fuzzy-audio-editor MACOSX_BUNDLE src/main.cpp ${EDITOR_SOURCES})
set_target_properties(fuzzy-audio-editor PROPERTIES
    AUTOMOC ON AUTORCC ON
    OUTPUT_NAME "Fuzzy Quick Audio Editor"
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME "Fuzzy Quick Audio Editor"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.fuzzyturtle.quickaudioeditor"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
target_include_directories(fuzzy-audio-editor PRIVATE ${EDITOR_INCLUDES})
target_link_libraries(fuzzy-audio-editor PRIVATE editor_audio Qt6::Widgets)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(fuzzy-audio-editor PRIVATE -Wall -Wextra)
endif()
if(APPLE)
    target_sources(fuzzy-audio-editor PRIVATE resources/editor.icns)
    set_source_files_properties(resources/editor.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(fuzzy-audio-editor PROPERTIES MACOSX_BUNDLE_ICON_FILE editor.icns)
endif()

option(FUZZY_EDITOR_TESTS "Compiler les tests de l'editeur" OFF)
if(FUZZY_EDITOR_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(editor_test tests/editor_test.cpp ${EDITOR_SOURCES})
    set_target_properties(editor_test PROPERTIES AUTOMOC ON AUTORCC ON)
    target_include_directories(editor_test PRIVATE ${EDITOR_INCLUDES} src)
    target_link_libraries(editor_test PRIVATE editor_audio Qt6::Widgets Qt6::Test)
endif()
