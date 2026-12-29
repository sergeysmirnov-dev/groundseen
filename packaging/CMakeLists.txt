# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# Archive with everything needed to run on another computer:
# cmake --build --preset windows-release --target package

install(TARGETS groundseen RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

qt_generate_deploy_qml_app_script(
    TARGET groundseen
    OUTPUT_SCRIPT deploy_script
    NO_COMPILER_RUNTIME
    # Plugins for sensors, debugging and network state are not used. Direct3D comes with Windows.
    DEPLOY_TOOL_OPTIONS
        # By default the tool looks for QML imports only next to main.cpp.
        --qmldir ${PROJECT_SOURCE_DIR}/qml --qmldir ${PROJECT_SOURCE_DIR}/src/map
        --qmldir ${PROJECT_SOURCE_DIR}/src/video
        --skip-plugin-types generic,networkinformation,position,qmltooling
        --translations en,ru
        --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler
)
install(SCRIPT ${deploy_script})

# The Visual C++ runtime next to the program: nothing has to be installed first.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
include(InstallRequiredSystemLibraries)

configure_file(README.txt.in README.txt @ONLY NEWLINE_STYLE CRLF)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/README.txt
    ${PROJECT_SOURCE_DIR}/tests/data/survey_flight.tlog
    DESTINATION .)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE DESTINATION licenses RENAME GPL-3.0.txt)
install(FILES LGPL-3.0.txt DESTINATION licenses)
install(FILES ${PROJECT_SOURCE_DIR}/third_party/ffmpeg/COPYING.LGPLv2.1 DESTINATION licenses RENAME LGPL-2.1.txt)
install(FILES ${PROJECT_SOURCE_DIR}/third_party/mavlink/LICENSE DESTINATION licenses RENAME MAVLink-MIT.txt)
foreach(module qtbase qtdeclarative qtlocation qtmultimedia qtpositioning qtsvg)
    install(FILES ${QT6_INSTALL_PREFIX}/sbom/${module}-${Qt6_VERSION}.spdx DESTINATION licenses/qt)
endforeach()

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME GroundSeen)
set(CPACK_PACKAGE_FILE_NAME GroundSeen-${PROJECT_VERSION}-windows-x64)
set(CPACK_PACKAGE_CHECKSUM SHA256)
include(CPack)
