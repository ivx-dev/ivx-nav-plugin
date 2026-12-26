# Navigation's view (qml/, view/) and the host application (host/), on the build machine. The presenter's process: MODULE.bazel.
# With -DIVX_HMI=<ivx-hmi> the plugin for an image instead: cmake/plugin.cmake.
cmake_minimum_required(VERSION 3.25)
if(IVX_HMI)  # for an image: the plugin itself, with the target's SDK
  include(cmake/plugin.cmake)
  return()
endif()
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
# The QML as IVI Core finds it in the view's library.
function(views target)
  file(GLOB files CONFIGURE_DEPENDS qml/*.qml qml/*.js qml/qmldir qml/assets/*.png qml/assets/icons/*.svg qml/assets/fonts/*.ttf)
  qt_add_resources(${target} ${target}_navigation PREFIX /qt/qml/Navigation/View BASE qml FILES ${files})
endfunction()
qt_add_executable(nav-host host/main.cpp host/Town.cpp host/Town.h host/Drive.cpp host/Drive.h)
qt_add_qml_module(nav-host URI NavigationHost VERSION 1.0 RESOURCE_PREFIX /qt/qml OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/NavigationHost
  QML_FILES host/Main.qml)
target_include_directories(nav-host PRIVATE host)
views(nav-host)
target_link_libraries(nav-host PRIVATE navigationitems Qt6::Quick Qt6::Network)

enable_testing()
qt_add_executable(tst_views tests/view/main.cpp host/Town.cpp host/Town.h host/Drive.cpp host/Drive.h)
target_include_directories(tst_views PRIVATE host)
views(tst_views)
target_link_libraries(tst_views PRIVATE navigationitems Qt6::QuickTest Qt6::Network)
add_test(NAME views COMMAND tst_views -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/view)
set_tests_properties(views PROPERTIES ENVIRONMENT QSG_RENDER_LOOP=threaded)  # as in the car: the map is drawn on a thread of its own
