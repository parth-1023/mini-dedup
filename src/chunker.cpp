#include "chunker.h"
#include <stdexcept>
#include <algorithm>

Chunker::Chunker(ChunkingStrategy strategy, uint32_t fixed_size)
    : strategy_(strategy), fixed_size_(fixed_size) {}

std::vector<Chunk> Chunker::chunk(const std::vector<uint8_t>& data) const {
    if (data.empty()) return {};
    switch (strategy_) {
        case ChunkingStrategy::FIXED_SIZE: return chunk_fixed(data);
        case ChunkingStrategy::CDC:        return chunk_cdc(data);
        default: throw std::runtime_error("Unknown chunking strategy");
    }
}

std::vector<Chunk> Chunker::chunk_fixed(const std::vector<uint8_t>& data) const {
    std::vector<Chunk> chunks;
    size_t offset = 0;
    while (offset < data.size()) {
        size_t end = std::min(offset + fixed_size_, data.size());
        Chunk c;
        c.data.assign(data.begin() + offset, data.begin() + end);
        chunks.push_back(std::move(c));
        offset = end;
    }
    return chunks;
}

std::vector<Chunk> Chunker::chunk_cdc(const std::vector<uint8_t>& data) const {
    std::vector<Chunk> chunks;
    size_t start = 0;

    while (start < data.size()) {
        size_t boundary = find_boundary(data, start);
        Chunk c;
        c.data.assign(data.begin() + start, data.begin() + boundary);
        chunks.push_back(std::move(c));
        start = boundary;
    }
    return chunks;
}

size_t Chunker::find_boundary(const std::vector<uint8_t>& data, size_t offset) const {
    constexpr uint32_t WINDOW = 48;
    constexpr uint64_t PRIME  = 31;

    size_t min_end = std::min(static_cast<size_t>(offset + CDC_MIN_CHUNK), data.size());
    size_t max_end = std::min(static_cast<size_t>(offset + CDC_MAX_CHUNK), data.size());

    if (min_end == data.size()) return min_end;

    uint64_t hash = 0;
    uint64_t window_pow = 1;

    for (size_t i = offset; i < min_end; ++i) {
        hash = hash * PRIME + data[i];
        if (i >= offset + WINDOW) window_pow *= PRIME;
    }

    for (size_t i = min_end; i < max_end; ++i) {
        if (i >= offset + WINDOW) {
            hash -= window_pow * data[i - WINDOW];
        }
        hash = hash * PRIME + data[i];

        if ((hash & RABIN_MOD) == 0) {
            return i + 1;
        }
    }
    return max_end;
}
