# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(groundseen_mavlink STATIC
    command_runner.cpp
    command_runner.h
    commands.cpp
    commands.h
    flight_mode.cpp
    flight_mode.h
    message_decoder.cpp
    message_decoder.h
    plan_items.cpp
    plan_items.h
    plan_transfer.cpp
    plan_transfer.h
    recorded_routes.cpp
    recorded_routes.h
    station.h
)
target_include_directories(groundseen_mavlink PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(groundseen_mavlink
    PUBLIC groundseen_core mavlink_headers
    PRIVATE groundseen_warnings
)
