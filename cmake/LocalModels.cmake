# Servers for speech recognition and translation, each in its own process:
#   StreamChatWhisper     models on this computer (whisper.cpp and parakeet.cpp), see src/whisper/
#   StreamChatTranslator  a model on this computer (llama.cpp) or services, see src/translation_server/
# Everything they need ends up in ${CMAKE_BINARY_DIR}/local-models: the servers, the
# libraries and one library per ggml backend. ggml picks the fastest CPU backend
# and loads the GPU one only if it works on the machine.

option(ENABLE_LOCAL_MODELS "Build with speech recognition and translation on this computer" ON)
set(LOCAL_MODELS_CMAKE_ARGS "" CACHE STRING "Extra options for their libraries, e.g. -DGGML_CUDA=ON")

set(DEPS_DIR ${CMAKE_SOURCE_DIR}/deps)
foreach(LIBRARY whisper.cpp parakeet.cpp llama.cpp)
    if(ENABLE_LOCAL_MODELS AND NOT EXISTS ${DEPS_DIR}/${LIBRARY}/CMakeLists.txt)
        message(WARNING "deps/${LIBRARY} is missing (git submodule update --init) - "
                        "building without speech recognition and local translation")
        set(ENABLE_LOCAL_MODELS OFF)
    endif()
endforeach()

set(LOCAL_MODELS_DIR ${CMAKE_BINARY_DIR}/local-models)
function(add_model_server NAME)
    add_executable(${NAME} ${ARGN}
        src/local_models/frames.h
        src/local_models/model_server_main.cpp
        src/local_models/model_server_main.h
        src/local_models/process_usage.cpp
        src/local_models/process_usage.h
    )
    target_include_directories(${NAME} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(${NAME} PRIVATE Qt6::Core Qt6::Network)
    if(WIN32)
        target_link_libraries(${NAME} PRIVATE psapi)  # Memory of the server, see process_usage.cpp
    endif()
    set_target_properties(${NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${LOCAL_MODELS_DIR}
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "$ORIGIN"
    )
endfunction()

add_model_server(StreamChatTranslator
    src/translation/translator.h
    src/translation_server/main.cpp
    src/translation_server/api_translators.cpp
    src/translation_server/api_translators.h
    src/translation_server/cli_translators.cpp
    src/translation_server/cli_translators.h
    src/translation_server/service_engine.cpp
    src/translation_server/service_engine.h
    src/translation_server/service_translator.cpp
    src/translation_server/service_translator.h
    src/translation_server/translation_protocol.h
)

# On Windows next to the app, whose libraries they use
install(DIRECTORY ${LOCAL_MODELS_DIR}/ DESTINATION $<IF:$<PLATFORM_ID:Windows>,.,lib/streamchat> USE_SOURCE_PERMISSIONS
    PATTERN "include" EXCLUDE
    PATTERN "cmake" EXCLUDE
    PATTERN "pkgconfig" EXCLUDE
    PATTERN "*.dll.a" EXCLUDE
)

if(NOT ENABLE_LOCAL_MODELS)
    return()
endif()

include(ExternalProject)

find_package(Vulkan QUIET)
if(Vulkan_FOUND)
    set(LOCAL_MODELS_VULKAN ON)
    message(STATUS "Local models: CPU and GPU (Vulkan)")
else()
    set(LOCAL_MODELS_VULKAN OFF)
    message(STATUS "Local models: CPU only. For GPU support install: libvulkan-dev")
endif()

# The build has its own job server, so it doesn't know about the jobs outside
include(ProcessorCount)
ProcessorCount(PROCESSORS)
math(EXPR DEFAULT_LOCAL_MODELS_JOBS "(${PROCESSORS} + 1) / 2")
if(DEFAULT_LOCAL_MODELS_JOBS LESS 1)
    set(DEFAULT_LOCAL_MODELS_JOBS 1)
endif()
set(LOCAL_MODELS_JOBS ${DEFAULT_LOCAL_MODELS_JOBS} CACHE STRING "Parallel jobs for building their libraries")

separate_arguments(LOCAL_MODELS_EXTRA_ARGS NATIVE_COMMAND "${LOCAL_MODELS_CMAKE_ARGS}")
set(LOCAL_MODELS_LIBRARIES)
foreach(LIBRARY whisper parakeet-streaming llama ggml ggml-base)
    list(APPEND LOCAL_MODELS_LIBRARIES
         ${LOCAL_MODELS_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}${LIBRARY}${CMAKE_SHARED_LIBRARY_SUFFIX})
endforeach()

# Always optimized, also in debug builds: unoptimized it can't keep up with a stream
ExternalProject_Add(local-model-libraries
    SOURCE_DIR ${CMAKE_SOURCE_DIR}/cmake/local-models
    BINARY_DIR ${CMAKE_BINARY_DIR}/local-models-build
    INSTALL_DIR ${LOCAL_MODELS_DIR}
    CMAKE_ARGS
        -DDEPS_DIR=${DEPS_DIR}
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
        -DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
        -DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
        -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>
        -DCMAKE_INSTALL_BINDIR=.
        -DCMAKE_INSTALL_LIBDIR=.
        -DCMAKE_INSTALL_RPATH=$ORIGIN
        -DBUILD_SHARED_LIBS=ON
        -DGGML_NATIVE=OFF
        -DGGML_BACKEND_DL=ON
        -DGGML_CPU_ALL_VARIANTS=ON
        -DGGML_VULKAN=${LOCAL_MODELS_VULKAN}
        ${LOCAL_MODELS_EXTRA_ARGS}
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --parallel ${LOCAL_MODELS_JOBS}
    BUILD_BYPRODUCTS ${LOCAL_MODELS_LIBRARIES}
)

# Everything that runs a model on this computer
function(use_local_models NAME)
    add_dependencies(${NAME} local-model-libraries)
    target_compile_definitions(${NAME} PRIVATE HAVE_LOCAL_MODELS)
    target_include_directories(${NAME} PRIVATE ${LOCAL_MODELS_DIR}/include)
    target_link_directories(${NAME} PRIVATE ${LOCAL_MODELS_DIR})
    if(LOCAL_MODELS_VULKAN)
        target_compile_definitions(${NAME} PRIVATE HAVE_VULKAN)
        target_include_directories(${NAME} PRIVATE ${Vulkan_INCLUDE_DIRS})
    endif()
    target_link_libraries(${NAME} PRIVATE ggml ggml-base ${ARGN})
endfunction()

target_sources(StreamChatTranslator PRIVATE
    src/translation_server/hy_mt_engine.cpp
    src/translation_server/hy_mt_engine.h
)
use_local_models(StreamChatTranslator llama)

add_model_server(StreamChatWhisper
    src/whisper/main.cpp
    src/whisper/recognizer.cpp
    src/whisper/recognizer.h
    src/whisper/nemotron_recognizer.cpp
    src/whisper/nemotron_recognizer.h
    src/whisper/speaker_tracker.cpp
    src/whisper/speaker_tracker.h
    src/whisper/heard_time.h
    src/whisper/streamed_phrase.cpp
    src/whisper/streamed_phrase.h
    src/whisper/whisper_recognizer.cpp
    src/whisper/whisper_recognizer.h
    src/whisper/speech_detection.cpp
    src/whisper/speech_detection.h
    src/whisper/speech_segmenter.cpp
    src/whisper/speech_segmenter.h
    src/whisper/whisper_protocol.h
)
use_local_models(StreamChatWhisper whisper parakeet-streaming)
add_custom_command(TARGET StreamChatWhisper POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${DEPS_DIR}/whisper.cpp/models/for-tests-silero-v6.2.0-ggml.bin ${LOCAL_MODELS_DIR}/silero-vad.bin
)
