#pragma once
#include "block_store.h"

class GarbageCollector {
public:
    explicit GarbageCollector(BlockStore& store);
    uint64_t run();

private:
    BlockStore& store_;
};
