# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(groundseen_analysis STATIC
    flight_analysis.cpp
    flight_analysis.h
    flight_event.h
    route_check.cpp
    route_check.h
    route_clearance.cpp
    route_clearance.h
    rules.cpp
    rules.h
    track_coloring.cpp
    track_coloring.h
)
target_include_directories(groundseen_analysis PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(groundseen_analysis
    PUBLIC groundseen_core
    PRIVATE groundseen_warnings
)
