#include <gtest/gtest.h>
#include "hash_index.h"
#include <thread>

TEST(HashIndex, InsertAndLookup) {
    HashIndex idx;
    Hash256 h{};
    h[0] = 0xAB;
    idx.insert(h, 42);
    auto result = idx.lookup(h);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, 42u);
}

TEST(HashIndex, MissingKey) {
    HashIndex idx;
    Hash256 h{};
    h[1] = 0xFF;
    EXPECT_FALSE(idx.lookup(h).has_value());
}

TEST(HashIndex, Remove) {
    HashIndex idx;
    Hash256 h{};
    h[2] = 0x77;
    idx.insert(h, 1);
    idx.remove(h);
    EXPECT_FALSE(idx.lookup(h).has_value());
}

TEST(HashIndex, ConcurrentInsertLookup) {
    HashIndex idx;
    constexpr int N = 100;

    std::vector<std::thread> writers;
    for (int i = 0; i < N; ++i) {
        writers.emplace_back([&idx, i]{
            Hash256 h{};
            h[0] = static_cast<uint8_t>(i);
            h[1] = static_cast<uint8_t>(i >> 8);
            idx.insert(h, static_cast<BlockID>(i));
        });
    }
    for (auto& t : writers) t.join();

    EXPECT_EQ(idx.size(), static_cast<size_t>(N));

    std::thread remover([&idx]{
        for (int i = 0; i < N / 2; ++i) {
            Hash256 h{};
            h[0] = static_cast<uint8_t>(i);
            h[1] = static_cast<uint8_t>(i >> 8);
            idx.remove(h);
        }
    });
    std::thread reader([&idx]{
        for (int i = N / 2; i < N; ++i) {
            Hash256 h{};
            h[0] = static_cast<uint8_t>(i);
            h[1] = static_cast<uint8_t>(i >> 8);
            idx.lookup(h);
        }
    });
    remover.join();
    reader.join();

    SUCCEED();
}
