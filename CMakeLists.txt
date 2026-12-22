cmake_minimum_required(VERSION 3.20)
project(CyberLauncherQt VERSION 3.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Concurrent)
find_package(CURL REQUIRED)
# nlohmann/json: з системи/vcpkg/brew; якщо не знайдено, беремо з папки include/ проєкту
find_package(nlohmann_json QUIET)

# Режим розробника: дані гри лежать у папці з вихідниками (-DDEV_ROOT=ON).
# Для релізу лишайте OFF, тоді шлях до даних визначається під час запуску.
option(DEV_ROOT "Use the source directory as the data root" OFF)

set(LAUNCHER_SOURCES
    main.cpp
    mainwindow.cpp
    dashboard.cpp
    skincatalog.cpp
    services.cpp
    mainwindow.h
    mainwindow.ui
    resources.qrc)

# ---------- Іконка програми ----------
# macOS: icon.icns кладеться в .app; Windows: icon.ico вшивається в .exe (якщо файл є)
set(APP_ICON_MAC ${CMAKE_SOURCE_DIR}/icon.icns)
set(APP_ICON_WIN ${CMAKE_SOURCE_DIR}/icon.ico)

if(APPLE AND EXISTS ${APP_ICON_MAC})
    set_source_files_properties(${APP_ICON_MAC} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    list(APPEND LAUNCHER_SOURCES ${APP_ICON_MAC})
endif()

if(WIN32 AND EXISTS ${APP_ICON_WIN})
    enable_language(RC)
    file(WRITE ${CMAKE_BINARY_DIR}/launcher_icon.rc "IDI_ICON1 ICON \"${APP_ICON_WIN}\"\n")
    list(APPEND LAUNCHER_SOURCES ${CMAKE_BINARY_DIR}/launcher_icon.rc)
endif()

# MACOSX_BUNDLE - .app на Mac, WIN32 - програма без консольного вікна на Windows
add_executable(launcher MACOSX_BUNDLE WIN32 ${LAUNCHER_SOURCES})

set_target_properties(launcher PROPERTIES OUTPUT_NAME "CyberLauncher")

# Обмежуємо перший випуск нового інтерфейсу збірками macOS Intel.
if(APPLE AND (CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64" OR
              (NOT CMAKE_OSX_ARCHITECTURES AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")))
    target_compile_definitions(launcher PRIVATE CYBER_INTEL_UI=1)
    target_link_libraries(launcher PRIVATE "-framework CoreGraphics" "-framework ImageIO" "-framework CoreFoundation")
    target_sources(launcher PRIVATE intel/tools.cpp intel/appearance.cpp intel/dashboard.cpp intel/library.cpp intel/instances.cpp
        intel/preferences.cpp intel/cards.cpp intel/discover.cpp intel/discover.h intel/avatars.cpp
        intel/view.h intel/art.h intel/widgets.h intel/center.cpp intel/project.cpp
        intel/transfer.cpp intel/player.cpp intel/bundles.cpp intel/bundles.h)
    target_include_directories(launcher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    qt_add_resources(launcher "intel_skin" PREFIX "/" FILES intel/theme.qss intel/light.qss)
endif()
if(APPLE)
    set_target_properties(launcher PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "CyberLauncher"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_GUI_IDENTIFIER local.cyberlauncher)
    if(EXISTS ${APP_ICON_MAC})
        set_target_properties(launcher PROPERTIES MACOSX_BUNDLE_ICON_FILE icon.icns)
    endif()
endif()

target_include_directories(launcher PRIVATE include)
if(DEV_ROOT)
    # Усі дані гри (папка game) лежатимуть у цій папці проєкту
    target_compile_definitions(launcher PRIVATE LAUNCHER_ROOT="${CMAKE_SOURCE_DIR}")
endif()
target_link_libraries(launcher PRIVATE Qt6::Widgets Qt6::Network Qt6::Concurrent CURL::libcurl)
if(nlohmann_json_FOUND)
    target_link_libraries(launcher PRIVATE nlohmann_json::nlohmann_json)
endif()

# ---------- Windows ----------
if(MSVC)
    # Українські рядки в UTF-8 у вихідниках
    target_compile_options(launcher PRIVATE /utf-8)
endif()

if(APPLE)
    # Вбудовуємо Qt у .app, щоб програма запускалась на Mac без встановленого Qt
    get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_mac "${_qmake_exe}" DIRECTORY)
    find_program(MACDEPLOYQT_EXE macdeployqt HINTS "${_qt_bin_mac}" "${Qt6_DIR}/../../../bin")
    if(MACDEPLOYQT_EXE)
        add_custom_command(TARGET launcher POST_BUILD
            COMMAND "${MACDEPLOYQT_EXE}" "$<TARGET_BUNDLE_DIR:launcher>"
            COMMENT "macdeployqt: вбудовую Qt у .app")
    endif()
endif()

if(WIN32)
    # Після збірки кладемо поруч з exe потрібні DLL Qt (якщо windeployqt знайдено)
    get_target_property(_qt_core_loc Qt6::Core IMPORTED_LOCATION_RELEASE)
    if(NOT _qt_core_loc)
        get_target_property(_qt_core_loc Qt6::Core IMPORTED_LOCATION)
    endif()
    find_program(WINDEPLOYQT_EXE windeployqt
        HINTS "${Qt6_DIR}/../../../bin" "${Qt6_DIR}/../../../../bin")
    if(NOT WINDEPLOYQT_EXE AND _qt_core_loc)
        get_filename_component(_qt_bin "${_qt_core_loc}" DIRECTORY)
        find_program(WINDEPLOYQT_EXE windeployqt HINTS "${_qt_bin}")
    endif()
    if(WINDEPLOYQT_EXE)
        add_custom_command(TARGET launcher POST_BUILD
            COMMAND "${WINDEPLOYQT_EXE}" --no-translations "$<TARGET_FILE:launcher>"
            COMMENT "windeployqt: копіюю DLL Qt")
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core_tests.cpp)
    target_include_directories(core_tests PRIVATE include)
    target_link_libraries(core_tests PRIVATE CURL::libcurl)
    if(MSVC)
        target_compile_options(core_tests PRIVATE /utf-8)
    endif()
    if(nlohmann_json_FOUND)
        target_link_libraries(core_tests PRIVATE nlohmann_json::nlohmann_json)
    endif()
    add_test(NAME core_tests COMMAND core_tests)
    # Негативні перевірки файлового модуля без мережі та GUI.
    add_executable(modstate_negative_tests tests/modstate_negative_tests.cpp)
    add_test(NAME modstate_negative_tests COMMAND modstate_negative_tests)
    add_executable(launcher_tests tests/launcher_tests.cpp)
    target_include_directories(launcher_tests PRIVATE include)
    target_link_libraries(launcher_tests PRIVATE CURL::libcurl)
    if(MSVC)
        target_compile_options(launcher_tests PRIVATE /utf-8)
        target_compile_options(modstate_negative_tests PRIVATE /utf-8)
    endif()
    add_test(NAME launcher_tests COMMAND launcher_tests)
    add_executable(mineskin_tests tests/mineskin_tests.cpp)
    target_link_libraries(mineskin_tests PRIVATE Qt6::Core)
    add_test(NAME mineskin_tests COMMAND mineskin_tests)
    add_test(NAME desktop_smoke COMMAND launcher --smoke-test)
    set_tests_properties(desktop_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
endif()
