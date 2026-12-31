# Fuzzy Hub — le tableau de bord de la suite (Qt 6). Licence : GPLv3.
#
#   cmake -S apps/hub -B apps/hub/build -DCMAKE_PREFIX_PATH="$(brew --prefix)"      (la premiere fois)
#   cmake --build apps/hub/build -j8 && open "apps/hub/build/Fuzzy Hub.app"
#
# -DFUZZY_HUB_TESTS=ON : compile aussi les tests (tests/run.sh).
cmake_minimum_required(VERSION 3.22)
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp versionLine REGEX "kVersion.. = ")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" appVersion "${versionLine}")
project(FuzzyHub VERSION ${appVersion} LANGUAGES CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)

# Tout sauf main.cpp : partage avec les tests. system_stats et osc viennent de DAW Pulses (une seule copie)
set(HUB_SOURCES
    src/apps.cpp src/apps.h src/hub_window.cpp src/hub_window.h src/settings_dialog.cpp src/settings_dialog.h src/style.h
    src/daw_link.cpp src/daw_link.h src/version.cpp src/version.h resources/icons.qrc
    ../daw-pulses/src/osc.cpp ../daw-pulses/src/osc.h
    ../daw-pulses/src/system_stats.cpp ../daw-pulses/src/system_stats.h)
set(HUB_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../libs/fuzzy-ui/include)

qt_add_executable(fuzzy-hub MACOSX_BUNDLE src/main.cpp ${HUB_SOURCES})
set_target_properties(fuzzy-hub PROPERTIES
    OUTPUT_NAME "Fuzzy Hub"
    MACOSX_BUNDLE_BUNDLE_NAME "Fuzzy Hub"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.fuzzyturtle.hub"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
target_include_directories(fuzzy-hub PRIVATE ${HUB_INCLUDES})
target_link_libraries(fuzzy-hub PRIVATE Qt6::Widgets Qt6::Network)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(fuzzy-hub PRIVATE -Wall -Wextra)
endif()
if(APPLE)
    target_sources(fuzzy-hub PRIVATE resources/hub.icns)
    set_source_files_properties(resources/hub.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(fuzzy-hub PROPERTIES MACOSX_BUNDLE_ICON_FILE hub.icns)
endif()

option(FUZZY_HUB_TESTS "Compiler les tests du Hub" OFF)
if(FUZZY_HUB_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(hub_test tests/hub_test.cpp ${HUB_SOURCES})
    target_include_directories(hub_test PRIVATE ${HUB_INCLUDES} src)
    target_link_libraries(hub_test PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)
endif()
