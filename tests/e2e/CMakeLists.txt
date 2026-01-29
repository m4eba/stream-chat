cmake_minimum_required(VERSION 3.16)

set(CMAKE_AUTOMOC ON)

# End-to-end tests

add_streamchat_test(test_first_run_workflow
    test_first_run_workflow.cpp
)

add_streamchat_test(test_channel_connection_workflow
    test_channel_connection_workflow.cpp
)

add_streamchat_test(test_split_pane_workflow
    test_split_pane_workflow.cpp
)

add_streamchat_test(test_settings_persistence_workflow
    test_settings_persistence_workflow.cpp
)

add_streamchat_test(test_message_sending_workflow
    test_message_sending_workflow.cpp
)

add_streamchat_test(test_account_workflow
    test_account_workflow.cpp
)
