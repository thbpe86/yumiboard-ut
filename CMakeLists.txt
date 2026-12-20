cmake_minimum_required(VERSION 3.16)
project(yumiboard VERSION 0.2.10 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(YUMIBOARD_BUILD_PLUGIN  "Build the Maliit input method plugin" ON)
option(YUMIBOARD_BUILD_APP     "Build the settings application" ON)
option(YUMIBOARD_BUILD_PREVIEW "Build the desktop preview harness" ON)
option(YUMIBOARD_BUILD_TOOLS   "Build command line tools (dictc)" ON)
option(YUMIBOARD_BUILD_TESTS   "Build unit tests" ON)
option(YUMIBOARD_CLICK         "Install using the click package layout" OFF)
# Click package name (namespace.appname). Change the namespace to your OpenStore account.
set(YUMIBOARD_CLICK_NAME "yumiboard.yumiboard" CACHE STRING "Click package name")

find_package(Qt5 5.12 REQUIRED COMPONENTS Core Gui Quick Qml Network DBus)
find_package(Qt5 5.12 QUIET COMPONENTS Multimedia)

include(GNUInstallDirs)
if(YUMIBOARD_CLICK)
    # Everything lives inside the click directory; paths are resolved at runtime
    # relative to the plugin / executable location.
    set(YUMIBOARD_LIB_DIR  "lib")
    set(YUMIBOARD_BIN_DIR  "bin")
    set(YUMIBOARD_DATA_DIR "share/yumiboard")
else()
    set(YUMIBOARD_LIB_DIR  "${CMAKE_INSTALL_LIBDIR}/maliit/plugins")
    set(YUMIBOARD_BIN_DIR  "${CMAKE_INSTALL_BINDIR}")
    set(YUMIBOARD_DATA_DIR "${CMAKE_INSTALL_DATADIR}/yumiboard")
endif()

add_subdirectory(src/core)

if(YUMIBOARD_BUILD_PLUGIN)
    find_package(MaliitPlugins QUIET)
    if(MaliitPlugins_FOUND)
        add_subdirectory(src/plugin)
    else()
        message(WARNING "maliit-framework-dev not found: the Maliit plugin will not be built")
    endif()
endif()

if(YUMIBOARD_BUILD_TOOLS)
    add_subdirectory(tools/dictc)
endif()

if(YUMIBOARD_BUILD_PREVIEW)
    add_subdirectory(tools/preview)
endif()

if(YUMIBOARD_BUILD_APP)
    add_subdirectory(app)
endif()

if(YUMIBOARD_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

install(DIRECTORY share/yumiboard/ DESTINATION ${YUMIBOARD_DATA_DIR})
install(FILES LICENSE DESTINATION ${YUMIBOARD_DATA_DIR}/licenses RENAME YumiBoard-MIT.txt)
install(FILES THIRD_PARTY_NOTICES.md DESTINATION ${YUMIBOARD_DATA_DIR}/licenses)

if(YUMIBOARD_CLICK)
    set(YUMIBOARD_MAINTAINER "YumiBoard maintainers <maintainer@example.invalid>" CACHE STRING "Click maintainer")
    # Filled in by clickable after the build; keep the placeholders literal.
    set(CLICK_ARCH "@CLICK_ARCH@")
    set(CLICK_FRAMEWORK "@CLICK_FRAMEWORK@")
    configure_file(click/manifest.json.in ${CMAKE_CURRENT_BINARY_DIR}/manifest.json @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/manifest.json
                  click/yumiboard.apparmor
                  click/yumiboard-settings.desktop
                  click/icon.svg
            DESTINATION .)
    install(PROGRAMS click/yumiboard-activate.sh DESTINATION ${YUMIBOARD_BIN_DIR})
endif()
