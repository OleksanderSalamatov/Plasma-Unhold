cmake_minimum_required(VERSION 3.16)
project(plasma-unhold VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_library(unholdstyle MODULE
    style/unholdstyle.cpp
    style/unholdstyle.h
)
target_link_libraries(unholdstyle PRIVATE Qt6::Widgets)
set_target_properties(unholdstyle PROPERTIES PREFIX "")

# Arch: lib/qt6/plugins -> /usr/lib/qt6/plugins/styles/unholdstyle.so
if(NOT DEFINED QT6_INSTALL_PLUGINS)
    set(QT6_INSTALL_PLUGINS lib/qt6/plugins)
endif()
install(TARGETS unholdstyle LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/styles)
install(PROGRAMS tools/unhold-ctl DESTINATION bin)

option(BUILD_TESTING "Build the tests" OFF)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()

    # Make the freshly built plugin discoverable as plugins/styles/*.so
    set_target_properties(unholdstyle PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins/styles)
    set(UNHOLD_TEST_ENV
        "QT_QPA_PLATFORM=offscreen"
        "QT_PLUGIN_PATH=${CMAKE_BINARY_DIR}/plugins"
        "XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/testconfig")

    add_executable(menutest tests/menutest.cpp)
    target_link_libraries(menutest PRIVATE Qt6::Widgets Qt6::Test)
    add_test(NAME menutest COMMAND menutest)
    set_tests_properties(menutest PROPERTIES ENVIRONMENT "${UNHOLD_TEST_ENV}")

    # Qt Quick / task-manager test, only if PySide6 is available
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        execute_process(COMMAND ${Python3_EXECUTABLE} -c "import PySide6.QtQuick"
                        RESULT_VARIABLE _pyside_missing OUTPUT_QUIET ERROR_QUIET)
    endif()
    if(Python3_FOUND AND NOT _pyside_missing)
        add_test(NAME quick_popup_test
                 COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/quick_popup_test.py)
        set_tests_properties(quick_popup_test PROPERTIES ENVIRONMENT "${UNHOLD_TEST_ENV}")
    else()
        message(STATUS "PySide6 not found: skipping quick_popup_test")
    endif()
endif()
