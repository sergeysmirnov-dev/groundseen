# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

# The FFmpeg libraries that come with Qt Multimedia. Their headers are in this folder.
add_library(ffmpeg INTERFACE)
target_include_directories(ffmpeg SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

foreach(library avcodec:63 avformat:63 avutil:61)
    string(REPLACE ":" ";" library ${library})
    list(GET library 0 name)
    list(GET library 1 version)
    if(WIN32)
        # Qt has the DLL but no import library for it.
        set(import_library ${CMAKE_CURRENT_BINARY_DIR}/${name}.lib)
        execute_process(
            COMMAND ${CMAKE_AR} /nologo /machine:${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}
                /def:${CMAKE_CURRENT_SOURCE_DIR}/${name}.def /name:${name}-${version}.dll /out:${import_library}
            OUTPUT_QUIET
            COMMAND_ERROR_IS_FATAL ANY
        )
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${name}.def)
        target_link_libraries(ffmpeg INTERFACE ${import_library})
    else()
        find_library(${name}_library NAMES lib${name}.so.${version} lib${name}.${version}.dylib
            HINTS ${QT6_INSTALL_PREFIX}/lib REQUIRED)
        target_link_libraries(ffmpeg INTERFACE ${${name}_library})
    endif()
endforeach()
