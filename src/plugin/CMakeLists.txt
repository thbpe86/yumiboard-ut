add_library(yumiboard-plugin MODULE
    plugin.cpp plugin.h
    inputmethod.cpp inputmethod.h
    lomiriosksettings.cpp lomiriosksettings.h
)
set_target_properties(yumiboard-plugin PROPERTIES OUTPUT_NAME "yumiboard-plugin")
target_link_libraries(yumiboard-plugin PRIVATE yumiboard-core Maliit::Plugins ${CMAKE_DL_LIBS})
# maliit-plugins' include dir is not part of the imported target on all distros.
find_path(MALIIT_INCLUDE_DIR maliit/plugins/inputmethodplugin.h PATH_SUFFIXES maliit-2)
target_include_directories(yumiboard-plugin PRIVATE ${MALIIT_INCLUDE_DIR})
target_compile_definitions(yumiboard-plugin PRIVATE
    YUMIBOARD_SETTINGS_APP_ID="${YUMIBOARD_CLICK_NAME}_yumiboard-settings")
install(TARGETS yumiboard-plugin LIBRARY DESTINATION ${YUMIBOARD_LIB_DIR})
