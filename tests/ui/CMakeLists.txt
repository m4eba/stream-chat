cmake_minimum_required(VERSION 3.16)

set(CMAKE_AUTOMOC ON)

# GUI tests

add_streamchat_test(test_drag_drop_panes
    test_drag_drop_panes.cpp
)

add_streamchat_test(test_flow_tab_bar_ui
    test_flow_tab_bar_ui.cpp
)

add_streamchat_test(test_chat_input_widget
    test_chat_input_widget.cpp
)

add_streamchat_test(test_channel_sidebar_ui
    test_channel_sidebar_ui.cpp
)

add_streamchat_test(test_settings_ui
    test_settings_ui.cpp
)

# New comprehensive UI tests
add_streamchat_test(test_chat_features
    test_chat_features.cpp
)

add_streamchat_test(test_split_pane_advanced
    test_split_pane_advanced.cpp
)

add_streamchat_test(test_chat_scroll_pause
    test_chat_scroll_pause.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/chat/chat_paint_view.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/chat/message_layout.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/chat/message_layout_element.cpp
    ${CMAKE_SOURCE_DIR}/src/services/image_cache.cpp
    ${CMAKE_SOURCE_DIR}/src/services/badge_cache.cpp
    ${CMAKE_SOURCE_DIR}/src/services/curl_multi_handler.cpp
)
target_link_libraries(test_chat_scroll_pause PRIVATE Qt6::Concurrent Qt6::Svg)
