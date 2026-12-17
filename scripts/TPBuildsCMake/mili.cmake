# Copyright (c) Lawrence Livermore National Security, LLC and other VisIt
# Project developers.  See the top-level LICENSE file for dates and other
# details.  No copyright assignment is required to contribute to VisIt.

project(MILI VERSION 24.1.1)

set(visit_mili_root ${visit_install_root}/mili/${MILI_VERSION})
set(MILI_PREBUILT FALSE)

# has this already been built
if(EXISTS ${visit_mili_root}/include/mili.h AND
   EXISTS ${visit_mili_root}/lib/mili.lib)
    if(ENABLE_MILI)
        message(STATUS "MILI already installed")
    endif()
    set(MILI_PREBUILT TRUE)
    write_config_site(MILI)
    return()
endif()

# if not requested, return
if(NOT ENABLE_MILI)
    return()
endif()

message(STATUS "MILI being added to the build")

set(MILI_ZIP_NAME "mili-${MILI_VERSION}.tar.gz")

if(visit_tarball_dir)
    set(MILI_URL "${visit_tarball_dir}/${MILI_ZIP_NAME}")
else()
    set(MILI_URL "https://github.com/mdg-graphics/mili/archive/refs/tags/${MILI_VERSION}.tar.gz")
endif()

set(MILI_CMAKE_OPTIONS
    -DCMAKE_INSTALL_PREFIX:PATH=${visit_mili_root})

ExternalProject_Add(MILI
    PREFIX           MILI
    URL              ${MILI_URL}
    INSTALL_DIR      ${visit_mili_root}
    CMAKE_CACHE_ARGS ${MILI_CMAKE_OPTIONS} 
    ${LOGGING_OPTIONS}
    PATCH_COMMAND    ${CMAKE_COMMAND} -DMILI_VERSION:STRING=${MILI_VERSION}
                                      -DPATCH_CMD:PATH=${visit_patch_command}
                                      -DPATCH_DIR:PATH=${visit_tp_patches}
                                      -P ${visit_tp_patches}/mili-patch.cmake)

write_config_site(MILI)
