#include <gtest/gtest.h>
#include "dedup_engine.h"
#include <fstream>
#include <filesystem>
#include <numeric>

namespace fs = std::filesystem;

class DedupEngineTest : public ::testing::Test {
protected:
    std::string store_path = "/tmp/test_dedup_store.bin";
    std::string test_file  = "/tmp/test_input.bin";

    void SetUp() override {
        fs::remove(store_path);
        fs::remove(store_path + ".tmp");
        std::ofstream f(test_file, std::ios::binary);
        std::vector<uint8_t> block(4096);
        std::iota(block.begin(), block.end(), 0);
        for (int i = 0; i < 16; ++i) f.write(reinterpret_cast<char*>(block.data()), block.size());
    }

    void TearDown() override {
        fs::remove(store_path);
        fs::remove(test_file);
    }
};

TEST_F(DedupEngineTest, WriteAndRead) {
    DedupEngine engine(store_path);
    auto manifest = engine.write(test_file);

    EXPECT_EQ(manifest.original_size, 16u * 4096u);
    EXPECT_GT(manifest.block_ids.size(), 0u);

    auto recovered = engine.read(manifest);
    EXPECT_EQ(recovered.size(), manifest.original_size);
}

TEST_F(DedupEngineTest, DuplicateWriteIsDeduped) {
    DedupEngine engine(store_path);
    auto m1 = engine.write(test_file);
    auto m2 = engine.write(test_file);

    EXPECT_EQ(engine.stats().chunks_deduped.load(), m1.block_ids.size());
    EXPECT_LT(engine.stats().bytes_stored.load(), engine.stats().bytes_ingested.load());
}

TEST_F(DedupEngineTest, DedupRatioAboveOne) {
    DedupEngine engine(store_path);
    engine.write(test_file);
    engine.write(test_file);
    engine.write(test_file);

    EXPECT_GT(engine.stats().dedup_ratio(), 1.5);
}

TEST_F(DedupEngineTest, GCReclaimsDeadBlocks) {
    DedupEngine engine(store_path);
    auto manifest = engine.write(test_file);
    uint64_t stored_before = engine.stats().bytes_stored.load();

    engine.remove(manifest);
    uint64_t reclaimed = engine.gc();

    EXPECT_GT(reclaimed, 0u);
    EXPECT_LE(reclaimed, stored_before);
}
