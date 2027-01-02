# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(groundseen_ui STATIC)
set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
file(GLOB icons CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/third_party/lucide/*.svg)
foreach(icon IN LISTS icons)
    cmake_path(GET icon FILENAME name)
    set_source_files_properties(${icon} PROPERTIES QT_RESOURCE_ALIAS icons/${name})
endforeach()
qt_add_qml_module(groundseen_ui
    URI GroundSeen
    # QML tools expect the module directory to be named after the URI.
    OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/qml_modules/GroundSeen
    QML_FILES
        AboutDialog.qml
        ActionRow.qml
        AlertStrip.qml
        CameraPopup.qml
        CommandPanel.qml
        ConnectDialog.qml
        ElevationDialog.qml
        EnableCommandsDialog.qml
        FlyDialog.qml
        CountedItemView.qml
        CountedModel.qml
        CoveragePanel.qml
        DiskStrip.qml
        EventIcon.qml
        FlightMap.qml
        FoldArrow.qml
        HintGroupRow.qml
        HintRow.qml
        HintView.qml
        HintsGroup.qml
        VerdictButton.qml
        VerdictRow.qml
        IconButton.qml
        LimitsDialog.qml
        LineChart.qml
        Main.qml
        MapOptionsPanel.qml
        MapServerDialog.qml
        MarkerDialog.qml
        MarkerSign.qml
        NameDialog.qml
        ObjectsPanel.qml
        OutlineBar.qml
        OverlayPane.qml
        PanelBox.qml
        PanelButton.qml
        PanelGroup.qml
        PanelHeading.qml
        PanelNote.qml
        PanelNumber.qml
        PanelScrollBar.qml
        PanelToolButton.qml
        PicturesDialog.qml
        PlaceCard.qml
        PlanDialog.qml
        PlanPanel.qml
        ReadoutBar.qml
        ReviewScreen.qml
        RowAction.qml
        SidePanel.qml
        SiteRouteDialog.qml
        SteeringPanel.qml
        Stick.qml
        Theme.qml
        Timeline.qml
        TopBar.qml
        TrackLegend.qml
        VideoAddressDialog.qml
        VideoPanel.qml
    RESOURCES ${icons}
    DEPENDENCIES
        TARGET groundseen_map
        TARGET groundseen_models
        TARGET groundseen_video
)
target_link_libraries(groundseen_ui PRIVATE Qt6::Quick Qt6::Location Qt6::Positioning)
