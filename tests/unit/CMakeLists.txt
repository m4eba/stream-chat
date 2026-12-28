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
    ${CMAKE_SOURCE_DIR}/src/emotes/emote_cache.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/emote_cache_accounts.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/emote_cache_disk.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/emote_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/betterttv_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/seventv_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/ffz_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/twitch_emote_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/kick_emote_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/emotes/kick_subscriptions.cpp
    ${CMAKE_SOURCE_DIR}/src/services/http_handler.cpp
)
target_compile_definitions(test_emote_cache PRIVATE MOBILE_BUILD)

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

add_streamchat_test(test_message_query core/test_message_query.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/message_query.cpp)
set(CHAT_LOG_SOURCES
    ${CMAKE_SOURCE_DIR}/src/core/models/message_query.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/message_matcher.cpp
    ${CMAKE_SOURCE_DIR}/src/services/chat_log_search.cpp
    ${CMAKE_SOURCE_DIR}/src/services/log_file.cpp
    ${CMAKE_SOURCE_DIR}/src/services/log_context.cpp
    ${CMAKE_SOURCE_DIR}/src/services/log_translations.cpp
    ${CMAKE_SOURCE_DIR}/src/services/log_window.cpp
    ${CMAKE_SOURCE_DIR}/src/services/chat_logger.cpp
    ${CMAKE_SOURCE_DIR}/src/services/badge_cache.cpp
    ${CMAKE_SOURCE_DIR}/src/services/http_handler.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/kick/kick_message.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/twitch/twitch_message.cpp)
foreach(name chat_log_search log_context log_translations)
    add_streamchat_test(test_${name} services/test_${name}.cpp ${CHAT_LOG_SOURCES})
    target_compile_definitions(test_${name} PRIVATE MOBILE_BUILD)
    target_link_libraries(test_${name} PRIVATE Qt6::Concurrent)
endforeach()
add_streamchat_test(test_split_tree core/test_split_tree.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/view_key.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/split/split_tree.cpp)
add_streamchat_test(test_player_drag_data core/test_player_drag_data.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/player/player_drag_data.cpp)
add_streamchat_test(test_message_dao database/test_message_dao.cpp)
add_streamchat_test(test_chat_logger services/test_chat_logger.cpp
    ${CMAKE_SOURCE_DIR}/src/services/chat_logger.cpp)
add_streamchat_test(test_account_manager services/test_account_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/services/account_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/twitch/twitch_auth_provider.cpp
    ${CMAKE_SOURCE_DIR}/src/providers/kick/kick_auth_provider.cpp)

# Captions and translation
add_streamchat_test(test_speech_segmenter captions/test_speech_segmenter.cpp
    ${CMAKE_SOURCE_DIR}/src/whisper/speech_segmenter.cpp)
add_streamchat_test(test_speech_detection captions/test_speech_detection.cpp
    ${CMAKE_SOURCE_DIR}/src/whisper/speech_detection.cpp)
add_streamchat_test(test_speaker_turns captions/test_speaker_turns.cpp
    ${CMAKE_SOURCE_DIR}/src/captions/speaker_turns.cpp)
add_streamchat_test(test_heard_time captions/test_heard_time.cpp)
add_streamchat_test(test_streamed_phrase captions/test_streamed_phrase.cpp
    ${CMAKE_SOURCE_DIR}/src/whisper/streamed_phrase.cpp)
add_streamchat_test(test_translation translation/test_translation.cpp
    ${CMAKE_SOURCE_DIR}/src/translation_server/service_translator.cpp
    ${CMAKE_SOURCE_DIR}/src/translation_server/api_translators.cpp
    ${CMAKE_SOURCE_DIR}/src/translation_server/cli_translators.cpp
    ${CMAKE_SOURCE_DIR}/src/translation/translation_client.cpp
    ${CMAKE_SOURCE_DIR}/src/translation/translation_queue.cpp
    ${CMAKE_SOURCE_DIR}/src/local_models/local_model.cpp
    ${CMAKE_SOURCE_DIR}/src/core/caption_trace.cpp
    ${CMAKE_SOURCE_DIR}/src/local_models/model_server.cpp
    ${CMAKE_SOURCE_DIR}/src/local_models/model_stats.cpp)
add_streamchat_test(test_translation_models translation/test_translation_models.cpp
    ${CMAKE_SOURCE_DIR}/src/translation/translation_models.cpp)
add_streamchat_test(test_model_stats captions/test_model_stats.cpp
    ${CMAKE_SOURCE_DIR}/src/local_models/model_stats.cpp)
use_fake_model_server(test_translation)
use_translation_server(test_translation)
