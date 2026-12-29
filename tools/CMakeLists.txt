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

# Only for a demonstration, so it is built on request: cmake --build --preset local-release --target make_video
qt_add_executable(make_video EXCLUDE_FROM_ALL make_video.cpp)
target_link_libraries(make_video PRIVATE groundseen_models video_writer groundseen_warnings)

qt_add_executable(measure_hints EXCLUDE_FROM_ALL measure_hints.cpp)
target_link_libraries(measure_hints PRIVATE groundseen_hints Qt6::Gui groundseen_warnings)
