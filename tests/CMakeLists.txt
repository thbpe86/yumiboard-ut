find_package(Qt5 REQUIRED COMPONENTS Test)

set(YUMIBOARD_TESTS
    tst_dictionary
    tst_layout
    tst_theme
    tst_settings
    tst_predictor
    tst_swipe
    tst_controller
)

foreach(t ${YUMIBOARD_TESTS})
    add_executable(${t} ${t}.cpp testutil.h)
    target_link_libraries(${t} PRIVATE yumiboard-core Qt5::Test)
    target_compile_definitions(${t} PRIVATE
        YUMIBOARD_TEST_SHARE_DIR="${PROJECT_SOURCE_DIR}/share/yumiboard")
    add_test(NAME ${t} COMMAND ${t})
    set_tests_properties(${t} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

if(TARGET yumiboard-app-core)
    add_executable(tst_packmanager tst_packmanager.cpp testutil.h)
    target_link_libraries(tst_packmanager PRIVATE yumiboard-app-core Qt5::Test)
    target_compile_definitions(tst_packmanager PRIVATE
        YUMIBOARD_TEST_SHARE_DIR="${PROJECT_SOURCE_DIR}/share/yumiboard")
    add_test(NAME tst_packmanager COMMAND tst_packmanager)
    set_tests_properties(tst_packmanager PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME packbuilder
             COMMAND ${Python3_EXECUTABLE} -I -m unittest discover -s ${PROJECT_SOURCE_DIR}/tools/packbuilder -p "test_*.py")
endif()
