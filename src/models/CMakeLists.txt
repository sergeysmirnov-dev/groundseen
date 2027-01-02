# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(groundseen_models STATIC)
qt_add_qml_module(groundseen_models
    URI GroundSeen.Models
    OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/qml_modules/GroundSeen/Models
    DEPENDENCIES GroundSeen.Video
    SOURCES
        added_flights.cpp
        added_flights.h
        chart_data.h
        coverage_check.cpp
        coverage_check.h
        coverage_items.h
        drone_commands.cpp
        drone_commands.h
        event_text.cpp
        event_text.h
        flight_alerts.cpp
        flight_alerts.h
        flight_loader.cpp
        flight_loader.h
        flight_notes.cpp
        flight_notes.h
        flight_plan.cpp
        flight_plan.h
        flight_replay.cpp
        flight_replay.h
        flight_report.cpp
        flight_report.h
        flight_video.cpp
        flight_video.h
        geo_file.cpp
        geo_file.h
        ground_reader.cpp
        ground_reader.h
        height_pictures.cpp
        height_pictures.h
        hint_items.h
        hint_lists.h
        hint_search.cpp
        hint_search.h
        hint_signs.cpp
        hint_signs.h
        json_file.cpp
        json_file.h
        language.cpp
        language.h
        live_link.cpp
        live_link.h
        map_options.cpp
        map_options.h
        number_text.h
        photo_tags.cpp
        photo_tags.h
        picture_export.cpp
        picture_export.h
        plan_comparison.cpp
        plan_comparison.h
        plan_exchange.cpp
        plan_exchange.h
        plan_files.cpp
        plan_files.h
        recording_space.cpp
        recording_space.h
        report_writer.cpp
        report_writer.h
        route_heights.cpp
        route_heights.h
        site_route.cpp
        site_route.h
        timeline_items.h
        track_colors.cpp
        track_colors.h
        video_telemetry.cpp
        video_telemetry.h
        watched_video.cpp
        watched_video.h
)
# The generated type registration includes our headers by file name only.
target_include_directories(groundseen_models
    PUBLIC ${PROJECT_SOURCE_DIR}/src
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(groundseen_models
    PUBLIC groundseen_analysis groundseen_core groundseen_coverage groundseen_hints groundseen_klv groundseen_mavlink groundseen_sources
        groundseen_video Qt6::Gui Qt6::Network Qt6::Positioning Qt6::Qml
    PRIVATE groundseen_warnings
)
