# Fuzzy VJing Player — melange de videos en direct (Qt 6 pour la fenetre et l'image, FFmpeg pour lire les videos). Licence : GPLv3.
#
#   cmake -S apps/vjing-player -B apps/vjing-player/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"      (la premiere fois : quelques minutes)
#   cmake --build apps/vjing-player/build -j8 && open "apps/vjing-player/build/Fuzzy VJing Player.app"
#
# La premiere fois, cmake/get_ffmpeg.sh fabrique un petit FFmpeg dans le dossier de compilation. -DFUZZY_FFMPEG=DOSSIER : un FFmpeg deja fait par lui.
# -DFUZZY_VJING_TESTS=ON : compile aussi les tests (tests/run.sh).
cmake_minimum_required(VERSION 3.22)
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp versionLine REGEX "kVersion.. = ")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" appVersion "${versionLine}")
project(FuzzyVJingPlayer VERSION ${appVersion} LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)                                   # les webcams (src/camera_mac.mm)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
find_package(Qt6 6.7 REQUIRED COMPONENTS Gui Widgets)
set(QT_NO_PRIVATE_MODULE_WARNING ON)                          # voulu : QRhi ; l'appli est donc liee a cette version de Qt (README)
find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate)          # a demander a part depuis Qt 6.10 ; avant, il vient avec Gui
find_package(Threads REQUIRED)

# FFmpeg : seulement ce qu'il faut pour lire des videos, dans l'appli elle-meme
set(FUZZY_FFMPEG "${CMAKE_CURRENT_BINARY_DIR}/ffmpeg" CACHE PATH "FFmpeg fait par cmake/get_ffmpeg.sh")
message(STATUS "FFmpeg: ${FUZZY_FFMPEG} (a few minutes the first time)")
execute_process(COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/cmake/get_ffmpeg.sh ${FUZZY_FFMPEG} RESULT_VARIABLE ffmpegFailed)
if(ffmpegFailed)
    message(FATAL_ERROR "FFmpeg could not be made, see above")
endif()
add_library(vj_ffmpeg INTERFACE)
target_include_directories(vj_ffmpeg SYSTEM INTERFACE ${FUZZY_FFMPEG}/include)
foreach(lib avformat avcodec swscale avutil)                  # dans cet ordre : chacune a besoin des suivantes
    target_link_libraries(vj_ffmpeg INTERFACE ${FUZZY_FFMPEG}/lib/lib${lib}.a)
endforeach()
foreach(lib avformat avcodec swscale avutil)                  # et ce qu'elles demandent au systeme
    file(STRINGS ${FUZZY_FFMPEG}/lib/pkgconfig/lib${lib}.pc lines REGEX "^Libs(\\.private)?:")
    foreach(line ${lines})
        string(REGEX REPLACE "^Libs[^:]*:" "" line "${line}")
        string(REGEX REPLACE "-framework +" "-framework;" line "${line}")
        string(REGEX REPLACE "-L[^ ]+|-l(av|sw)[a-z]+" "" line "${line}")
        string(REGEX REPLACE "-framework;([A-Za-z]+)" "-Wl,-framework,\\1" line "${line}")
        separate_arguments(line)
        target_link_libraries(vj_ffmpeg INTERFACE ${line})
    endforeach()
endforeach()

# Ableton Link (GPLv2 ou plus recente) : des en-tetes seulement, telechargees une fois dans le dossier de compilation
include(FetchContent)
FetchContent_Declare(ableton_link GIT_REPOSITORY https://github.com/Ableton/link.git GIT_TAG Link-4.1.1 GIT_SHALLOW TRUE
    GIT_SUBMODULES modules/asio-standalone UPDATE_DISCONNECTED TRUE SOURCE_SUBDIR only-headers)          # rien a compiler la-dedans
FetchContent_MakeAvailable(ableton_link)
add_library(vj_link INTERFACE)
target_include_directories(vj_link SYSTEM INTERFACE ${ableton_link_SOURCE_DIR}/include ${ableton_link_SOURCE_DIR}/modules/asio-standalone/asio/include)
if(APPLE)
    target_compile_definitions(vj_link INTERFACE LINK_PLATFORM_UNIX=1 LINK_PLATFORM_MACOSX=1)
else()
    target_compile_definitions(vj_link INTERFACE LINK_PLATFORM_UNIX=1 LINK_PLATFORM_LINUX=1)
    target_link_libraries(vj_link INTERFACE atomic)
endif()

# Lire les videos et dessiner : sans fenetre ni bouton
set(VJ_SOURCES
    src/tempo_link.cpp src/tempo_link.h src/endurance.cpp src/endurance.h src/vj_endurance.cpp src/camera.h src/cameras.cpp src/cameras.h src/vj_camera.cpp src/decoder.cpp src/decoder.h src/player.cpp src/player.h src/beat.h src/pace.h src/midi.cpp src/midi.h src/midi_dialog.cpp src/midi_dialog.h src/vj_midi.cpp src/vj_live.cpp src/vj_shapes.cpp src/effect_names.h src/shape.cpp src/shape.h src/shape_panel.cpp src/shape_panel.h src/title.cpp src/title.h src/title_panel.cpp src/title_panel.h src/maschine.cpp src/maschine.h src/vj_maschine.cpp
    ../../libs/third-party/rtmidi/RtMidi.cpp ../../libs/third-party/rtmidi/RtMidi.h src/engine.cpp src/engine.h src/optimize.cpp src/optimize.h src/bank.cpp src/bank.h src/project.cpp src/project.h
    src/output.cpp src/output.h src/output_dialog.cpp src/output_dialog.h src/views.cpp src/views.h src/vj_window.cpp src/vj_window.h
    src/style.h src/version.cpp src/version.h resources/vjing.qrc
    ../daw-pulses/src/system_stats.cpp ../daw-pulses/src/system_stats.h)
set(VJ_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-ui/include)
set(VJ_LIBS vj_ffmpeg vj_link Qt6::Widgets Qt6::GuiPrivate Threads::Threads)
# MIDI : CoreMIDI sur Mac, ALSA sous Linux (sans lui, l'appli marche mais n'ecoute aucun controleur)
set(midiSource ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/third-party/rtmidi/RtMidi.cpp)
set_source_files_properties(${midiSource} PROPERTIES SKIP_AUTOMOC ON COMPILE_OPTIONS "-w")
if(APPLE)
    list(APPEND VJ_LIBS objc "-framework CoreMIDI" "-framework CoreAudio" "-framework CoreFoundation")
    set_source_files_properties(${midiSource} PROPERTIES COMPILE_DEFINITIONS __MACOSX_CORE__)
    list(APPEND VJ_SOURCES src/camera_mac.mm)
    list(APPEND VJ_LIBS "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework Foundation")
    set_source_files_properties(src/camera_mac.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc SKIP_AUTOMOC ON)
else()
    list(APPEND VJ_SOURCES src/camera_linux.cpp src/camera_linux.h)
    find_package(ALSA)
    if(ALSA_FOUND)
        list(APPEND VJ_LIBS ALSA::ALSA)
        set_source_files_properties(${midiSource} PROPERTIES COMPILE_DEFINITIONS __LINUX_ALSA__)
    else()
        message(WARNING "ALSA was not found: this build cannot listen to MIDI controllers (Ubuntu: libasound2-dev)")
    endif()
endif()

# La Maschine : la meme bibliotheque que DAW Pulses. Elle demande libusb et hidapi (brew install libusb hidapi pkgconf)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-control ${CMAKE_CURRENT_BINARY_DIR}/fuzzy-control EXCLUDE_FROM_ALL)
list(APPEND VJ_LIBS fuzzy_control)

qt_add_executable(fuzzy-vjing-player MACOSX_BUNDLE src/main.cpp ${VJ_SOURCES})
set_target_properties(fuzzy-vjing-player PROPERTIES
    AUTOMOC ON AUTORCC ON
    OUTPUT_NAME "Fuzzy VJing Player"
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME "Fuzzy VJing Player"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.fuzzyturtle.vjingplayer"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
target_include_directories(fuzzy-vjing-player PRIVATE ${VJ_INCLUDES})
target_link_libraries(fuzzy-vjing-player PRIVATE ${VJ_LIBS})
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(fuzzy-vjing-player PRIVATE -Wall -Wextra)
endif()
if(APPLE)
    target_sources(fuzzy-vjing-player PRIVATE resources/vjing.icns)
    set_source_files_properties(resources/vjing.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(fuzzy-vjing-player PROPERTIES MACOSX_BUNDLE_ICON_FILE vjing.icns)
endif()

option(FUZZY_VJING_TESTS "Compiler les tests du VJing Player" OFF)
if(FUZZY_VJING_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(vj_test tests/vj_test.cpp ${VJ_SOURCES})
    set_target_properties(vj_test PROPERTIES AUTOMOC ON AUTORCC ON)
    target_include_directories(vj_test PRIVATE ${VJ_INCLUDES} src)
    target_compile_definitions(vj_test PRIVATE CLIPS="${CMAKE_CURRENT_SOURCE_DIR}/tests/clips")
    target_link_libraries(vj_test PRIVATE ${VJ_LIBS} Qt6::Test)
endif()
