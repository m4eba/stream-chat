cmake_minimum_required(VERSION 3.20)
project(StreamChat VERSION 0.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
include(GNUInstallDirs)

# Reuses compiled files of other build directories. The libraries are built by a
# CMake of their own, which only gets it from the environment or its arguments
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()
set(LIBRARIES_ENVIRONMENT ${CMAKE_COMMAND} -E env
    CMAKE_C_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
    CMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
)

set(STREAMCHAT_DEFAULT_PROXY_URL "http://localhost:8688" CACHE STRING
    "API proxy to use when STREAMCHAT_PROXY_URL isn't set in the environment")
add_compile_definitions(STREAMCHAT_DEFAULT_PROXY_URL="${STREAMCHAT_DEFAULT_PROXY_URL}")

option(ENABLE_COVERAGE "Instrument host C++ code for coverage with GCC" OFF)
if(ENABLE_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "ENABLE_COVERAGE requires a host GCC build")
    endif()
    # Atomic, because code that runs on several threads can leave a counter negative, which gcovr rejects
    add_compile_options(--coverage -fprofile-abs-path -fprofile-update=atomic -O0 -g)
    add_link_options(--coverage)
endif()

set(STREAMCHAT_DEFAULT_PROXY_URL "http://localhost:8688" CACHE STRING
    "API proxy the app uses unless the environment variable STREAMCHAT_PROXY_URL is set")
add_compile_definitions(STREAMCHAT_DEFAULT_PROXY_URL="${STREAMCHAT_DEFAULT_PROXY_URL}")

# Build curl-impersonate as external project
set(CURL_IMPERSONATE_LIBRARY "" CACHE FILEPATH "Prebuilt curl-impersonate shared library")
set(CURL_IMPERSONATE_INCLUDE_DIR "" CACHE PATH "Directory containing curl/curl.h")
set(CURL_IMPERSONATE_IMPLIB "" CACHE FILEPATH "Import library of CURL_IMPERSONATE_LIBRARY (Windows)")
if(CURL_IMPERSONATE_LIBRARY AND CURL_IMPERSONATE_INCLUDE_DIR)
    add_library(curl-impersonate-lib SHARED IMPORTED)
    set_target_properties(curl-impersonate-lib PROPERTIES
        IMPORTED_LOCATION "${CURL_IMPERSONATE_LIBRARY}"
        IMPORTED_IMPLIB "${CURL_IMPERSONATE_IMPLIB}"
        INTERFACE_INCLUDE_DIRECTORIES "${CURL_IMPERSONATE_INCLUDE_DIR}"
    )
    if(WIN32)
        # Next to the programs, where Windows looks for it
        file(COPY ${CURL_IMPERSONATE_LIBRARY} DESTINATION ${CMAKE_BINARY_DIR})
    endif()
    set(CURL_INCLUDE_DIR "${CURL_IMPERSONATE_INCLUDE_DIR}")
else()
    include(ExternalProject)

    set(CURL_IMPERSONATE_INSTALL_DIR ${CMAKE_BINARY_DIR}/curl-impersonate-install)
    if(WIN32)
        # MinGW, like the rest of the Windows build. Both files are installed to lib/
        set(CURL_IMPERSONATE_BUILT_LIBRARY ${CURL_IMPERSONATE_INSTALL_DIR}/lib/libcurl-impersonate.dll)
        set(CURL_IMPERSONATE_BUILT_IMPLIB ${CURL_IMPERSONATE_INSTALL_DIR}/lib/libcurl-impersonate.dll.a)
    else()
        set(CURL_IMPERSONATE_BUILT_LIBRARY ${CURL_IMPERSONATE_INSTALL_DIR}/lib/libcurl-impersonate.so)
        set(CURL_IMPERSONATE_BUILT_IMPLIB "")
    endif()

    ExternalProject_Add(curl-impersonate
        SOURCE_DIR ${CMAKE_SOURCE_DIR}/deps/curl-impersonate
        BINARY_DIR ${CMAKE_BINARY_DIR}/curl-impersonate-build
        INSTALL_DIR ${CURL_IMPERSONATE_INSTALL_DIR}
        CMAKE_ARGS
            -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>
            -DCMAKE_INSTALL_LIBDIR=lib
            -DSUBJOBS=2
            -DUSE_LIBIDN2=OFF
        BUILD_COMMAND ${LIBRARIES_ENVIRONMENT} ${CMAKE_COMMAND} --build <BINARY_DIR> --parallel 1
        BUILD_BYPRODUCTS ${CURL_IMPERSONATE_BUILT_LIBRARY} ${CURL_IMPERSONATE_BUILT_IMPLIB}
    )
    if(WIN32)
        # Next to the programs, where Windows looks for it
        ExternalProject_Add_Step(curl-impersonate copy-dll
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CURL_IMPERSONATE_BUILT_LIBRARY} ${CMAKE_BINARY_DIR}
            DEPENDEES install
        )
    endif()

    set(CURL_INCLUDE_DIR ${CURL_IMPERSONATE_INSTALL_DIR}/include)
    file(MAKE_DIRECTORY ${CURL_INCLUDE_DIR})

    # Create imported target for curl-impersonate
    add_library(curl-impersonate-lib SHARED IMPORTED)
    set_target_properties(curl-impersonate-lib PROPERTIES
        IMPORTED_LOCATION ${CURL_IMPERSONATE_BUILT_LIBRARY}
        IMPORTED_IMPLIB "${CURL_IMPERSONATE_BUILT_IMPLIB}"
        INTERFACE_INCLUDE_DIRECTORIES ${CURL_INCLUDE_DIR}
    )
    add_dependencies(curl-impersonate-lib curl-impersonate)
endif()

# Find Qt packages
find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    WebSockets
    Sql
    Concurrent
    Svg
)

find_package(Qt6 COMPONENTS OpenGLWidgets QUIET)
find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
    pkg_check_modules(PLAYER_LIBRARIES IMPORTED_TARGET QUIET
        mpv>=2.0 libavformat>=59.27 libavcodec>=59.37 libswresample>=4.7 libavutil>=57.28)
endif()
if(WIN32 AND PLAYER_LIBRARIES_FOUND)
    # MSYS2's FFmpeg also names its include directory in MSYS form (/ucrt64/include),
    # which only its shell knows; the Windows form is in the list as well
    get_target_property(PLAYER_INCLUDE_DIRS PkgConfig::PLAYER_LIBRARIES INTERFACE_INCLUDE_DIRECTORIES)
    list(FILTER PLAYER_INCLUDE_DIRS EXCLUDE REGEX "^/")
    set_target_properties(PkgConfig::PLAYER_LIBRARIES PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${PLAYER_INCLUDE_DIRS}")
endif()
if(Qt6OpenGLWidgets_FOUND AND PLAYER_LIBRARIES_FOUND)
    set(HAVE_MULTIMEDIA TRUE)
    message(STATUS "libmpv and FFmpeg libraries found - video player enabled")
else()
    set(HAVE_MULTIMEDIA FALSE)
    message(STATUS "Qt6 OpenGLWidgets, libmpv or FFmpeg libraries not found - video player disabled")
    message(STATUS "To enable video player, install: libqt6opengl6-dev libmpv-dev libavformat-dev "
                   "libavcodec-dev libswresample-dev")
endif()

include(cmake/Sources.cmake)
include(cmake/LocalModels.cmake)

# Resources
set(RESOURCES
    resources/resources.qrc
)

# Share the production desktop implementation with UI and workflow tests.
list(REMOVE_ITEM DESKTOP_SOURCES src/main.cpp)
add_library(StreamChatDesktop STATIC
    ${CORE_SOURCES}
    ${CORE_HEADERS}
    ${DESKTOP_SOURCES}
    ${DESKTOP_HEADERS}
    ${RESOURCES}
)

target_link_libraries(StreamChatDesktop PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::WebSockets
    Qt6::Sql
    Qt6::Concurrent
    Qt6::Svg
    curl-impersonate-lib
)

# Ensure curl-impersonate is built before StreamChat
if(TARGET curl-impersonate)
    add_dependencies(StreamChatDesktop curl-impersonate)
endif()

target_include_directories(StreamChatDesktop PUBLIC
    ${CURL_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/src
)

# Video player
if(HAVE_MULTIMEDIA)
    target_sources(StreamChatDesktop PRIVATE
        src/providers/twitch/twitch_video_api.cpp
        src/providers/twitch/twitch_video_api.h
        src/providers/kick/kick_video_api.cpp
        src/providers/kick/kick_video_api.h
        src/player/byte_pipe.h
        src/player/first_timestamp.cpp
        src/player/first_timestamp.h
        src/player/hls_source.cpp
        src/player/hls_source.h
        src/player/media_pointers.h
        src/player/mpv_widget.cpp
        src/player/mpv_widget.h
        src/player/play_position.h
        src/player/sound_decoder.cpp
        src/player/sound_decoder.h
        src/player/stream_player.cpp
        src/player/stream_player.h
        src/captions/speaker_turns.cpp
        src/captions/speaker_turns.h
        src/captions/whisper_client.cpp
        src/captions/whisper_client.h
        src/captions/caption_service.cpp
        src/captions/caption_service.h
        src/ui/main_window_vods.cpp
        src/ui/player/caption_overlay.cpp
        src/ui/player/caption_overlay.h
        src/ui/player/stream_player_window.cpp
        src/ui/player/stream_player_window_grid.cpp
        src/ui/player/stream_player_window_drag.cpp
        src/ui/player/stream_player_window.h
        src/ui/player/player_cell_widget.cpp
        src/ui/player/player_cell_controls.cpp
        src/ui/player/player_cell_drag.cpp
        src/ui/player/player_cell_captions.cpp
        src/ui/player/player_cell_settings.cpp
        src/ui/player/speech_menus.cpp
        src/ui/player/speech_menus.h
        src/ui/player/player_cell_vod.cpp
        src/ui/player/player_drag_data.cpp
        src/ui/player/played_video.cpp
        src/ui/player/played_video.h
        src/ui/player/player_cell_widget.h
        src/ui/player/empty_cell_widget.cpp
        src/ui/player/empty_cell_widget.h
        src/ui/views/speech_detection_card.cpp
        src/ui/views/speech_detection_card.h
        src/ui/split/embedded_player_widget.cpp
        src/ui/split/embedded_player_widget.h
    )
    target_link_libraries(StreamChatDesktop PUBLIC
        Qt6::OpenGLWidgets
        PkgConfig::PLAYER_LIBRARIES
    )
    target_compile_definitions(StreamChatDesktop PUBLIC HAVE_MULTIMEDIA)
endif()
add_executable(${PROJECT_NAME} src/main.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE StreamChatDesktop)
target_compile_definitions(${PROJECT_NAME} PRIVATE STREAMCHAT_VERSION="${PROJECT_VERSION}")

# Testing configuration
option(BUILD_TESTING "Build the testing tree" ON)
option(ENABLE_TEST_MODE "Enable test mode with configurable server URLs" OFF)

if(ENABLE_TEST_MODE)
    target_compile_definitions(StreamChatDesktop PUBLIC ENABLE_TEST_MODE)
    message(STATUS "Test mode enabled - Server URLs configurable via environment")
endif()

if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
    message(STATUS "Testing enabled - use 'ctest' to run tests")
endif()

# Platform-specific settings
if(WIN32)
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)
    enable_language(RC)
    target_sources(${PROJECT_NAME} PRIVATE packaging/windows/streamchat.rc)
endif()

# Install rules. On Windows all programs share one folder, the only place besides
# PATH where Windows looks for their libraries (see scripts/package-windows.sh)
install(TARGETS ${PROJECT_NAME}
    BUNDLE DESTINATION .
    RUNTIME DESTINATION $<IF:$<PLATFORM_ID:Windows>,.,${CMAKE_INSTALL_BINDIR}>
)
if(WIN32)
    install(FILES $<TARGET_FILE:curl-impersonate-lib> DESTINATION .)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(${PROJECT_NAME} PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
    get_target_property(CURL_IMPERSONATE_FILE curl-impersonate-lib IMPORTED_LOCATION)
    get_filename_component(CURL_IMPERSONATE_LIB_DIR ${CURL_IMPERSONATE_FILE} DIRECTORY)
    install(DIRECTORY ${CURL_IMPERSONATE_LIB_DIR}/ DESTINATION lib
        FILES_MATCHING PATTERN "libcurl-impersonate.so.*"
        PATTERN "curl-impersonate" EXCLUDE
        PATTERN "pkgconfig" EXCLUDE)

    set(APP_ID io.github.m4eba.StreamChat)
    install(FILES packaging/linux/${APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/linux/${APP_ID}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
    install(FILES resources/streamchat.png RENAME ${APP_ID}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps)
endif()
