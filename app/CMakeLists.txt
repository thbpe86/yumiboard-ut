# Address of the language pack catalogue (index.json from tools/packbuilder),
# e.g. https://example.org/yumiboard/packs/index.json. Users can change it in
# the app. Empty = the user has to enter one.
set(YUMIBOARD_PACK_INDEX_URL "" CACHE STRING "Default language pack index URL (https)")

# Backend shared by the app and the tests.
add_library(yumiboard-app-core STATIC
    src/packmanager.cpp src/packmanager.h
    src/setuphelper.cpp src/setuphelper.h
)
target_include_directories(yumiboard-app-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(yumiboard-app-core PUBLIC yumiboard-core Qt5::Network)
if(YUMIBOARD_PACK_INDEX_URL)
    target_compile_definitions(yumiboard-app-core PRIVATE YUMIBOARD_PACK_INDEX_URL="${YUMIBOARD_PACK_INDEX_URL}")
endif()

add_executable(yumiboard-settings src/main.cpp app.qrc)
target_link_libraries(yumiboard-settings PRIVATE yumiboard-app-core)
target_compile_definitions(yumiboard-settings PRIVATE YUMIBOARD_VERSION="${PROJECT_VERSION}")
install(TARGETS yumiboard-settings RUNTIME DESTINATION ${YUMIBOARD_BIN_DIR})
