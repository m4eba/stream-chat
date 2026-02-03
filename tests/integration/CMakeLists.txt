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
