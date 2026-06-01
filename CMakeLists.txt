cmake_minimum_required(VERSION 3.16)
project(MiniDedup VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

# macOS: help CMake find Homebrew OpenSSL
if(APPLE AND NOT OPENSSL_ROOT_DIR)
  execute_process(COMMAND brew --prefix openssl
    OUTPUT_VARIABLE BREW_OPENSSL_PREFIX
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(BREW_OPENSSL_PREFIX)
    set(OPENSSL_ROOT_DIR "${BREW_OPENSSL_PREFIX}")
  endif()
endif()

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_library(minidedup_lib
    src/chunker.cpp
    src/hash_index.cpp
    src/block_store.cpp
    src/dedup_engine.cpp
    src/thread_pool.cpp
    src/gc.cpp
    src/stats.cpp
)

target_include_directories(minidedup_lib PUBLIC include)
target_link_libraries(minidedup_lib
    PUBLIC OpenSSL::SSL OpenSSL::Crypto Threads::Threads
)

add_executable(minidedup cli/main.cpp)
target_link_libraries(minidedup PRIVATE minidedup_lib)

enable_testing()
add_subdirectory(tests)
