# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(groundseen VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Gui LinguistTools Location Multimedia Network
    Positioning Qml Quick QuickTest Test)
qt_standard_project_setup(REQUIRES 6.8)

option(GROUNDSEEN_PERSON_HINTS "Search for people in video. Needs ONNX Runtime, see onnxruntime_DIR" ON)
if(GROUNDSEEN_PERSON_HINTS)
    find_package(onnxruntime 1.32 CONFIG QUIET)
    if(NOT onnxruntime_FOUND)
        message(STATUS "ONNX Runtime is not found: the program will not search for people")
    endif()
    set(GROUNDSEEN_PEOPLE_MODEL "" CACHE FILEPATH
        "Model that finds people, to put next to the program. Without it the user chooses a file")
endif()

# Link to this target to compile our own code with warnings enabled.
add_library(groundseen_warnings INTERFACE)
if(MSVC)
    target_compile_options(groundseen_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(groundseen_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_subdirectory(third_party)
add_subdirectory(src/core)
add_subdirectory(src/analysis)
add_subdirectory(src/coverage)
add_subdirectory(src/hints)
add_subdirectory(src/klv)
add_subdirectory(src/mavlink)
add_subdirectory(src/sources)
add_subdirectory(src/map)
add_subdirectory(src/video)
add_subdirectory(src/models)
add_subdirectory(qml)
add_subdirectory(src/app)

# After a change of texts build the target "update_translations" and translate the new ones
# in i18n/groundseen_ru.ts. The English file only holds plural forms.
qt_add_translations(groundseen_models
    SOURCE_TARGETS groundseen_models groundseen_map groundseen_ui groundseen_video
    TS_FILES i18n/groundseen_ru.ts
    PLURALS_TS_FILE i18n/groundseen_en.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -locations none -no-obsolete
)

if(WIN32)
    add_subdirectory(packaging)
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tools)
    add_subdirectory(tests)
endif()
