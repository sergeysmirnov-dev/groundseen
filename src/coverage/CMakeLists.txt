# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# Plain C++, like the core: what the camera saw is calculated without a map or a window.
add_library(groundseen_coverage STATIC
    camera_track.cpp
    camera_track.h
    camera_view.cpp
    camera_view.h
    coverage_grid.cpp
    coverage_grid.h
    ground.h
    place_history.cpp
    place_history.h
)
target_include_directories(groundseen_coverage PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(groundseen_coverage
    PUBLIC groundseen_core
    PRIVATE groundseen_warnings
)
