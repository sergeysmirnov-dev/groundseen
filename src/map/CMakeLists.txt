# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# A map for any program: it draws tiles, pictures and outlines and knows nothing about drones.
qt_add_library(groundseen_map STATIC)
qt_add_qml_module(groundseen_map
    URI GroundSeen.Map
    OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/qml_modules/GroundSeen/Map
    SOURCES
        image_item.cpp
        image_item.h
    QML_FILES
        BaseMap.qml
        GeoImage.qml
        OutlineEditor.qml
)
# The generated type registration includes our headers by file name only.
target_include_directories(groundseen_map PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(groundseen_map
    PUBLIC Qt6::Quick
    PRIVATE Qt6::Location Qt6::Positioning
)
# Only for our own sources: the code generated from QML does not pass these checks.
set_source_files_properties(image_item.cpp PROPERTIES
    COMPILE_OPTIONS "$<TARGET_PROPERTY:groundseen_warnings,INTERFACE_COMPILE_OPTIONS>")
