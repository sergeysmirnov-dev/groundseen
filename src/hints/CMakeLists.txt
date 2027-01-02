# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# Search for people in pictures: cutting the picture, asking the model and joining what was found.
# Plain C++. Only person_finder.cpp knows the library that runs the model.
add_library(groundseen_hints STATIC
    camera_path.cpp
    camera_path.h
    hint_book.cpp
    hint_book.h
    look_times.cpp
    look_times.h
    people_joiner.h
    person_finder.h
    person_size.cpp
    person_size.h
    picture_shift.cpp
    picture_shift.h
    picture_tiles.cpp
    picture_tiles.h
)
target_include_directories(groundseen_hints PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(groundseen_hints
    PUBLIC groundseen_core groundseen_coverage
    PRIVATE groundseen_warnings
)
if(onnxruntime_FOUND)
    target_sources(groundseen_hints PRIVATE person_finder.cpp)
    target_link_libraries(groundseen_hints PRIVATE onnxruntime::onnxruntime)
    if(WIN32)
        # Next to every program that we build: Windows has an old copy of this library in its own folder.
        add_custom_command(TARGET groundseen_hints POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:onnxruntime::onnxruntime> ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
    endif()
else()
    target_sources(groundseen_hints PRIVATE person_finder_none.cpp)
endif()
