cmake_minimum_required(VERSION 3.16)

set(CMAKE_AUTOMOC ON)

# Integration tests
add_streamchat_test(test_chat_flow
    test_chat_flow.cpp
)

add_streamchat_test(test_connection_lifecycle
    test_connection_lifecycle.cpp
)

add_streamchat_test(test_emote_parsing
    test_emote_parsing.cpp
)

add_streamchat_test(test_message_persistence
    test_message_persistence.cpp
)

add_streamchat_test(test_emote_providers
    test_emote_providers.cpp
)

add_streamchat_test(test_multi_platform_integration
    test_multi_platform_integration.cpp
)

add_streamchat_test(test_emote_message_integration
    test_emote_message_integration.cpp
)

add_streamchat_test(test_connection_resilience
    test_connection_resilience.cpp
)

add_streamchat_test(test_concurrent_connections
    test_concurrent_connections.cpp
)

add_streamchat_test(test_message_persistence_integration
    test_message_persistence_integration.cpp
)

# New comprehensive test suites
add_streamchat_test(test_advanced_features
    test_advanced_features.cpp
)

add_streamchat_test(test_performance
    test_performance.cpp
)

add_streamchat_test(test_platform_features
    test_platform_features.cpp
)

add_streamchat_test(test_emote_badges
    test_emote_badges.cpp
)

add_streamchat_test(test_network_resilience
    test_network_resilience.cpp
)

add_streamchat_test(test_message_processing
    test_message_processing.cpp
)

add_streamchat_test(test_data_persistence
    test_data_persistence.cpp
)

add_streamchat_test(test_kick_chat_send
    test_kick_chat_send.cpp
)

add_streamchat_test(test_oauth_flow
    test_oauth_flow.cpp
)

# Exercise the production provider against local HTTP and Pusher servers.
# The Qt HTTP implementation also used by Android avoids an external curl build.
add_streamchat_test(test_kick_protocol
    test_kick_protocol.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/kick/kick_chat_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/kick/kick_chat_send.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/kick/kick_message.cpp
    ${CMAKE_SOURCE_DIR}/src/services/http_handler.cpp
)
target_compile_definitions(test_kick_protocol PRIVATE
    MOBILE_BUILD
    TEST_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures"
)

add_streamchat_test(test_channel_pictures
    test_channel_pictures.cpp
    ${CMAKE_SOURCE_DIR}/src/services/channel_picture_updater.cpp
    ${CMAKE_SOURCE_DIR}/src/services/channel_store.cpp
    ${CMAKE_SOURCE_DIR}/src/services/http_handler.cpp
)
target_compile_definitions(test_channel_pictures PRIVATE MOBILE_BUILD)

add_streamchat_test(test_twitch_protocol
    test_twitch_protocol.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/twitch/twitch_chat_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/twitch/twitch_irc_parser.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/twitch/twitch_message.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/twitch/twitch_api.cpp
    ${CMAKE_SOURCE_DIR}/src/services/badge_cache.cpp
    ${CMAKE_SOURCE_DIR}/src/services/http_handler.cpp
)
target_compile_definitions(test_twitch_protocol PRIVATE MOBILE_BUILD)

add_streamchat_test(test_http_handler
    test_http_handler.cpp
    ${CMAKE_SOURCE_DIR}/src/services/http_handler.cpp
    ${CMAKE_SOURCE_DIR}/src/services/curl_multi_handler.cpp
)
target_link_libraries(test_http_handler PRIVATE curl-impersonate-lib)
