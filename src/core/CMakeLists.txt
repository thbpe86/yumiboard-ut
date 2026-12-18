add_library(yumiboard-core STATIC
    paths.cpp paths.h
    settings.cpp settings.h
    feedback.cpp feedback.h
    engine/dictionary.cpp engine/dictionary.h
    engine/dictionarybuilder.cpp engine/dictionarybuilder.h
    engine/swipedecoder.cpp engine/swipedecoder.h
    engine/predictor.cpp engine/predictor.h
    engine/userdict.cpp engine/userdict.h
    engine/engine.cpp engine/engine.h
    layout/layout.cpp layout/layout.h
    theme/theme.cpp theme/theme.h
    theme/themestore.cpp theme/themestore.h
    packs/packregistry.cpp packs/packregistry.h
    keyboard/textsink.h
    keyboard/keyboardcontroller.cpp keyboard/keyboardcontroller.h
    render/materials.cpp render/materials.h
    render/glyphatlas.cpp render/glyphatlas.h
    render/icons.cpp render/icons.h
    render/keyboarditem.cpp render/keyboarditem.h
    yumiboard_core.qrc
)

target_include_directories(yumiboard-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(yumiboard-core PUBLIC Qt5::Core Qt5::Gui Qt5::Quick Qt5::Qml Qt5::DBus)

if(Qt5Multimedia_FOUND)
    target_link_libraries(yumiboard-core PUBLIC Qt5::Multimedia)
    target_compile_definitions(yumiboard-core PUBLIC YUMIBOARD_HAVE_MULTIMEDIA=1)
endif()

target_compile_definitions(yumiboard-core PRIVATE
    YUMIBOARD_INSTALL_DATA_DIR="${CMAKE_INSTALL_PREFIX}/${YUMIBOARD_DATA_DIR}"
    YUMIBOARD_SOURCE_DATA_DIR="${PROJECT_SOURCE_DIR}/share/yumiboard")
