find_program(XDOTOOL_EXECUTABLE xdotool REQUIRED)
find_program(XVFB_RUN_EXECUTABLE xvfb-run REQUIRED)

add_library(desktop_test_support STATIC helpers/desktop_test_harness.cpp)
target_link_libraries(desktop_test_support PUBLIC StreamChatDesktop Qt6::Test)
target_include_directories(desktop_test_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

function(add_desktop_test test_name source_file)
    add_executable(${test_name} ${source_file})
    target_link_libraries(${test_name} PRIVATE desktop_test_support)
    add_dependencies(${test_name} desktop_session_probe)
    add_test(NAME ${test_name} COMMAND ${XVFB_RUN_EXECUTABLE} -a
        -s "-screen 0 1600x1000x24" $<TARGET_FILE:${test_name}>)
    set_tests_properties(${test_name} PROPERTIES
        LABELS "desktop-e2e"
        RESOURCE_LOCK desktop_mouse
        ENVIRONMENT "QT_QPA_PLATFORM=xcb;QT_OPENGL=software;LIBGL_ALWAYS_SOFTWARE=1"
        TIMEOUT 90)
endfunction()

add_executable(desktop_session_probe helpers/desktop_session_probe.cpp)
target_link_libraries(desktop_session_probe PRIVATE desktop_test_support)

# Another program to drop things on
add_executable(foreign_drop_target helpers/foreign_drop_target.cpp)
target_link_libraries(foreign_drop_target PRIVATE Qt6::Widgets)

# Not a test: plays a sound file to the captions
if(HAVE_MULTIMEDIA)
    add_executable(caption_replay EXCLUDE_FROM_ALL tools/caption_replay.cpp)
    target_link_libraries(caption_replay PRIVATE StreamChatDesktop)
endif()
