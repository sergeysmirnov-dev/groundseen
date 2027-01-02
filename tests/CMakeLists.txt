# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# Usage: groundseen_add_test(<name> [libraries...])
function(groundseen_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test groundseen_warnings ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
    if(WIN32)
        # Let ctest find the Qt DLLs without changing the system PATH, and make Qt
        # print results even when there is no console, so that ctest can show them.
        set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>;QT_FORCE_STDERR_LOGGING=set:1")
    endif()
endfunction()

groundseen_add_test(tst_time_range groundseen_core)
groundseen_add_test(tst_flight_store groundseen_core)
groundseen_add_test(tst_elevation groundseen_core)
groundseen_add_test(tst_flight_summary groundseen_core)
groundseen_add_test(tst_analysis groundseen_analysis)
groundseen_add_test(tst_route_check groundseen_analysis)
groundseen_add_test(tst_route_clearance groundseen_analysis)
groundseen_add_test(tst_camera_view groundseen_coverage)
groundseen_add_test(tst_coverage groundseen_coverage)
groundseen_add_test(tst_site_route groundseen_coverage)
groundseen_add_test(tst_hints groundseen_hints)
groundseen_add_test(tst_person_finder groundseen_hints Qt6::Gui)
groundseen_add_test(tst_track_coloring groundseen_analysis)
groundseen_add_test(tst_link_quality groundseen_core)
groundseen_add_test(tst_chart_series groundseen_core)
groundseen_add_test(tst_message_decoder groundseen_mavlink)
groundseen_add_test(tst_commands groundseen_mavlink)
groundseen_add_test(tst_plan_transfer groundseen_mavlink)

groundseen_add_test(tst_tlog_reader groundseen_sources)
groundseen_add_test(tst_packet_stream groundseen_sources)
groundseen_add_test(tst_srt_reader groundseen_sources)
groundseen_add_test(tst_udp_link groundseen_sources)
groundseen_add_test(tst_klv groundseen_klv groundseen_coverage video_writer)
groundseen_add_test(tst_video_file groundseen_video video_writer)
groundseen_add_test(tst_video_player groundseen_video video_writer)
groundseen_add_test(tst_live_video groundseen_video video_writer Qt6::Network)
groundseen_add_test(tst_event_text groundseen_models)
groundseen_add_test(tst_language groundseen_models)
groundseen_add_test(tst_flight_replay groundseen_models)
groundseen_add_test(tst_flight_alerts groundseen_models)
groundseen_add_test(tst_flight_report groundseen_models)
groundseen_add_test(tst_flight_notes groundseen_models)
groundseen_add_test(tst_flight_plan groundseen_models)
groundseen_add_test(tst_flight_video groundseen_models video_writer Qt6::Network)
groundseen_add_test(tst_picture_export groundseen_models video_writer)
groundseen_add_test(tst_hint_search groundseen_models video_writer Qt6::Network)
groundseen_add_test(tst_hint_signs groundseen_models)
groundseen_add_test(tst_recording_space groundseen_models)
groundseen_add_test(tst_ground_reader groundseen_models)
groundseen_add_test(tst_coverage_check groundseen_models)
groundseen_add_test(tst_added_flights groundseen_models)
groundseen_add_test(tst_map_options groundseen_models)
groundseen_add_test(tst_live_link groundseen_models)
groundseen_add_test(tst_drone_commands groundseen_models)
groundseen_add_test(tst_plan_comparison groundseen_models)
groundseen_add_test(tst_route_heights groundseen_models)
groundseen_add_test(tst_plan_exchange groundseen_models)
groundseen_add_test(tst_plan_files groundseen_models)
groundseen_add_test(tst_review_screen
    Qt6::QuickTest groundseen_models groundseen_mapplugin groundseen_modelsplugin groundseen_uiplugin
    groundseen_videoplugin video_writer Qt6::Network Qt6::Quick)
target_compile_definitions(tst_review_screen PRIVATE
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/ui")
# A real window could lose keyboard focus to another program during the test.
set_property(TEST tst_review_screen tst_flight_report APPEND PROPERTY
    ENVIRONMENT_MODIFICATION "QT_QPA_PLATFORM=set:offscreen")
if(WIN32)
    # The offscreen platform does not look for the system fonts by itself.
    file(TO_CMAKE_PATH "$ENV{WINDIR}/Fonts" font_dir)
    set_property(TEST tst_review_screen tst_flight_report APPEND PROPERTY
        ENVIRONMENT_MODIFICATION "QT_QPA_FONTDIR=set:${font_dir}")
endif()

foreach(name tst_tlog_reader tst_person_finder tst_hint_search tst_video_file tst_flight_video tst_flight_replay tst_flight_report tst_flight_notes tst_coverage_check
        tst_added_flights tst_map_options tst_live_link tst_flight_alerts tst_plan_comparison tst_plan_files tst_route_heights
        tst_review_screen)
    target_compile_definitions(${name} PRIVATE
        GROUNDSEEN_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
endforeach()
