cmake_minimum_required(VERSION 3.22)
project(OpenWords VERSION 0.2.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8 /Zc:__cplusplus /permissive-)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 QuickDialogs2)
qt_standard_project_setup(REQUIRES 6.8)

add_library(openwords_files STATIC src/files.cpp src/files.h)
target_include_directories(openwords_files PUBLIC src)
target_link_libraries(openwords_files PUBLIC Qt6::Core)

qt_add_executable(OpenWords WIN32 MACOSX_BUNDLE src/main.cpp)
if(WIN32)
    target_sources(OpenWords PRIVATE openwords.rc)
    target_include_directories(OpenWords PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
endif()
file(GLOB openwords_icons CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "icons/*.svg")
set_source_files_properties(OpenWordsTheme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_library(openwords_ui STATIC)
qt_add_qml_module(openwords_ui URI OpenWordsApp OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/OpenWordsApp" DEPENDENCIES QtQuick
    QML_FILES Main.qml OpenWordsTheme.qml Tool.qml CommandMenu.qml CommandItem.qml FormatBox.qml Sheet.qml
    RESOURCES ${openwords_icons} icons/LICENSE.txt openwords.ico
    SOURCES src/officeview.h src/officeview.cpp)
target_link_libraries(openwords_ui PUBLIC openwords_files Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2)
target_link_libraries(OpenWords PRIVATE openwords_ui openwords_uiplugin)

option(OPENWORDS_WITH_LOK "Enable Word editing and the LibreOfficeKit conversion tool" OFF)
if(OPENWORDS_WITH_LOK)
    find_path(LOK_INCLUDE_DIR LibreOfficeKit/LibreOfficeKit.hxx REQUIRED)
    target_compile_definitions(openwords_ui PRIVATE OPENWORDS_WITH_LOK)
    target_include_directories(openwords_ui SYSTEM PRIVATE ${LOK_INCLUDE_DIR})
    target_link_libraries(openwords_ui PRIVATE ${CMAKE_DL_LIBS})
    add_executable(openwords-convert src/convert.cpp)
    target_include_directories(openwords-convert SYSTEM PRIVATE ${LOK_INCLUDE_DIR})
    target_link_libraries(openwords-convert PRIVATE Qt6::Core ${CMAKE_DL_LIBS})
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(ui_test tests/ui_test.cpp)
    target_link_libraries(ui_test PRIVATE openwords_ui openwords_uiplugin Qt6::Test)
    add_test(NAME interface COMMAND ui_test)
    set_tests_properties(interface PROPERTIES TIMEOUT 60
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
        FAIL_REGULAR_EXPRESSION "Binding loop detected|ReferenceError|TypeError|Cannot assign|Unable to assign")
    add_executable(files_test tests/files_test.cpp)
    target_link_libraries(files_test PRIVATE openwords_files Qt6::Test)
    if(OPENWORDS_WITH_LOK)
        add_executable(office_test tests/office_test.cpp src/officeview.cpp src/officeview.h)
        target_compile_definitions(office_test PRIVATE OPENWORDS_WITH_LOK)
        target_include_directories(office_test PRIVATE src ${LOK_INCLUDE_DIR})
        target_link_libraries(office_test PRIVATE Qt6::Quick Qt6::Test ${CMAKE_DL_LIBS})
        add_test(NAME office COMMAND office_test)
        set_tests_properties(office PROPERTIES TIMEOUT 90 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    add_test(NAME files COMMAND files_test)
    add_test(NAME startup COMMAND OpenWords --smoke-test)
    set_tests_properties(startup PROPERTIES
        TIMEOUT 45
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_FORCE_STDERR_LOGGING=1"
        FAIL_REGULAR_EXPRESSION "Binding loop detected|ReferenceError|TypeError|is not a type|Cannot assign to non-existent property"
    )
    if(WIN32)
        # Qt's offscreen platform does not discover installed Windows fonts.
        set_property(TEST interface startup APPEND PROPERTY ENVIRONMENT
            "QT_QPA_FONTDIR=$ENV{WINDIR}/Fonts")
    endif()
endif()
