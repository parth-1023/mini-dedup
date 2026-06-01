#pragma once
#include "common.h"
#include "chunker.h"
#include "hash_index.h"
#include "block_store.h"
#include "thread_pool.h"
#include "stats.h"
#include <vector>
#include <string>

struct FileManifest {
    std::string name;
    std::vector<BlockID> block_ids;
    uint64_t original_size{0};
};

class DedupEngine {
public:
    DedupEngine(const std::string& store_path,
                ChunkingStrategy strategy = ChunkingStrategy::CDC,
                size_t num_threads = 0);

    FileManifest write(const std::string& filepath);
    std::vector<uint8_t> read(const FileManifest& manifest);
    void remove(const FileManifest& manifest);
    uint64_t gc();

    void print_stats() const;
    const Stats& stats() const { return stats_; }

private:
    Chunker chunker_;
    HashIndex hash_index_;
    BlockStore block_store_;
    ThreadPool thread_pool_;
    mutable Stats stats_;

    Hash256 hash_chunk(const Chunk& chunk) const;
    static std::vector<uint8_t> load_file(const std::string& path);
};
