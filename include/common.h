#pragma once
#include <cstdint>
#include <array>
#include <vector>
#include <string>

using Hash256 = std::array<uint8_t, 32>;
using BlockID = uint64_t;

struct Chunk {
    std::vector<uint8_t> data;
};

struct BlockMeta {
    BlockID id;
    uint64_t offset;
    uint32_t length;
    uint32_t ref_count;
};

enum class ChunkingStrategy {
    FIXED_SIZE,
    CDC
};

constexpr uint32_t DEFAULT_CHUNK_SIZE = 4096;
constexpr uint32_t CDC_MIN_CHUNK     = 2048;
constexpr uint32_t CDC_MAX_CHUNK     = 16384;
constexpr uint32_t CDC_AVG_CHUNK     = 4096;
constexpr uint64_t RABIN_MOD         = (1ULL << 13);
