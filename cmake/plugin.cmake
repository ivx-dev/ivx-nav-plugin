# The plugin for an image, with the target's own SDK, as the recipe in yocto/ builds it; IVX_HMI: the sources of ivx-hmi that the
# image has (IVI Core refuses a view of another interface). NAV_SOURCES: a folder with the sources that MODULE.bazel pins and no
# image has: valhalla date flatbush protozero rapidjson statsd tz unordered_dense vtzero.
#   cmake -S . -B build-image -DIVX_HMI=<ivx-hmi> -DNAV_SOURCES=<folder>
# Needs gRPC and Protobuf (vehicle/link), Boost's headers, SQLite with FTS5, Qt's Svg and MapLibre for Qt.
project(ivx_plugin_navigation LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_SKIP_RPATH ON)
find_package(TheiaNode CONFIG REQUIRED)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core Quick Svg)
find_package(QMapLibre REQUIRED COMPONENTS Core)
find_package(SQLite3 REQUIRED)
find_package(CURL REQUIRED)  # maps that a person asks for (impl/Maps.cc)
include(GNUInstallDirs)
add_subdirectory(${IVX_HMI}/plugins/common ${CMAKE_BINARY_DIR}/plugins_common)
add_subdirectory(${IVX_HMI}/vehicle/link ${CMAKE_BINARY_DIR}/vehicle_link)
include(${IVX_HMI}/plugins/plugin.cmake)
add_subdirectory(third_party/valhalla)
add_subdirectory(view)

# Where this image's Databroker is, and with which token (ivx-hmi vehicle/README.md): NAME=VALUE each, a list.
set(IVX_NAVIGATION_VEHICLE "" CACHE STRING "IVX_VEHICLE_BROKER=host:port and what belongs to it")
if(NOT IVX_NAVIGATION_VEHICLE)
    message(WARNING "IVX_NAVIGATION_VEHICLE is empty: the navigation will not know where the car is")
endif()
ivx_plugin(navigation PACKAGE navigation NODE Navigation QML Navigation.View IMPORTS ivx_plugin ENV ${IVX_NAVIGATION_VEHICLE})
target_link_libraries(navigation PRIVATE vehicle_link valhalla SQLite3::SQLite3 CURL::libcurl)
# Whether the car is parked, of Theia's State Management: ivx-hmi's vehicle/state, which has no CMake file of its own.
set(sm system/services/sm/sm)
theia_nanopb(${IVX_HMI}/vehicle/proto ${sm} ${CMAKE_CURRENT_BINARY_DIR})
add_library(car_watch STATIC ${IVX_HMI}/vehicle/state/CarWatch.cc ${sm}.pb.c)
target_include_directories(car_watch PUBLIC ${IVX_HMI}/vehicle/state ${IVX_HMI}/ivi-core PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(car_watch PUBLIC theia::runtime)
target_link_libraries(navigation PRIVATE car_watch)

# The maps are files of some GB that the process maps: the limit of ivx_plugin (1 GiB of addresses, tree.cmake) ends it at the first
# route. What it may hold in memory stays limited, by its group (system.memory_mb in plugin.yaml).
set(tree ${CMAKE_CURRENT_BINARY_DIR}/ivx-navigation.json)
file(READ ${tree} text)
string(REPLACE "\"mem_limit_bytes\": 1073741824," "\"mem_limit_bytes\": 17179869184," lifted "${text}")
if(lifted STREQUAL text)
    message(FATAL_ERROR "ivx-hmi's plugins/tree.cmake writes another mem_limit_bytes: look at it again")
endif()
file(WRITE ${tree} "${lifted}")

# What the QML shows beside itself, and the items it is made of, in the view's folder.
file(GLOB assets CONFIGURE_DEPENDS qml/*.js qml/assets/*.png qml/assets/icons/*.svg qml/assets/fonts/*.ttf)
ivx_plugin_version(version ${CMAKE_CURRENT_SOURCE_DIR}/plugin.yaml)
qt_add_resources(NavigationView navigation_assets PREFIX /qt/qml/Navigation/View/${version} BASE qml FILES ${assets})
target_link_libraries(NavigationView PRIVATE navigationitems)
target_compile_definitions(navigationitems PRIVATE NAVIGATION_VERSION="/${version}")
target_link_options(NavigationView PRIVATE "-Wl,-rpath,$ORIGIN")
install(TARGETS navigationitems LIBRARY DESTINATION ${CMAKE_INSTALL_DATADIR}/ivx/plugins/navigation/view/${CMAKE_SYSTEM_PROCESSOR}/${version})
# The licences of what it is built from, in its own folder: one place lays them, for the image and for a package alike.
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_LICENSES.md DESTINATION ${CMAKE_INSTALL_DATADIR}/ivx/plugins/navigation)

# IVI Core loads a module's Simple.qml and Full.qml by itself, as roots with its `model` (ivi-core/README.md): ours are Panel, Pane and Card.
foreach(root Simple Full)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/qml/${root}.qml)
        message(FATAL_ERROR "qml/${root}.qml: Core would take it for a root: another name")
    endif()
endforeach()
