cmake_minimum_required(VERSION 3.16)
project(StreamChat VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)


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
    include(ExternalProject)

    set(CURL_IMPERSONATE_INSTALL_DIR ${CMAKE_BINARY_DIR}/curl-impersonate-install)

    ExternalProject_Add(curl-impersonate
        SOURCE_DIR ${CMAKE_SOURCE_DIR}/deps/curl-impersonate
        BINARY_DIR ${CMAKE_BINARY_DIR}/curl-impersonate-build
        INSTALL_DIR ${CURL_IMPERSONATE_INSTALL_DIR}
        CONFIGURE_COMMAND <SOURCE_DIR>/configure --prefix=<INSTALL_DIR>
        BUILD_COMMAND make build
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

# Core source files (shared between desktop and mobile)
set(CORE_SOURCES
    # Core
    src/core/logging.cpp

    # Core models
    src/core/models/platform_type.cpp
    src/core/models/auth_state.cpp
    src/core/models/chat_message.cpp
    src/core/models/chat_user.cpp
    src/core/models/channel.cpp
    src/core/models/emote.cpp
    src/core/models/chat_event.cpp
    src/core/models/connection_state.cpp

    # Database
    src/database/database.cpp
    src/database/account_dao.cpp
    src/database/channel_dao.cpp
    src/database/tab_dao.cpp
    src/database/message_dao.cpp
    src/database/emote_dao.cpp
    src/database/emote_usage_dao.cpp

    # Providers
    src/providers/chat_provider.cpp
    src/providers/auth_provider.cpp
    src/providers/twitch/twitch_chat_provider.cpp
    src/providers/twitch/twitch_auth_provider.cpp
    src/providers/twitch/twitch_api.cpp
    src/providers/kick/kick_chat_provider.cpp
    src/providers/kick/kick_auth_provider.cpp

    # Emotes
    src/emotes/emote_provider.cpp
    src/emotes/emote_cache.cpp
    src/emotes/betterttv_provider.cpp
    src/emotes/seventv_provider.cpp
    src/emotes/ffz_provider.cpp
    src/emotes/twitch_emote_provider.cpp
    src/emotes/kick_emote_provider.cpp
    src/emotes/twemoji.cpp

    # Services
    src/services/account_manager.cpp
    src/services/chat_tab_manager.cpp
    src/services/chat_connection_manager.cpp
    src/services/chat_logger.cpp
    src/services/channel_store.cpp
    src/services/settings_manager.cpp
    src/services/image_cache.cpp
    src/services/badge_cache.cpp
    src/services/sync_manager.cpp
    src/services/http_handler.cpp
    src/services/live_status_service.cpp

    # Split tree (data structure, shared between desktop and mobile)
    src/ui/split/split_tree.cpp

    # Message layout (shared - uses QPainter which works on both desktop and mobile)
    src/ui/chat/message_layout_element.cpp
    src/ui/chat/message_layout.cpp
)

set(CORE_HEADERS
    # Core
    src/core/logging.h

    # Core models
    src/core/models/platform_type.h
    src/core/models/auth_state.h
    src/core/models/chat_message.h
    src/core/models/chat_user.h
    src/core/models/channel.h
    src/core/models/emote.h
    src/core/models/chat_event.h
    src/core/models/connection_state.h
    src/core/color_utils.h

    # Database
    src/database/database.h
    src/database/account_dao.h
    src/database/channel_dao.h
    src/database/tab_dao.h
    src/database/message_dao.h
    src/database/emote_dao.h
    src/database/emote_usage_dao.h

    # Providers
    src/providers/chat_provider.h
    src/providers/auth_provider.h
    src/providers/twitch/twitch_chat_provider.h
    src/providers/twitch/twitch_auth_provider.h
    src/providers/twitch/twitch_api.h
    src/providers/kick/kick_chat_provider.h
    src/providers/kick/kick_auth_provider.h

    # Emotes
    src/emotes/emote_provider.h
    src/emotes/emote_cache.h
    src/emotes/betterttv_provider.h
    src/emotes/seventv_provider.h
    src/emotes/ffz_provider.h
    src/emotes/twitch_emote_provider.h
    src/emotes/twemoji.h

    # Services
    src/services/account_manager.h
    src/services/chat_tab_manager.h
    src/services/chat_connection_manager.h
    src/services/settings_manager.h
    src/services/image_cache.h
    src/services/badge_cache.h
    src/services/sync_manager.h
    src/services/http_handler.h
    src/services/live_status_service.h

    # Split tree (data structure, shared)
    src/ui/split/split_tree.h

    # Message layout (shared)
    src/ui/chat/message_layout_element.h
    src/ui/chat/message_layout.h
)

# Desktop-only sources
set(DESKTOP_SOURCES
    src/main.cpp
    src/core/single_instance.cpp
    src/services/curl_multi_handler.cpp
    src/services/window_manager.cpp

    # UI - Widgets
    src/ui/main_window.cpp
    src/ui/chat_window.cpp
    src/ui/tab_chat_widget.cpp
    src/ui/chat_widget.cpp
    src/ui/chat_message_widget.cpp
    src/ui/chat_input.cpp
    src/ui/channel_sidebar.cpp
    src/ui/add_account_dialog.cpp
    src/ui/chat_tab_bar.cpp
    src/ui/flow_layout.cpp
    src/ui/flow_tab_bar.cpp
    src/ui/login_dialog.cpp
    src/ui/settings_dialog.cpp
    src/ui/join_channel_dialog.cpp
    src/ui/emote_widget.cpp
    src/ui/emote_picker.cpp
    src/ui/emote_grid_widget.cpp
    src/ui/badge_widget.cpp
    src/ui/user_badge_widget.cpp

    # UI - Custom painted chat view (message_layout is in CORE_SOURCES)
    src/ui/chat/chat_paint_view.cpp

    # UI - Split view (split_tree is in CORE)
    src/ui/split/split_pane_header.cpp
    src/ui/split/split_pane.cpp
    src/ui/split/split_node.cpp
    src/ui/split/split_container.cpp
)

set(DESKTOP_HEADERS
    src/core/single_instance.h
    src/services/curl_multi_handler.h
    src/services/window_manager.h

    # UI
    src/ui/main_window.h
    src/ui/chat_window.h
    src/ui/tab_chat_widget.h
    src/ui/chat_widget.h
    src/ui/chat_message_widget.h
    src/ui/chat_input.h
    src/ui/channel_sidebar.h
    src/ui/add_account_dialog.h
    src/ui/chat_tab_bar.h
    src/ui/flow_layout.h
    src/ui/flow_tab_bar.h
    src/ui/login_dialog.h
    src/ui/settings_dialog.h
    src/ui/join_channel_dialog.h
    src/ui/emote_widget.h
    src/ui/emote_picker.h
    src/ui/emote_grid_widget.h
    src/ui/badge_widget.h
    src/ui/user_badge_widget.h

    # UI - Custom painted chat view (message_layout headers are in CORE_HEADERS)
    src/ui/chat/chat_paint_view.h

    # UI - Split view (split_tree is in CORE)
    src/ui/split/split_pane_header.h
    src/ui/split/split_pane.h
    src/ui/split/split_node.h
    src/ui/split/split_container.h
)

# Mobile-only sources (non-QML types only, QML types go in qt_add_qml_module)
set(MOBILE_SOURCES
    src/mobile/main_mobile.cpp
    src/mobile/http_client.cpp
)

set(MOBILE_HEADERS
    src/mobile/http_client.h
)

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
            src/qml/components/ChatPane.qml
            src/qml/components/VideoPane.qml
            src/qml/components/PaneHeader.qml
            src/qml/components/MessageDelegate.qml
            src/qml/components/ChatInputBar.qml
            src/qml/components/EmotePicker.qml
            src/qml/components/DropZoneOverlay.qml
            src/qml/components/DragHandle.qml
            src/qml/components/SplitNodeView.qml
            src/qml/pages/ChatPage.qml
            src/qml/pages/SettingsPage.qml
            src/qml/pages/SyncPage.qml
            src/qml/pages/AccountsPage.qml
        RESOURCES
            resources/icons/menu.svg
            resources/icons/settings.svg
            resources/icons/send.svg
            resources/icons/emoji.svg
            resources/icons/close.svg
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
        set(OPENSSL_ROOT_DIR ${CMAKE_SOURCE_DIR}/android/libs/${ANDROID_ABI})
        set_target_properties(${PROJECT_NAME} PROPERTIES
            QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_SOURCE_DIR}/android
            QT_ANDROID_EXTRA_LIBS
                "${OPENSSL_ROOT_DIR}/libcrypto_3.so;${OPENSSL_ROOT_DIR}/libssl_3.so"
        )
        # Import QML plugins to ensure they are linked and deployed
        qt_import_qml_plugins(${PROJECT_NAME})
    endif()

else()
    # Desktop executable with Widgets
    add_executable(${PROJECT_NAME}
        ${CORE_SOURCES}
        ${CORE_HEADERS}
        ${DESKTOP_SOURCES}
        ${DESKTOP_HEADERS}
        ${RESOURCES}
    )

    target_link_libraries(${PROJECT_NAME} PRIVATE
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
    add_dependencies(${PROJECT_NAME} curl-impersonate)

    target_include_directories(${PROJECT_NAME} PRIVATE
        ${CURL_INCLUDE_DIR}
    )

    # Video player for desktop
    if(HAVE_MULTIMEDIA)
        target_sources(${PROJECT_NAME} PRIVATE
            src/providers/twitch/twitch_video_api.cpp
            src/providers/twitch/twitch_video_api.h
            src/providers/kick/kick_video_api.cpp
            src/providers/kick/kick_video_api.h
            src/ui/player/stream_player_window.cpp
            src/ui/player/stream_player_window.h
            src/ui/player/player_cell_widget.cpp
            src/ui/player/player_cell_widget.h
            src/ui/player/empty_cell_widget.cpp
            src/ui/player/empty_cell_widget.h
            src/ui/player/opengl_video_widget.cpp
            src/ui/player/opengl_video_widget.h
            src/ui/split/embedded_player_widget.cpp
            src/ui/split/embedded_player_widget.h
        )
        target_link_libraries(${PROJECT_NAME} PRIVATE
            Qt6::Multimedia
            Qt6::MultimediaWidgets
            Qt6::OpenGLWidgets
        )
        target_compile_definitions(${PROJECT_NAME} PRIVATE HAVE_MULTIMEDIA)
    endif()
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
        target_compile_definitions(${PROJECT_NAME} PRIVATE ENABLE_TEST_MODE)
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
