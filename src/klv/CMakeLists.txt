# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# Telemetry that cameras write into a video, MISB ST 0601. Gets bytes and knows nothing about files.
add_library(groundseen_klv STATIC
    klv_flight.cpp
    klv_flight.h
    klv_packet.cpp
    klv_packet.h
)
target_link_libraries(groundseen_klv
    PUBLIC groundseen_core
    PRIVATE groundseen_warnings
)
