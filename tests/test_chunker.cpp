#include <gtest/gtest.h>
#include "chunker.h"
#include <cstdlib>

TEST(ChunkerFixed, SmallBuffer) {
    Chunker c(ChunkingStrategy::FIXED_SIZE, 4);
    std::vector<uint8_t> data = {1,2,3,4,5,6,7,8,9};
    auto chunks = c.chunk(data);
    ASSERT_EQ(chunks.size(), 3u);
    EXPECT_EQ(chunks[0].data.size(), 4u);
    EXPECT_EQ(chunks[1].data.size(), 4u);
    EXPECT_EQ(chunks[2].data.size(), 1u);
}

TEST(ChunkerFixed, ExactMultiple) {
    Chunker c(ChunkingStrategy::FIXED_SIZE, 4);
    std::vector<uint8_t> data(8, 0xAB);
    auto chunks = c.chunk(data);
    ASSERT_EQ(chunks.size(), 2u);
}

TEST(ChunkerFixed, Empty) {
    Chunker c(ChunkingStrategy::FIXED_SIZE, 4);
    auto chunks = c.chunk({});
    EXPECT_TRUE(chunks.empty());
}

TEST(ChunkerCDC, ReassemblyIsCorrect) {
    Chunker c(ChunkingStrategy::CDC);
    std::vector<uint8_t> original(32768);
    for (size_t i = 0; i < original.size(); ++i)
        original[i] = static_cast<uint8_t>(i * 7 + 3);

    auto chunks = c.chunk(original);
    EXPECT_GT(chunks.size(), 0u);

    std::vector<uint8_t> reassembled;
    for (const auto& ch : chunks)
        reassembled.insert(reassembled.end(), ch.data.begin(), ch.data.end());

    EXPECT_EQ(original, reassembled);
}

TEST(ChunkerCDC, ChunkSizeWithinBounds) {
    Chunker c(ChunkingStrategy::CDC);
    std::vector<uint8_t> data(64 * 1024);
    for (size_t i = 0; i < data.size(); ++i) data[i] = static_cast<uint8_t>(rand());

    auto chunks = c.chunk(data);
    for (const auto& ch : chunks) {
        EXPECT_GE(ch.data.size(), 1u);
        EXPECT_LE(ch.data.size(), CDC_MAX_CHUNK);
    }
}

TEST(ChunkerCDC, ByteShiftStability) {
    Chunker c(ChunkingStrategy::CDC);
    std::vector<uint8_t> base(16 * 1024, 0xCC);
    for (size_t i = 0; i < base.size(); ++i) base[i] = static_cast<uint8_t>(i);

    std::vector<uint8_t> shifted = {0xFF};
    shifted.insert(shifted.end(), base.begin(), base.end());

    auto chunks_base    = c.chunk(base);
    auto chunks_shifted = c.chunk(shifted);

    int matches = 0;
    size_t min_size = std::min(chunks_base.size(), chunks_shifted.size());
    for (size_t i = 1; i < min_size; ++i)
        if (chunks_base[i].data == chunks_shifted[i].data) ++matches;

    EXPECT_GT(matches, static_cast<int>(min_size) * 7 / 10);
}
