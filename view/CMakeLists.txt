qt_add_library(navigationview STATIC)
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
file(GLOB ICONS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS assets/icons/*.svg)
qt_add_qml_module(navigationview URI NavigationView VERSION 1.0 RESOURCE_PREFIX /qt/qml OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/NavigationView
  SOURCES MapCanvas.cpp MapCanvas.h Files.cpp Files.h Icon.cpp Icon.h
  QML_FILES qml/Theme.qml qml/Label.qml qml/Num.qml qml/Tile.qml qml/Keyboard.qml qml/Manoeuvre.qml qml/Arrival.qml qml/Search.qml
    qml/NavMap.qml qml/Panel.qml qml/Full.qml qml/Simple.qml qml/SearchPill.qml qml/Pane.qml qml/Card.qml qml/Guide.js
  RESOURCES ${ICONS} assets/shadow.png assets/shadow-lg.png assets/fonts/Inter-Regular.ttf assets/fonts/Inter-SemiBold.ttf assets/fonts/Inter-Bold.ttf)
target_include_directories(navigationview PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(navigationview PUBLIC Qt6::Quick Qt6::Svg QMapLibre::Core)
