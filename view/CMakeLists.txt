# What the QML needs of C++: the map and the signs (Navigation.Items), in a library of its own that stays in the process once it is
# there: Qt cannot forget an item's type, and MapLibre has threads. The view's own library, which IVI Core unloads, has neither.
add_library(navigationitems SHARED MapCanvas.cpp MapCanvas.h Files.cpp Files.h Icon.cpp Icon.h Items.cpp Items.h)
set_target_properties(navigationitems PROPERTIES AUTOMOC ON OUTPUT_NAME NavigationItems)
target_include_directories(navigationitems PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(navigationitems PUBLIC Qt6::Quick Qt6::Svg QMapLibre::Core)
target_link_options(navigationitems PRIVATE -Wl,-z,nodelete)
