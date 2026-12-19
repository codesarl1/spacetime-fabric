# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The program's icon, drawn by the program itself at whatever size is wanted.
stf_add_library(icon
    MODULES
        icon.cppm
    SOURCES
        icon.cpp
    PRIVATE_DEPS
        stf::stb_image_write)

# The icon as files, for what takes it only as a file: the Windows program has it built in
# (src/app), and Linux desktops find it where it is installed (cmake/Install.cmake).
add_executable(stf_write_icons write_icons.cpp)
target_link_libraries(stf_write_icons PRIVATE stf::icon)
stf_configure_target(stf_write_icons)

set(STF_ICON_FILES_DIR "${CMAKE_CURRENT_BINARY_DIR}/files" CACHE INTERNAL "where the build writes the icon's files")
set(STF_ICON_LINUX_SIZES 16 24 32 48 64 128 256 512 CACHE INTERNAL "the sizes of the icon's PNG files (stf::icon::linux_sizes)")
set(_stf_icon_files "${STF_ICON_FILES_DIR}/spacetime-fabric.ico" "${STF_ICON_FILES_DIR}/spacetime-fabric.svg")
foreach(_size IN LISTS STF_ICON_LINUX_SIZES)
    list(APPEND _stf_icon_files "${STF_ICON_FILES_DIR}/spacetime-fabric-${_size}.png")
endforeach()
add_custom_command(OUTPUT ${_stf_icon_files}
    COMMAND stf_write_icons "${STF_ICON_FILES_DIR}"
    DEPENDS stf_write_icons
    COMMENT "Drawing the icon"
    VERBATIM)
add_custom_target(stf_icon_files ALL DEPENDS ${_stf_icon_files})
