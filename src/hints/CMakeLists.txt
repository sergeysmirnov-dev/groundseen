# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# What happens around the search for people in pictures: cutting the picture and joining what was
# found in it. Plain C++, the search itself is not here.
add_library(groundseen_hints STATIC
    hint_places.cpp
    hint_places.h
    picture_tiles.cpp
    picture_tiles.h
)
target_include_directories(groundseen_hints PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(groundseen_hints
    PUBLIC groundseen_core groundseen_coverage
    PRIVATE groundseen_warnings
)
