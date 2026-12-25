# Navigation's view (view/) and the host application (host/), on the build machine. The presenter's process: MODULE.bazel.
cmake_minimum_required(VERSION 3.25)
project(ivx-nav-plugin LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Network QuickTest Svg)
find_package(QMapLibre REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.8)

add_subdirectory(view)
qt_add_executable(nav-host host/main.cpp host/Town.cpp host/Town.h host/Drive.cpp host/Drive.h)
qt_add_qml_module(nav-host URI NavigationHost VERSION 1.0 RESOURCE_PREFIX /qt/qml OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/NavigationHost
  QML_FILES host/Main.qml)
target_include_directories(nav-host PRIVATE host)
target_link_libraries(nav-host PRIVATE navigationview navigationviewplugin Qt6::Quick Qt6::Network)

enable_testing()
qt_add_executable(tst_views tests/view/main.cpp host/Town.cpp host/Town.h host/Drive.cpp host/Drive.h)
target_include_directories(tst_views PRIVATE host)
target_link_libraries(tst_views PRIVATE navigationview navigationviewplugin Qt6::QuickTest Qt6::Network)
add_test(NAME views COMMAND tst_views -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/view)
