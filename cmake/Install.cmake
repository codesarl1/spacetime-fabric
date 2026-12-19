# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Installing: what a program outside this build needs to use the engine, and the programs.
#
#   cmake --install build/release --prefix <prefix>
#
# puts under <prefix>
#   include/stf/stf.h                        the engine's C interface
#   lib/libstf_c.a, lib/libstf.(dylib|so)    its library, static and shared
#   lib/libstf_core.a, ...                   the engine's libraries, for C++ (stf::engine)
#   lib/cmake/SpacetimeFabric/modules/       their module interfaces, which the compiler of a
#                                            C++ program that imports them compiles again
#   include/stf/eigen3/                      Eigen as the engine was built with it: the
#                                            engine's interfaces are written with it
#   lib/cmake/SpacetimeFabric/               the package: find_package(SpacetimeFabric)
#   bin/stf                                  the engine from the command line
#   bin/spacetime_fabric                     the application, in a build with a renderer
#   share/applications/, share/icons/        on Linux, its entry for the desktop's menus and its
#                                            icon
#   share/doc/SpacetimeFabric/               the licence (MPL-2.0), the credits, the
#                                            scientific references, the licences of the
#                                            open-source code in this build
#                                            (THIRD_PARTY_NOTICES.txt), and those of the
#                                            typefaces the application has built in
#
# Install from a build without the sanitizers (the release presets): the libraries of a
# build with them only link into programs built with them too.
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(_stf_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/SpacetimeFabric")

# The engine. Every library's module interfaces go into a directory of their own: files of
# different libraries have the same names.
foreach(_name IN ITEMS core kernels dynamics scenario spacetime sim engine)
    install(TARGETS stf_${_name} EXPORT SpacetimeFabricTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        FILE_SET CXX_MODULES DESTINATION "${_stf_package_dir}/modules/${_name}")
    # The accuracy rule goes with them: a program that imports the modules compiles their
    # interfaces again, and what is written in those is arithmetic too.
    target_compile_options(stf_${_name} INTERFACE "$<INSTALL_INTERFACE:${_stf_fp_flags}>")
endforeach()

# What the engine's libraries are built on, as far as a program that links them needs it.
install(TARGETS stf_eigen EXPORT SpacetimeFabricTargets)
install(DIRECTORY "${eigen_SOURCE_DIR}/Eigen" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/stf/eigen3")
file(GLOB _stf_eigen_licences "${eigen_SOURCE_DIR}/COPYING.*")
install(FILES ${_stf_eigen_licences} DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/stf/eigen3")
if(STF_ENABLE_HIGHWAY)
    install(TARGETS hwy EXPORT SpacetimeFabricTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
endif()
if(STF_ENABLE_XSIMD)
    install(TARGETS stf_xsimd EXPORT SpacetimeFabricTargets)
endif()

# The C interface.
install(TARGETS stf_c EXPORT SpacetimeFabricTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
if(TARGET stf_c_shared)
    install(TARGETS stf_c_shared EXPORT SpacetimeFabricTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()
install(FILES "${PROJECT_SOURCE_DIR}/include/stf/stf.h" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/stf")

# The programs.
install(TARGETS stf_cli RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
if(TARGET spacetime_fabric)
    install(TARGETS spacetime_fabric RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    # What Dawn loads beside it: DXC on Windows (cmake/RendererDependencies.cmake).
    if(STF_DXC_DLLS)
        install(FILES ${STF_DXC_DLLS} DESTINATION "${CMAKE_INSTALL_BINDIR}")
    endif()
    # On Linux, where desktops look for programs and their icons (freedesktop.org): the
    # program's entry for their menus, and its icon at each size (src/icon).
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        install(FILES "${PROJECT_SOURCE_DIR}/src/app/spacetime-fabric.desktop"
            DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/applications")
        foreach(_size IN LISTS STF_ICON_LINUX_SIZES)
            install(FILES "${STF_ICON_FILES_DIR}/spacetime-fabric-${_size}.png"
                DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${_size}x${_size}/apps"
                RENAME spacetime-fabric.png)
        endforeach()
        install(FILES "${STF_ICON_FILES_DIR}/spacetime-fabric.svg"
            DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps")
    endif()
endif()

# The licence, the credits and the notices of the open-source code go with everything
# installed, as those licences ask of a binary distribution; the typefaces built into the
# application go with theirs, as the SIL Open Font License asks.
install(FILES
    "${PROJECT_SOURCE_DIR}/LICENSE"
    "${PROJECT_SOURCE_DIR}/CREDITS.md"
    "${PROJECT_SOURCE_DIR}/docs/REFERENCES.md"
    "${STF_THIRD_PARTY_NOTICES}"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/SpacetimeFabric")
if(TARGET spacetime_fabric)
    foreach(_font IN LISTS STF_FONT_LIST)
        install(FILES "${STF_FONT_${_font}_LICENSE}" DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/SpacetimeFabric/typefaces")
    endforeach()
endif()

# The package.
install(EXPORT SpacetimeFabricTargets
    NAMESPACE stf::
    DESTINATION "${_stf_package_dir}"
    CXX_MODULES_DIRECTORY cxx-modules)
configure_package_config_file(
    "${PROJECT_SOURCE_DIR}/cmake/SpacetimeFabricConfig.cmake.in"
    "${PROJECT_BINARY_DIR}/SpacetimeFabricConfig.cmake"
    INSTALL_DESTINATION "${_stf_package_dir}")
write_basic_package_version_file(
    "${PROJECT_BINARY_DIR}/SpacetimeFabricConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMinorVersion)
install(FILES
    "${PROJECT_BINARY_DIR}/SpacetimeFabricConfig.cmake"
    "${PROJECT_BINARY_DIR}/SpacetimeFabricConfigVersion.cmake"
    DESTINATION "${_stf_package_dir}")
