cmake_minimum_required(VERSION 3.16)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Application source files needed for fixtures
set(APP_SOURCES
    # Core models
    ${CMAKE_SOURCE_DIR}/src/core/models/chat_message.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/chat_user.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/emote.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/channel.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/platform_type.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/chat_event.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/connection_state.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/auth_state.cpp
    ${CMAKE_SOURCE_DIR}/src/core/logging.cpp

    # Database
    ${CMAKE_SOURCE_DIR}/src/database/database.cpp
    ${CMAKE_SOURCE_DIR}/src/database/database_migrations.cpp
    ${CMAKE_SOURCE_DIR}/src/database/account_dao.cpp
    ${CMAKE_SOURCE_DIR}/src/database/channel_dao.cpp
    ${CMAKE_SOURCE_DIR}/src/database/tab_dao.cpp
    ${CMAKE_SOURCE_DIR}/src/database/message_dao.cpp
    ${CMAKE_SOURCE_DIR}/src/database/emote_dao.cpp
    ${CMAKE_SOURCE_DIR}/src/database/emote_usage_dao.cpp

    # Providers (needed for MockChatProvider)
    ${CMAKE_SOURCE_DIR}/src/providers/chat_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/auth_provider.cpp

    # Services
    ${CMAKE_SOURCE_DIR}/src/services/settings_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/services/settings_manager_language.cpp
)

# Test helpers library
add_library(test_helpers STATIC
    ${APP_SOURCES}
    helpers/qt_test_helpers.cpp
    helpers/database_test_helper.cpp
    helpers/mock_chat_provider.cpp
    helpers/signal_spy_helpers.cpp
    fixtures/message_fixtures.cpp
    fixtures/channel_fixtures.cpp
    fixtures/emote_fixtures.cpp
    fixtures/database_fixtures.cpp
)

target_link_libraries(test_helpers PUBLIC
    Qt6::Core
    Qt6::Test
    Qt6::Widgets
    Qt6::Network
    Qt6::WebSockets
    Qt6::Sql
)

target_include_directories(test_helpers PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/src
    ${CURL_INCLUDE_DIR}
)

# Instead of the servers for local models
add_executable(fake_model_server helpers/fake_model_server.cpp)
target_link_libraries(fake_model_server PRIVATE Qt6::Core Qt6::Network)
target_include_directories(fake_model_server PRIVATE ${CMAKE_SOURCE_DIR}/src)
function(use_fake_model_server test_name)
    add_dependencies(${test_name} fake_model_server)
    target_compile_definitions(${test_name} PRIVATE FAKE_MODEL_SERVER="$<TARGET_FILE:fake_model_server>")
endfunction()

# The real one, for tests with a fake service
function(use_translation_server test_name)
    add_dependencies(${test_name} StreamChatTranslator)
    target_compile_definitions(${test_name} PRIVATE TRANSLATION_SERVER="$<TARGET_FILE:StreamChatTranslator>")
endfunction()

if(WIN32)
    # An object library, because nothing calls it: it registers itself with Qt
    add_library(windows_test_isolation OBJECT helpers/windows_test_isolation.cpp)
    target_link_libraries(windows_test_isolation PRIVATE Qt6::Core)
endif()

# Function to create test executables
function(add_streamchat_test test_name source_file)
    add_executable(${test_name} ${source_file} ${ARGN})

    target_link_libraries(${test_name} PRIVATE
        Qt6::Test
        Qt6::Core
        Qt6::Widgets
        Qt6::Network
        Qt6::WebSockets
        Qt6::Sql
        test_helpers
    )

    target_include_directories(${test_name} PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CURL_INCLUDE_DIR}
    )

    add_test(NAME ${test_name} COMMAND ${test_name})

    # Run tests with offscreen platform
    set_tests_properties(${test_name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/${test_name}-config;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/${test_name}-data"
        TIMEOUT 60
    )
    if(WIN32)
        target_link_libraries(${test_name} PRIVATE windows_test_isolation)
        # Windows looks for libcurl-impersonate.dll next to the program or in PATH
        set_tests_properties(${test_name} PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CMAKE_BINARY_DIR}")
    endif()
endfunction()

# Unit tests
add_subdirectory(unit)

# Integration tests
add_subdirectory(integration)

# GUI and E2E tests run on private Xvfb displays, so only on Linux (see GUI_TESTS.md)
set(DESKTOP_TESTS OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(DESKTOP_TESTS ON)
    include(${CMAKE_CURRENT_SOURCE_DIR}/desktop_tests.cmake)
endif()
add_subdirectory(ui)
if(DESKTOP_TESTS)
    add_subdirectory(e2e)
endif()
