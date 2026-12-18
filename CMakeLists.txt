cmake_minimum_required(VERSION 3.16)
project(StreamChat VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
include(GNUInstallDirs)

option(ENABLE_COVERAGE "Instrument host C++ code for coverage with GCC" OFF)
if(ENABLE_COVERAGE)
    if(ANDROID OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "ENABLE_COVERAGE requires a host GCC build")
    endif()
    add_compile_options(--coverage -fprofile-abs-path -O0 -g)
    add_link_options(--coverage)
endif()

set(STREAMCHAT_PROXY_URL "" CACHE STRING "Default API proxy URL (empty: http://localhost:8688)")
if(STREAMCHAT_PROXY_URL)
    add_compile_definitions(STREAMCHAT_DEFAULT_PROXY_URL="${STREAMCHAT_PROXY_URL}")
endif()

# Detect mobile build
option(MOBILE_BUILD "Build for mobile (Android/iOS)" OFF)
if(ANDROID OR ANDROID_ABI OR CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(MOBILE_BUILD ON)
    set(ANDROID ON)  # Ensure ANDROID is set for downstream checks
endif()

if(MOBILE_BUILD)
    message(STATUS "Building for MOBILE platform")
    add_definitions(-DMOBILE_BUILD)
else()
    message(STATUS "Building for DESKTOP platform")
endif()

# Build curl-impersonate as external project (desktop only)
if(NOT MOBILE_BUILD)
    set(CURL_IMPERSONATE_LIBRARY "" CACHE FILEPATH "Prebuilt curl-impersonate shared library")
    set(CURL_IMPERSONATE_INCLUDE_DIR "" CACHE PATH "Directory containing curl/curl.h")
    if(CURL_IMPERSONATE_LIBRARY AND CURL_IMPERSONATE_INCLUDE_DIR)
        add_library(curl-impersonate-lib SHARED IMPORTED)
        set_target_properties(curl-impersonate-lib PROPERTIES
            IMPORTED_LOCATION "${CURL_IMPERSONATE_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${CURL_IMPERSONATE_INCLUDE_DIR}"
        )
        set(CURL_INCLUDE_DIR "${CURL_IMPERSONATE_INCLUDE_DIR}")
    else()
        include(ExternalProject)

        set(CURL_IMPERSONATE_INSTALL_DIR ${CMAKE_BINARY_DIR}/curl-impersonate-install)

        ExternalProject_Add(curl-impersonate
            SOURCE_DIR ${CMAKE_SOURCE_DIR}/deps/curl-impersonate
            BINARY_DIR ${CMAKE_BINARY_DIR}/curl-impersonate-build
            INSTALL_DIR ${CURL_IMPERSONATE_INSTALL_DIR}
            CONFIGURE_COMMAND <SOURCE_DIR>/configure --prefix=<INSTALL_DIR>
            BUILD_COMMAND make build SUBJOBS=2
            INSTALL_COMMAND make install
            BUILD_BYPRODUCTS ${CURL_IMPERSONATE_INSTALL_DIR}/lib/libcurl-impersonate.so
        )

        # Curl headers from the submodule build
        set(CURL_INCLUDE_DIR ${CMAKE_BINARY_DIR}/curl-impersonate-build/curl-8_17_0/include)
        file(MAKE_DIRECTORY ${CURL_INCLUDE_DIR})

        # Create imported target for curl-impersonate
        add_library(curl-impersonate-lib SHARED IMPORTED)
        set_target_properties(curl-impersonate-lib PROPERTIES
            IMPORTED_LOCATION ${CURL_IMPERSONATE_INSTALL_DIR}/lib/libcurl-impersonate.so
            INTERFACE_INCLUDE_DIRECTORIES ${CURL_INCLUDE_DIR}
        )
        add_dependencies(curl-impersonate-lib curl-impersonate)
    endif()
endif()

# Find Qt packages (common)
find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Network
    WebSockets
    Sql
    Concurrent
    Svg
)

# Platform-specific Qt packages
if(MOBILE_BUILD)
    find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2)
    find_package(Qt6 COMPONENTS Multimedia OpenGL QUIET)
    if(Qt6Multimedia_FOUND AND Qt6OpenGL_FOUND)
        set(HAVE_MULTIMEDIA TRUE)
        message(STATUS "Qt6 Multimedia found - video player enabled")
    else()
        set(HAVE_MULTIMEDIA FALSE)
        message(STATUS "Qt6 Multimedia not found - video player disabled")
    endif()

    # Qt 6.5+ project setup - enables QTP0001 policy for proper QML import paths
    # This sets the default resource prefix to /qt/qml/ so modules are found correctly
    qt_standard_project_setup(REQUIRES 6.5)
    if(Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
        qt_policy(SET QTP0004 NEW)
    endif()

    if(ANDROID AND NOT TARGET Qt6::QWebpPlugin)
        message(FATAL_ERROR "Qt Image Formats is missing from the Android kit. Emotes are WebP images.")
    endif()
else()
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    find_package(Qt6 COMPONENTS Multimedia MultimediaWidgets OpenGLWidgets QUIET)
    if(Qt6Multimedia_FOUND AND Qt6MultimediaWidgets_FOUND AND Qt6OpenGLWidgets_FOUND)
        set(HAVE_MULTIMEDIA TRUE)
        message(STATUS "Qt6 Multimedia found - video player enabled")
    else()
        set(HAVE_MULTIMEDIA FALSE)
        message(STATUS "Qt6 Multimedia or OpenGLWidgets not found - video player disabled")
        message(STATUS "To enable video player, install: qt6-multimedia-dev libqt6opengl6-dev")
    endif()
endif()

include(cmake/Sources.cmake)

# Resources
set(RESOURCES
    resources/resources.qrc
)

if(MOBILE_BUILD)
    # Mobile executable with QML
    qt_add_executable(${PROJECT_NAME}
        ${CORE_SOURCES}
        ${CORE_HEADERS}
        ${MOBILE_SOURCES}
        ${MOBILE_HEADERS}
        ${RESOURCES}
    )

    if(NOT ANDROID)
        set_target_properties(${PROJECT_NAME} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    endif()

    # Add QML module with C++ types
    qt_add_qml_module(${PROJECT_NAME}
        URI StreamChat
        VERSION 1.0
        SOURCES
            src/mobile/qml_bridge.cpp
            src/mobile/qml_bridge.h
            src/mobile/chat_message_model.cpp
            src/mobile/chat_message_model.h
            src/mobile/channel_list_model.cpp
            src/mobile/channel_list_model.h
            src/mobile/account_list_model.cpp
            src/mobile/account_list_model.h
            src/mobile/video_player.cpp
            src/mobile/video_player.h
            src/mobile/opengl_video_widget_es.cpp
            src/mobile/opengl_video_widget_es.h
            src/mobile/message_painted_item.cpp
            src/mobile/message_painted_item.h
            src/mobile/exo_player_bridge.cpp
            src/mobile/exo_player_bridge.h
            src/mobile/video_texture_item.cpp
            src/mobile/video_texture_item.h
        QML_FILES
            src/qml/main.qml
            src/qml/components/TopBar.qml
            src/qml/components/TabStrip.qml
            src/qml/components/TabItem.qml
            src/qml/components/TabGrid.qml
            src/qml/components/ChannelList.qml
            src/qml/components/ChannelListItem.qml
            src/qml/components/SplitContainer.qml
            src/qml/components/SplitTreeModel.qml
            src/qml/components/ChatPane.qml
            src/qml/components/VideoPane.qml
            src/qml/components/MessageMenu.qml
            src/qml/components/DimBackground.qml
            src/qml/components/ChatInputBar.qml
            src/qml/components/EmotePicker.qml
            src/qml/components/DropZoneOverlay.qml
            src/qml/components/DragHandle.qml
            src/qml/components/SplitNodeView.qml
            src/qml/components/SwipeArea.qml
            src/qml/pages/SettingsPage.qml
            src/qml/pages/SyncPage.qml
            src/qml/pages/AccountsPage.qml
        RESOURCES
            resources/icons/menu.svg
            resources/icons/settings.svg
            resources/icons/send.svg
            resources/icons/emoji.svg
            resources/icons/close.svg
            resources/icons/pencil.svg
            resources/icons/play.svg
            resources/icons/pip.svg
    )

    target_link_libraries(${PROJECT_NAME} PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Network
        Qt6::WebSockets
        Qt6::Sql
        Qt6::Concurrent
        Qt6::Svg
        Qt6::Quick
        Qt6::QuickControls2
    )

    target_compile_definitions(${PROJECT_NAME} PRIVATE MOBILE_BUILD)

    # Video player for mobile (video_player and opengl_video_widget_es are in qt_add_qml_module SOURCES)
    if(HAVE_MULTIMEDIA)
        target_sources(${PROJECT_NAME} PRIVATE
            src/providers/twitch/twitch_video_api.cpp
            src/providers/twitch/twitch_video_api.h
            src/providers/kick/kick_video_api.cpp
            src/providers/kick/kick_video_api.h
        )
        target_link_libraries(${PROJECT_NAME} PRIVATE
            Qt6::Multimedia
            Qt6::OpenGL
        )
        target_compile_definitions(${PROJECT_NAME} PRIVATE HAVE_MULTIMEDIA)
    endif()

    # Android-specific
    if(ANDROID)
        # OpenSSL libraries for SSL/TLS support (required for WebSocket wss://)
        set(ANDROID_OPENSSL_ROOT "${CMAKE_SOURCE_DIR}/android/libs/${ANDROID_ABI}"
            CACHE PATH "Directory containing Android libcrypto_3.so and libssl_3.so")
        foreach(library libcrypto_3.so libssl_3.so)
            if(NOT EXISTS "${ANDROID_OPENSSL_ROOT}/${library}")
                message(FATAL_ERROR "Missing ${library}; set ANDROID_OPENSSL_ROOT (see README)")
            endif()
        endforeach()
        set_target_properties(${PROJECT_NAME} PROPERTIES
            QT_ANDROID_MIN_SDK_VERSION 28
            QT_ANDROID_TARGET_SDK_VERSION 36
            QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_SOURCE_DIR}/android
            QT_ANDROID_EXTRA_LIBS
                "${ANDROID_OPENSSL_ROOT}/libcrypto_3.so;${ANDROID_OPENSSL_ROOT}/libssl_3.so"
        )
        # Import QML plugins to ensure they are linked and deployed
        qt_import_qml_plugins(${PROJECT_NAME})
    endif()

else()
    # Share the production desktop implementation with UI and workflow tests.
    list(REMOVE_ITEM DESKTOP_SOURCES src/main.cpp)
    add_library(StreamChatDesktop STATIC
        ${CORE_SOURCES}
        ${CORE_HEADERS}
        ${DESKTOP_SOURCES}
        ${DESKTOP_HEADERS}
        ${RESOURCES}
    )

    target_link_libraries(StreamChatDesktop PUBLIC
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
        Qt6::WebSockets
        Qt6::Sql
        Qt6::Concurrent
        Qt6::Svg
        curl-impersonate-lib
    )

    # Ensure curl-impersonate is built before StreamChat
    if(TARGET curl-impersonate)
        add_dependencies(StreamChatDesktop curl-impersonate)
    endif()

    target_include_directories(StreamChatDesktop PUBLIC
        ${CURL_INCLUDE_DIR}
        ${CMAKE_SOURCE_DIR}/src
    )
    target_include_directories(StreamChatDesktop SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/deps/qrcodegen)

    # Video player for desktop
    if(HAVE_MULTIMEDIA)
        target_sources(StreamChatDesktop PRIVATE
            src/providers/twitch/twitch_video_api.cpp
            src/providers/twitch/twitch_video_api.h
            src/providers/kick/kick_video_api.cpp
            src/providers/kick/kick_video_api.h
            src/ui/player/stream_player_window.cpp
            src/ui/player/stream_player_window_grid.cpp
            src/ui/player/stream_player_window_drag.cpp
            src/ui/player/stream_player_window.h
            src/ui/player/player_cell_widget.cpp
            src/ui/player/player_cell_controls.cpp
            src/ui/player/player_cell_drag.cpp
            src/ui/player/player_drag_data.cpp
            src/ui/player/player_cell_widget.h
            src/ui/player/empty_cell_widget.cpp
            src/ui/player/empty_cell_widget.h
            src/ui/player/opengl_video_widget.cpp
            src/ui/player/opengl_video_widget.h
            src/ui/split/embedded_player_widget.cpp
            src/ui/split/embedded_player_widget.h
        )
        target_link_libraries(StreamChatDesktop PUBLIC
            Qt6::Multimedia
            Qt6::MultimediaWidgets
            Qt6::OpenGLWidgets
        )
        target_compile_definitions(StreamChatDesktop PUBLIC HAVE_MULTIMEDIA)
    endif()
    add_executable(${PROJECT_NAME} src/main.cpp)
    target_link_libraries(${PROJECT_NAME} PRIVATE StreamChatDesktop)

endif()

# Include directories (common)
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

if(MOBILE_BUILD)
    # Add mobile headers dir for QML type registration to find headers
    target_include_directories(${PROJECT_NAME} PRIVATE
        ${CMAKE_SOURCE_DIR}/src/mobile
    )
endif()

# Testing configuration (desktop only)
if(NOT MOBILE_BUILD)
    option(BUILD_TESTING "Build the testing tree" ON)
    option(ENABLE_TEST_MODE "Enable test mode with configurable server URLs" OFF)

    if(ENABLE_TEST_MODE)
        target_compile_definitions(StreamChatDesktop PUBLIC ENABLE_TEST_MODE)
        message(STATUS "Test mode enabled - Server URLs configurable via environment")
    endif()

    if(BUILD_TESTING)
        enable_testing()
        find_package(Qt6 REQUIRED COMPONENTS Test)
        add_subdirectory(tests)
        message(STATUS "Testing enabled - use 'ctest' to run tests")
    endif()

    # Platform-specific settings
    if(WIN32)
        set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
endif()

# Install rules (not for Android - uses APK packaging)
if(NOT ANDROID)
    install(TARGETS ${PROJECT_NAME}
        BUNDLE DESTINATION .
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

# Host QML startup and interaction regressions; Android is validated by APK builds.
if(MOBILE_BUILD AND NOT ANDROID)
    include(CTest)
    if(BUILD_TESTING)
        add_test(NAME test_qml_startup COMMAND $<TARGET_FILE:${PROJECT_NAME}> --smoke-test)
        find_program(QML_TEST_RUNNER qmltestrunner HINTS "${Qt6_DIR}/../../../bin" REQUIRED)
        add_test(NAME test_qml_split_tree COMMAND "${QML_TEST_RUNNER}"
            -input "${CMAKE_SOURCE_DIR}/tests/mobile")

        find_package(Qt6 REQUIRED COMPONENTS Test)
        add_executable(test_chat_pane_pause
            tests/mobile/test_chat_pane_pause.cpp
            src/mobile/chat_message_model.cpp
            src/mobile/message_painted_item.cpp
            ${CORE_SOURCES}
            ${CORE_HEADERS}
            ${RESOURCES}
        )
        target_include_directories(test_chat_pane_pause PRIVATE ${CMAKE_SOURCE_DIR}/src)
        target_compile_definitions(test_chat_pane_pause PRIVATE
            CHAT_PANE_QML="${CMAKE_SOURCE_DIR}/src/qml/components/ChatPane.qml")
        target_link_libraries(test_chat_pane_pause PRIVATE
            Qt6::Network Qt6::WebSockets Qt6::Sql Qt6::Concurrent Qt6::Svg
            Qt6::Quick Qt6::QuickControls2 Qt6::Test)
        add_test(NAME test_chat_pane_pause COMMAND test_chat_pane_pause)

        add_executable(test_channel_lookup
            tests/mobile/test_channel_lookup.cpp
            src/mobile/channel_lookup.cpp
            src/mobile/channel_lookup.h
        )
        target_include_directories(test_channel_lookup PRIVATE
            ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/tests)
        target_link_libraries(test_channel_lookup PRIVATE Qt6::Network Qt6::Test)
        add_test(NAME test_channel_lookup COMMAND test_channel_lookup)

        foreach(test_name test_text_composition test_split_rotation)
            add_executable(${test_name} tests/mobile/${test_name}.cpp)
            target_compile_definitions(${test_name} PRIVATE
                QML_COMPONENTS="${CMAKE_SOURCE_DIR}/src/qml/components")
            target_link_libraries(${test_name} PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Test)
            add_test(NAME ${test_name} COMMAND ${test_name})
        endforeach()

        # Away from the StreamChat module in the build directory, which would be
        # loaded instead of the QML files under test
        set_target_properties(test_chat_pane_pause test_channel_lookup test_text_composition test_split_rotation PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")

        set_tests_properties(test_qml_startup test_qml_split_tree test_chat_pane_pause
            test_channel_lookup test_text_composition test_split_rotation PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/qml-test-config;XDG_DATA_HOME=${CMAKE_BINARY_DIR}/qml-test-data"
            TIMEOUT 30)
    endif()
endif()
