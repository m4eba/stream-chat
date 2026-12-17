cmake_minimum_required(VERSION 3.16)

set(CMAKE_AUTOMOC ON)

# Unit tests for core models
add_streamchat_test(test_chat_message
    core/test_chat_message.cpp
)

add_streamchat_test(test_platform_type
    core/test_platform_type.cpp
)

add_streamchat_test(test_connection_key
    core/test_connection_key.cpp
)

add_streamchat_test(test_color_utils
    core/test_color_utils.cpp
)

# Unit tests for database layer
add_streamchat_test(test_database_init
    database/test_database_init.cpp
)

add_streamchat_test(test_account_dao
    database/test_account_dao.cpp
)

add_streamchat_test(test_channel_dao
    database/test_channel_dao.cpp
)

# Unit tests for services
add_streamchat_test(test_emote_cache
    services/test_emote_cache.cpp
)

add_streamchat_test(test_settings_manager
    services/test_settings_manager.cpp
)

# New comprehensive unit tests
add_streamchat_test(test_chat_message_edge_cases
    core/test_chat_message_edge_cases.cpp
)

add_streamchat_test(test_database_advanced
    database/test_database_advanced.cpp
)

add_streamchat_test(test_auth_security
    core/test_auth_security.cpp
)
