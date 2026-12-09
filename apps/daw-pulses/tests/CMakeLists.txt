# Fuzzy DAW Pulses — tests (projet a part : le CMakeLists.txt de l'appli ne change pas).
#
#   cmake -S apps/daw-pulses/tests -B apps/daw-pulses/tests/build
#   cmake --build apps/daw-pulses/tests/build -j3
#   apps/daw-pulses/tests/run.sh            (lance tous les tests)
#
# Les sources de l'appli (sauf main.cpp) sont compilees une fois dans « daw_core »,
# puis chaque fichier *_test.cpp devient un petit programme. Licence : GPLv3.
cmake_minimum_required(VERSION 3.22)
project(FuzzyDawPulsesTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)

set(APP ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_subdirectory(${APP}/../../libs/fuzzy-control ${CMAKE_CURRENT_BINARY_DIR}/fuzzy-control EXCLUDE_FROM_ALL)

file(GLOB APP_SOURCES ${APP}/src/*.cpp ${APP}/src/*.h)
list(REMOVE_ITEM APP_SOURCES ${APP}/src/main.cpp)
add_library(daw_core STATIC ${APP_SOURCES})
target_include_directories(daw_core PUBLIC ${APP}/src ${CMAKE_CURRENT_SOURCE_DIR} ${APP}/../../libs/fuzzy-core/include)
target_compile_definitions(daw_core PUBLIC FUZZY_VERSION="test")
target_link_libraries(daw_core PUBLIC Qt6::Widgets Qt6::Network fuzzy_control)

file(GLOB TESTS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
foreach(t ${TESTS})
    get_filename_component(name ${t} NAME_WE)
    add_executable(${name} ${t} ${APP}/resources/resources.qrc)
    target_link_libraries(${name} PRIVATE daw_core)
endforeach()
