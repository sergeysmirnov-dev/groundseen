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

set(PEOPLE_LICENSE "")
if(onnxruntime_FOUND)
    get_target_property(onnxruntime_include onnxruntime::onnxruntime INTERFACE_INCLUDE_DIRECTORIES)
    cmake_path(GET onnxruntime_include PARENT_PATH onnxruntime_folder)
    install(FILES $<TARGET_FILE:onnxruntime::onnxruntime> DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES ${onnxruntime_folder}/LICENSE ${onnxruntime_folder}/ThirdPartyNotices.txt
        DESTINATION licenses/onnxruntime)
    string(APPEND PEOPLE_LICENSE [[


ONNX Runtime, Copyright (C) Microsoft Corporation, MIT license. Text and the
components of other authors: licenses\onnxruntime]])
    if(GROUNDSEEN_PEOPLE_MODEL)
        install(FILES ${GROUNDSEEN_PEOPLE_MODEL} DESTINATION ${CMAKE_INSTALL_BINDIR}/models RENAME people.onnx)
        install(FILES Apache-2.0.txt DESTINATION licenses)
        string(APPEND PEOPLE_LICENSE [[


The model that finds people, bin\models\people.onnx, is RF-DETR Nano,
Copyright (C) 2025 Roboflow, Inc., Apache License 2.0. Text:
licenses\Apache-2.0.txt. Converted to ONNX with 16-bit numbers by onnx-community:
https://huggingface.co/onnx-community/rfdetr_nano-ONNX]])
    endif()
endif()
configure_file(README.txt.in README.txt @ONLY NEWLINE_STYLE CRLF)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/README.txt
    ${PROJECT_SOURCE_DIR}/tests/data/survey_flight.tlog
    DESTINATION .)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE DESTINATION licenses RENAME GPL-3.0.txt)
install(FILES LGPL-3.0.txt DESTINATION licenses)
install(FILES ${PROJECT_SOURCE_DIR}/third_party/ffmpeg/COPYING.LGPLv2.1 DESTINATION licenses RENAME LGPL-2.1.txt)
install(FILES ${PROJECT_SOURCE_DIR}/third_party/mavlink/LICENSE DESTINATION licenses RENAME MAVLink-MIT.txt)
install(FILES ${PROJECT_SOURCE_DIR}/third_party/lucide/LICENSE DESTINATION licenses RENAME Lucide-ISC.txt)
foreach(module qtbase qtdeclarative qtlocation qtmultimedia qtpositioning qtsvg)
    install(FILES ${QT6_INSTALL_PREFIX}/sbom/${module}-${Qt6_VERSION}.spdx DESTINATION licenses/qt)
endforeach()

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME GroundSeen)
set(CPACK_PACKAGE_FILE_NAME GroundSeen-${PROJECT_VERSION}-windows-x64)
set(CPACK_PACKAGE_CHECKSUM SHA256)
include(CPack)
