# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(groundseen_sources STATIC
    packet_reader.cpp
    packet_reader.h
    srt_reader.cpp
    srt_reader.h
    tlog_reader.cpp
    tlog_reader.h
    udp_link.cpp
    udp_link.h
)
target_include_directories(groundseen_sources PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(groundseen_sources
    PUBLIC groundseen_mavlink mavlink_headers Qt6::Network
    PRIVATE groundseen_warnings
)
