# Core source files
set(CORE_SOURCES
    # Core
    src/core/caption_trace.cpp
    src/core/logging.cpp

    # Core models
    src/core/models/platform_type.cpp
    src/core/models/auth_state.cpp
    src/core/models/chat_message.cpp
    src/core/models/chat_user.cpp
    src/core/models/channel.cpp
    src/core/models/message_query.cpp
    src/core/models/message_matcher.cpp
    src/core/models/emote.cpp
    src/core/models/chat_event.cpp
    src/core/models/connection_state.cpp
    src/core/models/view_key.cpp

    # Database
    src/database/database.cpp
    src/database/database_migrations.cpp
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
    src/providers/twitch/twitch_irc_parser.cpp
    src/providers/twitch/twitch_message.cpp
    src/providers/twitch/twitch_auth_provider.cpp
    src/providers/twitch/twitch_api.cpp
    src/providers/kick/kick_chat_provider.cpp
    src/providers/kick/kick_chat_send.cpp
    src/providers/kick/kick_message.cpp
    src/providers/kick/kick_auth_provider.cpp

    # Emotes
    src/emotes/emote_provider.cpp
    src/emotes/emote_cache.cpp
    src/emotes/emote_cache_accounts.cpp
    src/emotes/emote_cache_disk.cpp
    src/emotes/betterttv_provider.cpp
    src/emotes/seventv_provider.cpp
    src/emotes/ffz_provider.cpp
    src/emotes/twitch_emote_provider.cpp
    src/emotes/kick_emote_provider.cpp
    src/emotes/kick_subscriptions.cpp
    src/emotes/twemoji.cpp

    # Services
    src/services/account_manager.cpp
    src/services/login_callback_server.cpp
    src/services/mention_detector.cpp
    src/services/chat_tab_manager.cpp
    src/services/chat_connection_manager.cpp
    src/services/chat_history.cpp
    src/services/chat_logger.cpp
    src/services/chat_log_search.cpp
    src/services/log_file.cpp
    src/services/log_translations.cpp
    src/services/log_window.cpp
    src/services/log_context.cpp
    src/services/live_filters.cpp
    src/services/message_fragments.cpp
    src/services/channel_picture_updater.cpp
    src/services/channel_store.cpp
    src/services/settings_manager.cpp
    src/services/settings_manager_language.cpp
    src/services/image_cache.cpp
    src/services/badge_cache.cpp
    src/services/http_handler.cpp
    src/services/view_types.cpp

    # Translation
    src/translation/translation_client.cpp
    src/translation/translation_models.cpp
    src/translation/translation_queue.cpp
    src/translation/chat_translator.cpp
    src/translation/input_translator.cpp

    # VODs
    src/vod/vod_api.cpp
    src/vod/twitch_vods.cpp
    src/vod/kick_vods.cpp
    src/vod/vod_session.cpp
    src/vod/vod_list_session.cpp
    src/vod/replay_source.cpp
    src/vod/twitch_replay.cpp
    src/vod/kick_replay.cpp
    src/vod/log_replay.cpp
    src/vod/chat_replay.cpp
    src/vod/storyboards.cpp

    # Split tree (data structure)
    src/ui/split/split_tree.cpp

    # Message layout (QPainter)
    src/ui/chat/message_layout_element.cpp
    src/ui/chat/message_layout.cpp
)

set(CORE_HEADERS
    # Core
    src/core/caption_trace.h
    src/core/logging.h
    src/core/network_urls.h

    # Core models
    src/core/models/platform_type.h
    src/core/models/auth_state.h
    src/core/models/chat_message.h
    src/core/models/chat_user.h
    src/core/models/channel.h
    src/core/models/message_query.h
    src/core/models/message_matcher.h
    src/core/models/emote.h
    src/core/models/chat_event.h
    src/core/models/connection_state.h
    src/core/models/view_key.h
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
    src/providers/twitch/twitch_message.h
    src/providers/twitch/twitch_auth_provider.h
    src/providers/twitch/twitch_api.h
    src/providers/kick/kick_chat_provider.h
    src/providers/kick/kick_message.h
    src/providers/kick/kick_auth_provider.h

    # Emotes
    src/emotes/emote_provider.h
    src/emotes/emote_cache.h
    src/emotes/betterttv_provider.h
    src/emotes/seventv_provider.h
    src/emotes/ffz_provider.h
    src/emotes/twitch_emote_provider.h
    src/emotes/kick_subscriptions.h
    src/emotes/twemoji.h

    # Services
    src/services/account_manager.h
    src/services/login_callback_server.h
    src/services/mention_detector.h
    src/services/chat_tab_manager.h
    src/services/chat_connection_manager.h
    src/services/chat_log_search.h
    src/services/log_file.h
    src/services/log_translations.h
    src/services/log_window.h
    src/services/log_context.h
    src/services/live_filters.h
    src/services/message_fragments.h
    src/services/settings_manager.h
    src/services/image_cache.h
    src/services/badge_cache.h
    src/services/http_handler.h
    src/services/view_types.h

    # Translation
    src/translation/translator.h
    src/translation/translation_client.h
    src/translation/translation_models.h
    src/translation/translation_queue.h
    src/translation/chat_translator.h
    src/translation/input_translator.h

    # VODs
    src/vod/vod_api.h
    src/vod/vod_session.h
    src/vod/vod_list_session.h
    src/vod/vod_views.h
    src/vod/replay_source.h
    src/vod/twitch_replay.h
    src/vod/kick_replay.h
    src/vod/log_replay.h
    src/vod/chat_replay.h
    src/vod/storyboards.h

    # Split tree (data structure)
    src/ui/split/split_tree.h

    # Message layout
    src/ui/chat/message_layout_element.h
    src/ui/chat/message_layout.h
)

# Desktop sources
set(DESKTOP_SOURCES
    src/main.cpp
    src/core/single_instance.cpp
    src/services/curl_multi_handler.cpp
    src/services/kick_browser_login.cpp
    src/services/window_manager.cpp

    # UI - Widgets
    src/ui/main_window.cpp
    src/ui/chat_window.cpp
    src/ui/full_screen.cpp
    src/ui/tab_chat_widget.cpp
    src/ui/tab_underline.cpp
    src/ui/account_icon.cpp
    src/ui/account_status.cpp
    src/ui/account_tile.cpp
    src/ui/app_font.cpp
    src/ui/chat_widget.cpp
    src/ui/chat_input.cpp
    src/ui/input_translation.cpp
    src/ui/language_chip.cpp
    src/ui/channel_sidebar.cpp
    src/ui/add_account_dialog.cpp
    src/ui/chat_tab_bar.cpp
    src/ui/flow_layout.cpp
    src/ui/flow_tab_bar.cpp
    src/ui/flow_tab_drag.cpp
    src/ui/flow_tab_style.cpp
    src/ui/tear_off_drag.cpp
    src/ui/channel_live_indicator.cpp
    src/ui/app_menu.cpp
    src/ui/play_button.cpp
    src/ui/translate_button.cpp
    src/ui/stream_preview.cpp
    src/ui/login_dialog.cpp
    src/ui/settings_dialog.cpp
    src/ui/language_settings_page.cpp
    src/ui/model_download_widget.cpp
    src/local_models/local_model.cpp
    src/local_models/model_server.cpp
    src/local_models/model_stats.cpp
    src/ui/join_channel_dialog.cpp
    src/ui/emote_picker.cpp
    src/ui/kick_session_dialog.cpp
    src/ui/emote_grid_widget.cpp
    src/ui/badge_widget.cpp
    src/ui/search/search_bar.cpp
    src/ui/search/query_view.cpp
    src/ui/search/history_view.cpp
    src/ui/search/filter_view.cpp
    src/ui/search/filter_window.cpp

    # UI - Custom painted chat view (message_layout is in CORE_SOURCES)
    src/ui/chat/chat_paint_view.cpp
    src/ui/chat/find_bar.cpp

    # UI - Split view (split_tree is in CORE)
    src/ui/vod/vod_timeline.cpp
    src/ui/vod/vod_thumbnail.cpp
    src/ui/vod/vod_item.cpp
    src/ui/vod/vod_browser.cpp
    src/ui/vod/replay_chat_pane.cpp
    src/ui/vod/replay_settings_button.cpp
    src/ui/split/split_pane_header.cpp
    src/ui/split/split_pane.cpp
    src/ui/split/drop_highlight.cpp
    src/ui/split/split_node.cpp
    src/ui/split/split_container.cpp
    src/ui/split/split_container_drop.cpp
    src/ui/split/chat_pane.cpp
    src/ui/split/register_views.cpp
    src/ui/split/view_drag.cpp
    src/ui/views/history_chart.cpp
    src/ui/views/model_status_card.cpp
    src/ui/views/model_status_view.cpp
)

set(DESKTOP_HEADERS
    src/core/single_instance.h
    src/services/curl_multi_handler.h
    src/services/kick_browser_login.h
    src/services/window_manager.h

    # UI
    src/ui/main_window.h
    src/ui/chat_window.h
    src/ui/full_screen.h
    src/ui/tab_chat_widget.h
    src/ui/tab_underline.h
    src/ui/account_icon.h
    src/ui/account_status.h
    src/ui/account_tile.h
    src/ui/app_font.h
    src/ui/chat_widget.h
    src/ui/chat_input.h
    src/ui/input_translation.h
    src/ui/language_chip.h
    src/ui/channel_sidebar.h
    src/ui/add_account_dialog.h
    src/ui/chat_tab_bar.h
    src/ui/flow_layout.h
    src/ui/flow_tab_bar.h
    src/ui/tear_off_drag.h
    src/ui/channel_live_indicator.h
    src/ui/login_dialog.h
    src/ui/settings_dialog.h
    src/ui/form_labels.h
    src/ui/language_settings_page.h
    src/ui/model_download_widget.h
    src/local_models/frames.h
    src/local_models/local_model.h
    src/local_models/model_server.h
    src/local_models/model_stats.h
    src/ui/join_channel_dialog.h
    src/ui/emote_picker.h
    src/ui/kick_session_dialog.h
    src/ui/emote_grid_widget.h
    src/ui/badge_widget.h
    src/ui/search/search_bar.h
    src/ui/search/search_style.h
    src/ui/search/query_view.h
    src/ui/search/history_view.h
    src/ui/search/filter_view.h
    src/ui/search/filter_window.h
    src/ui/elided_label.h
    src/ui/state_icon.h
    src/ui/app_menu.h
    src/ui/play_button.h
    src/ui/translate_button.h
    src/ui/stream_preview.h

    # UI - Custom painted chat view (message_layout headers are in CORE_HEADERS)
    src/ui/chat/chat_paint_view.h
    src/ui/chat/find_bar.h

    # UI - Split view (split_tree is in CORE)
    src/ui/vod/vod_timeline.h
    src/ui/vod/vod_thumbnail.h
    src/ui/vod/vod_item.h
    src/ui/vod/vod_browser.h
    src/ui/vod/replay_chat_pane.h
    src/ui/vod/replay_settings_button.h
    src/ui/split/split_pane_header.h
    src/ui/split/split_pane.h
    src/ui/split/split_node.h
    src/ui/split/split_container.h
    src/ui/split/pane_view.h
    src/ui/split/chat_pane.h
    src/ui/split/register_views.h
    src/ui/split/drop_highlight.h
    src/ui/split/view_drag.h
    src/ui/views/history_chart.h
    src/ui/views/model_status_card.h
    src/ui/views/model_status_view.h
)
