# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(video_writer STATIC
    klv_writer.cpp
    klv_writer.h
    video_writer.cpp
    video_writer.h
)
target_include_directories(video_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(video_writer
    PUBLIC groundseen_klv Qt6::Gui
    PRIVATE ffmpeg groundseen_video groundseen_warnings
)
