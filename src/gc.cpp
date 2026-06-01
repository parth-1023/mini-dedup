#include "gc.h"
#include <iostream>

GarbageCollector::GarbageCollector(BlockStore& store) : store_(store) {}

uint64_t GarbageCollector::run() {
    auto all = store_.all_blocks();

    size_t dead_count = 0;
    for (const auto& meta : all) {
        if (meta.ref_count == 0) ++dead_count;
    }

    if (dead_count == 0) {
        std::cout << "[GC] Nothing to reclaim.\n";
        return 0;
    }

    std::cout << "[GC] Compacting store - " << dead_count << " dead block(s) found...\n";
    uint64_t reclaimed = store_.compact();
    std::cout << "[GC] Reclaimed " << reclaimed << " bytes.\n";
    return reclaimed;
}
