#pragma once
#include "common.h"
#include <functional>

class Chunker {
public:
    explicit Chunker(ChunkingStrategy strategy = ChunkingStrategy::CDC,
                     uint32_t fixed_size = DEFAULT_CHUNK_SIZE);

    std::vector<Chunk> chunk(const std::vector<uint8_t>& data) const;

private:
    ChunkingStrategy strategy_;
    uint32_t fixed_size_;

    std::vector<Chunk> chunk_fixed(const std::vector<uint8_t>& data) const;
    std::vector<Chunk> chunk_cdc(const std::vector<uint8_t>& data) const;

    size_t find_boundary(const std::vector<uint8_t>& data, size_t offset) const;
};
