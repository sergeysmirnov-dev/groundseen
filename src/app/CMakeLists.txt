# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_executable(groundseen main.cpp)
set_target_properties(groundseen PROPERTIES WIN32_EXECUTABLE ON)
target_compile_definitions(groundseen PRIVATE GROUNDSEEN_VERSION="${PROJECT_VERSION}")
target_link_libraries(groundseen PRIVATE
    Qt6::Quick
    groundseen_mapplugin
    groundseen_modelsplugin
    groundseen_uiplugin
    groundseen_videoplugin
    groundseen_warnings
)
if(onnxruntime_FOUND AND GROUNDSEEN_PEOPLE_MODEL)
    file(MAKE_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/models)
    file(COPY_FILE ${GROUNDSEEN_PEOPLE_MODEL} ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/models/people.onnx ONLY_IF_DIFFERENT)
endif()
if(WIN32)
    # Icon of the file and of the window, version in the file properties.
    configure_file(groundseen.rc.in groundseen.rc @ONLY)
    target_sources(groundseen PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/groundseen.rc)
    # Nothing else tells the build that a new icon has to be put into the program.
    set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/groundseen.rc PROPERTIES
        OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/groundseen.ico)
endif()
