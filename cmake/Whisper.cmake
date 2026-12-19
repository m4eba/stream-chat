# Speech recognition server: whisper.cpp in its own process, see src/whisper/.
# Everything it needs ends up in ${CMAKE_BINARY_DIR}/whisper: the server, the
# whisper/ggml libraries and one library per backend. ggml picks the fastest
# CPU backend and loads the GPU one only if it works on the machine.

option(ENABLE_WHISPER "Build the speech recognition server for stream captions" ON)
set(WHISPER_CMAKE_ARGS "" CACHE STRING "Extra options for whisper.cpp, e.g. -DGGML_CUDA=ON")

set(WHISPER_SOURCE_DIR ${CMAKE_SOURCE_DIR}/deps/whisper.cpp)
if(ENABLE_WHISPER AND NOT EXISTS ${WHISPER_SOURCE_DIR}/CMakeLists.txt)
    message(WARNING "deps/whisper.cpp is missing (git submodule update --init) - building without speech recognition")
    set(ENABLE_WHISPER OFF)
endif()
if(NOT ENABLE_WHISPER)
    return()
endif()

include(ExternalProject)

find_package(Vulkan QUIET)
find_package(SPIRV-Headers CONFIG QUIET)
if(Vulkan_FOUND AND Vulkan_GLSLC_EXECUTABLE AND SPIRV-Headers_FOUND)
    set(WHISPER_VULKAN ON)
    message(STATUS "Speech recognition: CPU and GPU (Vulkan)")
else()
    set(WHISPER_VULKAN OFF)
    message(STATUS "Speech recognition: CPU only. For GPU support install: libvulkan-dev glslc spirv-headers")
endif()

# The build has its own job server, so it doesn't know about the jobs outside
include(ProcessorCount)
ProcessorCount(PROCESSORS)
math(EXPR DEFAULT_WHISPER_JOBS "(${PROCESSORS} + 1) / 2")
if(DEFAULT_WHISPER_JOBS LESS 1)
    set(DEFAULT_WHISPER_JOBS 1)
endif()
set(WHISPER_JOBS ${DEFAULT_WHISPER_JOBS} CACHE STRING "Parallel jobs for building whisper.cpp")

set(WHISPER_DIR ${CMAKE_BINARY_DIR}/whisper)
separate_arguments(WHISPER_EXTRA_ARGS NATIVE_COMMAND "${WHISPER_CMAKE_ARGS}")

# Always optimized, also in debug builds: unoptimized it can't keep up with a stream
ExternalProject_Add(whisper-cpp
    SOURCE_DIR ${WHISPER_SOURCE_DIR}
    BINARY_DIR ${CMAKE_BINARY_DIR}/whisper-build
    INSTALL_DIR ${WHISPER_DIR}
    CMAKE_ARGS
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
        -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>
        -DCMAKE_INSTALL_BINDIR=.
        -DCMAKE_INSTALL_LIBDIR=.
        -DCMAKE_INSTALL_RPATH=$ORIGIN
        -DBUILD_SHARED_LIBS=ON
        -DWHISPER_BUILD_TESTS=OFF
        -DWHISPER_BUILD_EXAMPLES=OFF
        -DWHISPER_BUILD_SERVER=OFF
        -DGGML_NATIVE=OFF
        -DGGML_BACKEND_DL=ON
        -DGGML_CPU_ALL_VARIANTS=ON
        -DGGML_VULKAN=${WHISPER_VULKAN}
        -DVulkan_GLSLC_EXECUTABLE=${Vulkan_GLSLC_EXECUTABLE}
        -DSPIRV-Headers_DIR=${SPIRV-Headers_DIR}
        ${WHISPER_EXTRA_ARGS}
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --parallel ${WHISPER_JOBS}
    BUILD_BYPRODUCTS
        ${WHISPER_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}whisper${CMAKE_SHARED_LIBRARY_SUFFIX}
        ${WHISPER_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}ggml${CMAKE_SHARED_LIBRARY_SUFFIX}
        ${WHISPER_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}ggml-base${CMAKE_SHARED_LIBRARY_SUFFIX}
)

add_executable(StreamChatWhisper
    src/whisper/main.cpp
    src/whisper/recognizer.cpp
    src/whisper/recognizer.h
    src/whisper/speech_segmenter.cpp
    src/whisper/speech_segmenter.h
    src/whisper/whisper_protocol.h
)
add_dependencies(StreamChatWhisper whisper-cpp)
target_include_directories(StreamChatWhisper PRIVATE ${CMAKE_SOURCE_DIR}/src ${WHISPER_DIR}/include)
target_link_directories(StreamChatWhisper PRIVATE ${WHISPER_DIR})
target_link_libraries(StreamChatWhisper PRIVATE Qt6::Core Qt6::Network whisper ggml ggml-base)
set_target_properties(StreamChatWhisper PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${WHISPER_DIR}
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN"
)
add_custom_command(TARGET StreamChatWhisper POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${WHISPER_SOURCE_DIR}/models/for-tests-silero-v6.2.0-ggml.bin ${WHISPER_DIR}/silero-vad.bin
)

install(DIRECTORY ${WHISPER_DIR}/ DESTINATION lib/streamchat USE_SOURCE_PERMISSIONS
    PATTERN "include" EXCLUDE
    PATTERN "cmake" EXCLUDE
    PATTERN "pkgconfig" EXCLUDE
)
