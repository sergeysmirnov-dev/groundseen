# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# Video for any program: it finds the picture that belongs to a moment and hands out the data tracks of a
# file as they are. It knows nothing about drones.
qt_add_library(groundseen_video STATIC)
qt_add_qml_module(groundseen_video
    URI GroundSeen.Video
    OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/qml_modules/GroundSeen/Video
    SOURCES
        ffmpeg.cpp
        ffmpeg.h
        live_video.cpp
        live_video.h
        stream_recorder.cpp
        stream_recorder.h
        video_file.cpp
        video_file.h
        video_index.cpp
        video_index.h
        video_player.cpp
        video_player.h
)
target_include_directories(groundseen_video
    PUBLIC ${PROJECT_SOURCE_DIR}/src
    # The generated type registration includes our headers by file name only.
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(groundseen_video
    PUBLIC Qt6::Multimedia Qt6::Qml
    PRIVATE ffmpeg groundseen_warnings
)
