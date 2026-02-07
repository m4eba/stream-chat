cmake_minimum_required(VERSION 3.16)
project(StreamChat VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Build curl-impersonate as external project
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

# Find Qt packages
find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    WebSockets
    Sql
    Concurrent
    Svg
)

# Find optional multimedia packages for video player
find_package(Qt6 COMPONENTS Multimedia MultimediaWidgets OpenGLWidgets QUIET)
if(Qt6Multimedia_FOUND AND Qt6MultimediaWidgets_FOUND AND Qt6OpenGLWidgets_FOUND)
    set(HAVE_MULTIMEDIA TRUE)
    message(STATUS "Qt6 Multimedia found - video player enabled")
else()
    set(HAVE_MULTIMEDIA FALSE)
    message(STATUS "Qt6 Multimedia or OpenGLWidgets not found - video player disabled")
    message(STATUS "To enable video player, install: qt6-multimedia-dev libqt6opengl6-dev")
endif()

# Source files
set(SOURCES
    src/main.cpp

    # Core
    src/core/logging.cpp
    src/core/single_instance.cpp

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
    src/providers/twitch/twitch_video_api.cpp
    src/providers/kick/kick_chat_provider.cpp
    src/providers/kick/kick_auth_provider.cpp
    src/providers/kick/kick_video_api.cpp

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
    src/services/curl_multi_handler.cpp
    src/services/window_manager.cpp

    # UI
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

    # UI - Custom painted chat view
    src/ui/chat/message_layout_element.cpp
    src/ui/chat/message_layout.cpp
    src/ui/chat/chat_paint_view.cpp

    # UI - Split view
    src/ui/split/split_tree.cpp
    src/ui/split/split_pane_header.cpp
    src/ui/split/split_pane.cpp
    src/ui/split/split_node.cpp
    src/ui/split/split_container.cpp

)

set(HEADERS
    # Core
    src/core/logging.h
    src/core/single_instance.h

    # Core models
    src/core/models/platform_type.h
    src/core/models/auth_state.h
    src/core/models/chat_message.h
    src/core/models/chat_user.h
    src/core/models/channel.h
    src/core/models/emote.h
    src/core/models/chat_event.h
    src/core/models/connection_state.h

    # Core utils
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
    src/providers/twitch/twitch_video_api.h
    src/providers/kick/kick_chat_provider.h
    src/providers/kick/kick_auth_provider.h
    src/providers/kick/kick_video_api.h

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

    # UI - Custom painted chat view
    src/ui/chat/message_layout_element.h
    src/ui/chat/message_layout.h
    src/ui/chat/chat_paint_view.h

    # UI - Split view
    src/ui/split/split_tree.h
    src/ui/split/split_pane_header.h
    src/ui/split/split_pane.h
    src/ui/split/split_node.h
    src/ui/split/split_container.h

)

# Resources
set(RESOURCES
    resources/resources.qrc
)

# Create executable
add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS} ${RESOURCES})

# Link Qt libraries and curl-impersonate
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

# Add video player sources and link multimedia if available
if(HAVE_MULTIMEDIA)
    target_sources(${PROJECT_NAME} PRIVATE
        src/providers/twitch/twitch_video_api.cpp
        src/providers/twitch/twitch_video_api.h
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

# Ensure curl-impersonate is built before StreamChat
add_dependencies(${PROJECT_NAME} curl-impersonate)

# Include directories
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CURL_INCLUDE_DIR}
)

# Testing configuration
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

# Install rules
install(TARGETS ${PROJECT_NAME}
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
