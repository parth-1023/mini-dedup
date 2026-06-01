#include <gtest/gtest.h>
#include "gc.h"
#include "block_store.h"
#include <filesystem>

namespace fs = std::filesystem;

TEST(GarbageCollector, ReclaimDeadBlocks) {
    std::string path = "/tmp/test_gc_store.bin";
    fs::remove(path);

    BlockStore store(path);

    std::vector<uint8_t> d1(512, 0xAA);
    std::vector<uint8_t> d2(512, 0xBB);
    std::vector<uint8_t> d3(512, 0xCC);

    auto m1 = store.write(d1);
    auto m2 = store.write(d2);
    auto m3 = store.write(d3);
    (void)m3;

    store.dec_ref(m2.id);

    GarbageCollector gc(store);
    uint64_t reclaimed = gc.run();

    EXPECT_EQ(reclaimed, 512u);

    // Locate m1's updated metadata post-compaction
    for (const auto& meta : store.all_blocks()) {
        if (meta.id == m1.id) {
            auto r1 = store.read(meta);
            EXPECT_EQ(r1, d1);
            break;
        }
    }

    fs::remove(path);
}

TEST(GarbageCollector, NoopWhenAllLive) {
    std::string path = "/tmp/test_gc_noop.bin";
    fs::remove(path);

    BlockStore store(path);
    std::vector<uint8_t> d(256, 0x55);
    store.write(d);

    GarbageCollector gc(store);
    uint64_t reclaimed = gc.run();

    EXPECT_EQ(reclaimed, 0u);

    fs::remove(path);
}
