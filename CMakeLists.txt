cmake_minimum_required(VERSION 3.21)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(GladMediaGen
    VERSION 0.1.0
    DESCRIPTION "Local desktop studio for cloud image and video generation"
    LANGUAGES CXX
)

set(GLADMEDIAGEN_TOP_LEVEL_PROJECT TRUE)

if(MSVC)
    add_compile_options(/utf-8)
    add_compile_options(/W4 /wd4100 /wd4127 /wd4702 /wd4996)
else()
    add_compile_options(-Wall -Wextra)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_AUTORCC ON)

include(CTest)

set(GLADMEDIAGEN_QT6_COMPONENTS
    Core
    Gui
    Widgets
    Network
    Concurrent
    Multimedia
    Qml
    Quick
    QuickControls2
    QuickDialogs2
    QuickEffects
    ShaderTools
    Svg
    Test
)

find_package(Qt6 6.10 REQUIRED COMPONENTS ${GLADMEDIAGEN_QT6_COMPONENTS})

if(UNIX AND NOT APPLE)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(QtValidation)
gladmediagen_verify_single_qt_prefix(COMPONENTS ${GLADMEDIAGEN_QT6_COMPONENTS})

qt_standard_project_setup(REQUIRES 6.10)

set(GLADUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLADUI_BUILD_GALLERY OFF CACHE BOOL "" FORCE)
set(GLADUI_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/gladui)

add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
