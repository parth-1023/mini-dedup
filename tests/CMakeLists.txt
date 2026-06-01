include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
FetchContent_MakeAvailable(googletest)

add_executable(minidedup_tests
    test_chunker.cpp
    test_hash_index.cpp
    test_dedup_engine.cpp
    test_gc.cpp
)

target_link_libraries(minidedup_tests
    PRIVATE minidedup_lib GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(minidedup_tests)
