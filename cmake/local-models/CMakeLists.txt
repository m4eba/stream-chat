# The libraries of the speech recognition and translation servers. All three
# run on ggml: here they share llama.cpp's, which is the newest, instead of
# bringing (and building GPU support for) one each. See ../LocalModels.cmake
cmake_minimum_required(VERSION 3.18)
project(local_models C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(${DEPS_DIR}/llama.cpp llama.cpp)
add_subdirectory(${DEPS_DIR}/whisper.cpp whisper.cpp)

# parakeet.cpp's own build always adds its ggml, so only its list of sources is used
set(PARAKEET_DIR ${DEPS_DIR}/parakeet.cpp)
file(READ ${PARAKEET_DIR}/CMakeLists.txt PARAKEET_BUILD)
string(REGEX MATCH "set\\(PARAKEET_SRC([^)]*)\\)" PARAKEET_SOURCES "${PARAKEET_BUILD}")
string(REGEX MATCHALL "[^ \n]+\\.cpp" PARAKEET_SOURCES "${CMAKE_MATCH_1}")
# Replaced in parakeet_cpu.cpp
list(REMOVE_ITEM PARAKEET_SOURCES src/exact_matvec.cpp)
list(TRANSFORM PARAKEET_SOURCES PREPEND ${PARAKEET_DIR}/)

# whisper.cpp has another library called parakeet, which can't recognize streams
add_library(parakeet-streaming SHARED parakeet_cpu.cpp ${PARAKEET_DIR}/src/dr_wav_impl.cpp ${PARAKEET_SOURCES})
target_include_directories(parakeet-streaming PRIVATE ${PARAKEET_DIR}/include ${PARAKEET_DIR}/src ${PARAKEET_DIR}/third_party)
target_compile_definitions(parakeet-streaming PRIVATE PARAKEET_VERSION="local")
target_link_libraries(parakeet-streaming PRIVATE ggml)
install(TARGETS parakeet-streaming LIBRARY)
install(FILES ${PARAKEET_DIR}/include/parakeet_capi.h DESTINATION include)
