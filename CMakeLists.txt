cmake_minimum_required(VERSION 3.16)

project(StudentExpenseTracker)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# Qt6::Sql gives you QSqlDatabase/QSqlQuery, backed by SQLite.
find_package(Qt6 COMPONENTS Core Widgets Sql REQUIRED)

# Each MVC layer is its own target, so a Model or Controller that touches a
# Widgets symbol fails to link instead of quietly depending on the GUI.
add_library(budget_model STATIC src/BudgetModel.cpp src/DecimalCents.cpp src/SpendingAnalytics.cpp)
target_include_directories(budget_model PUBLIC src)
target_link_libraries(budget_model PUBLIC Qt6::Core)

# Saves the model to SQLite. It sits beside the Model, so the Model never links Qt6::Sql.
add_library(budget_store STATIC src/BudgetStore.cpp)
target_link_libraries(budget_store PUBLIC budget_model Qt6::Core Qt6::Sql)

add_library(budget_controller STATIC src/BudgetController.cpp)
target_link_libraries(budget_controller PUBLIC budget_model budget_store Qt6::Core)

# The app and interaction tests use the same widgets and platform-specific behavior.
add_library(budget_view STATIC src/BudgetView.cpp src/AnalyticsView.cpp)
target_link_libraries(budget_view PUBLIC budget_controller Qt6::Widgets)
add_executable(app src/main.cpp src/ui.qrc)
target_link_libraries(app PRIVATE budget_view)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    enable_language(OBJCXX)
    find_library(APPKIT_FRAMEWORK AppKit)
    target_sources(budget_view PRIVATE src/MacAccessibility.mm)
    target_link_libraries(budget_view PRIVATE "${APPKIT_FRAMEWORK}")

    set(app_name "SCU Student Budget")
    set(app_icon src/assets/app-icon.icns)
    set_source_files_properties("${app_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(app PRIVATE "${app_icon}")
    set_target_properties(app PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "${app_name}"
        MACOSX_BUNDLE_BUNDLE_NAME "${app_name}"
        MACOSX_BUNDLE_GUI_IDENTIFIER edu.scu.studentbudget.local
        MACOSX_BUNDLE_ICON_FILE app-icon.icns
    )

    # Keep the original command-line entry point alongside the Mac app.
    add_custom_command(TARGET app POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E create_symlink
            "${app_name}.app/Contents/MacOS/$<TARGET_FILE_NAME:app>"
            "$<TARGET_BUNDLE_DIR:app>/../app"
        VERBATIM
    )
endif()

include(CTest)
if(BUILD_TESTING)
    # Teammates can add test files without defining another main().
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
    add_executable(test_build ${TEST_SOURCES})
    target_link_libraries(test_build PRIVATE budget_controller Qt6::Core Qt6::Sql)
    target_include_directories(test_build PRIVATE tests)
    add_test(NAME test_build COMMAND test_build)
    add_executable(test_analytics_view tests/gui/test_analytics_view.cpp src/ui.qrc)
    target_link_libraries(test_analytics_view PRIVATE budget_view)
    add_test(NAME analytics_view COMMAND test_analytics_view)
    set_tests_properties(analytics_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME layering
             COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                     -P ${CMAKE_SOURCE_DIR}/tests/CheckLayering.cmake)
endif()
