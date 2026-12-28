cmake_minimum_required(VERSION 3.16)

set(CMAKE_AUTOMOC ON)

add_streamchat_test(test_flow_layout test_flow_layout.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/flow_layout.cpp)
add_streamchat_test(test_channel_live_indicator test_channel_live_indicator.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/channel_live_indicator.cpp
    ${CMAKE_SOURCE_DIR}/src/services/channel_store.cpp)

if(NOT DESKTOP_TESTS)
    return()
endif()

# GUI tests

if(HAVE_MULTIMEDIA)
    add_desktop_test(test_drag_drop_panes test_drag_drop_panes.cpp)
    add_desktop_test(test_drag_outside test_drag_outside.cpp)
    add_dependencies(test_drag_outside foreign_drop_target)
    target_compile_definitions(test_drag_outside PRIVATE
        FOREIGN_DROP_TARGET="$<TARGET_FILE:foreign_drop_target>")
    set_tests_properties(test_drag_outside PROPERTIES TIMEOUT 180)  # Many real mouse drags
    add_desktop_test(test_stream_player test_stream_player.cpp)
    target_compile_definitions(test_stream_player PRIVATE
        STREAM_FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures/stream/")

    foreach(name test_vods test_vod_chat_button)
        add_desktop_test(${name} ${name}.cpp)
        target_compile_definitions(${name} PRIVATE STREAM_FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures/stream/")
    endforeach()

    add_desktop_test(test_captions test_captions.cpp)
    use_fake_model_server(test_captions)
    use_translation_server(test_captions)
    add_desktop_test(test_model_status test_model_status.cpp)
    use_fake_model_server(test_model_status)
endif()

add_desktop_test(test_flow_tab_bar_ui
    test_flow_tab_bar_ui.cpp
)

add_desktop_test(test_chat_input_widget
    test_chat_input_widget.cpp
)

add_desktop_test(test_channel_sidebar_ui
    test_channel_sidebar_ui.cpp
)

add_desktop_test(test_settings_ui
    test_settings_ui.cpp
)

# New comprehensive UI tests
add_desktop_test(test_view_types
    test_view_types.cpp
)

add_desktop_test(test_full_screen
    test_full_screen.cpp
)

add_desktop_test(test_chat_features
    test_chat_features.cpp
)

add_desktop_test(test_chat_translation
    test_chat_translation.cpp
)
use_translation_server(test_chat_translation)

add_desktop_test(test_input_translation
    test_input_translation.cpp
)
use_translation_server(test_input_translation)

add_desktop_test(test_add_account
    test_add_account.cpp
)

add_desktop_test(test_subscriber_emotes
    test_subscriber_emotes.cpp
)

add_desktop_test(test_restored_messages
    test_restored_messages.cpp
)

add_desktop_test(test_split_pane_advanced
    test_split_pane_advanced.cpp
)

add_desktop_test(test_drop_preview
    test_drop_preview.cpp
)

add_desktop_test(test_vod_data
    test_vod_data.cpp
)
use_translation_server(test_vod_data)

add_streamchat_test(test_vod_timeline test_vod_timeline.cpp)
target_link_libraries(test_vod_timeline PRIVATE StreamChatDesktop)

add_desktop_test(test_chat_scroll_pause
    test_chat_scroll_pause.cpp
)

add_desktop_test(test_history_search
    test_history_search.cpp
)

add_desktop_test(test_message_parsing
    test_message_parsing.cpp
)

add_desktop_test(test_find_bar
    test_find_bar.cpp
)

add_desktop_test(test_filter
    test_filter.cpp
)
