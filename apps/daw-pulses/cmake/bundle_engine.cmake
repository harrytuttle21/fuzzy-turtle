# RC1 : range le moteur audio (et le kit de test) dans l'application. Lance par la cible « engine_in_app »
# du CMakeLists.txt, apres la compilation de l'appli :  cmake -DENGINE_SRC=... -DDEST=... -P bundle_engine.cmake
#   ENGINE_SRC   prototypes/pad-sound ; sa compilation (build/) est reutilisee : rien a refaire si elle est a jour
#   DEST         dossier d'arrivee (Mac : Contents/Helpers)
#   KITS_SRC, KITS_DEST   kits de test
#   JOBS         taches en parallele
set(build "${ENGINE_SRC}/build")
if(NOT EXISTS "${build}/CMakeCache.txt")           # premiere fois : JUCE est telecharge (quelques minutes)
    message(STATUS "Audio engine: first build (JUCE is downloaded, this takes a while)")
    execute_process(COMMAND "${CMAKE_COMMAND}" -S "${ENGINE_SRC}" -B "${build}" -DCMAKE_BUILD_TYPE=Release RESULT_VARIABLE bad)
    if(bad)
        message(FATAL_ERROR "Audio engine: configuration failed (see above)")
    endif()
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --target fuzzy_pad_sound -j ${JOBS} RESULT_VARIABLE bad)
if(bad)
    message(FATAL_ERROR "Audio engine: build failed (see above)")
endif()
set(engine "${build}/fuzzy_pad_sound_artefacts/Release/fuzzy_pad_sound")
if(NOT EXISTS "${engine}")
    message(FATAL_ERROR "Audio engine not found after the build: ${engine}")
endif()
# Copie seulement s'il a change, puis renommage d'un coup : un moteur en marche n'est pas abime
set(target "${DEST}/fuzzy_pad_sound")
set(same 1)
if(EXISTS "${target}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${engine}" "${target}" RESULT_VARIABLE same OUTPUT_QUIET ERROR_QUIET)
endif()
if(same)
    file(MAKE_DIRECTORY "${DEST}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E copy "${engine}" "${target}.new" RESULT_VARIABLE bad)
    if(bad)
        message(FATAL_ERROR "Audio engine: cannot copy it to ${DEST}")
    endif()
    file(RENAME "${target}.new" "${target}")
    message(STATUS "Audio engine copied into the app")
endif()
file(GLOB kits LIST_DIRECTORIES true "${KITS_SRC}/Fuzzy *")          # Drums 2c1 : le kit de base et les 6 autres
file(COPY ${kits} DESTINATION "${KITS_DEST}")
file(REMOVE_RECURSE "${KITS_DEST}/Fuzzy Test Kit")                   # R1 (25/12) : il s'appelle maintenant Fuzzy Base Kit
