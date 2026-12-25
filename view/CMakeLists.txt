qt_add_library(navigationview STATIC)
set_source_files_properties(qml/Autumn.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(navigationview URI NavigationView VERSION 1.0 RESOURCE_PREFIX /qt/qml OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/NavigationView
  SOURCES MapCanvas.cpp MapCanvas.h Provider.cpp Provider.h
  QML_FILES qml/Autumn.qml qml/Card.qml qml/Pane.qml qml/Panel.qml qml/NavMap.qml qml/NextTurn.qml qml/Trip.qml qml/TurnSign.qml qml/Words.js
  RESOURCES assets/mapbox.svg)
target_include_directories(navigationview PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(navigationview PUBLIC Qt6::Quick Qt6::Svg QMapLibre::Core)
