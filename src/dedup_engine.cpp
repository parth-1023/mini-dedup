#include "dedup_engine.h"
#include "gc.h"
#include <openssl/sha.h>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <future>
#include <iostream>
#include <unordered_map>

DedupEngine::DedupEngine(const std::string& store_path,
                         ChunkingStrategy strategy,
                         size_t num_threads)
    : chunker_(strategy),
      block_store_(store_path),
      thread_pool_(num_threads == 0
                   ? std::thread::hardware_concurrency()
                   : num_threads) {
    stats_.start_time = std::chrono::steady_clock::now();
}

Hash256 DedupEngine::hash_chunk(const Chunk& chunk) const {
    Hash256 digest;
    SHA256(chunk.data.data(), chunk.data.size(), digest.data());
    return digest;
}

FileManifest DedupEngine::write(const std::string& filepath) {
    auto data = load_file(filepath);
    if (data.empty()) throw std::runtime_error("Empty or unreadable file: " + filepath);

    stats_.bytes_ingested += data.size();

    auto chunks = chunker_.chunk(data);
    stats_.chunks_total += chunks.size();

    std::vector<std::future<Hash256>> hash_futures;
    hash_futures.reserve(chunks.size());
    for (const auto& chunk : chunks) {
        hash_futures.push_back(
            thread_pool_.submit([this, &chunk] { return hash_chunk(chunk); })
        );
    }

    FileManifest manifest;
    manifest.name          = filepath;
    manifest.original_size = data.size();

    for (size_t i = 0; i < chunks.size(); ++i) {
        Hash256 hash = hash_futures[i].get();
        auto existing = hash_index_.lookup(hash);

        if (existing.has_value()) {
            block_store_.inc_ref(*existing);
            manifest.block_ids.push_back(*existing);
            stats_.chunks_deduped++;
        } else {
            BlockMeta meta = block_store_.write(chunks[i].data);
            hash_index_.insert(hash, meta.id);
            manifest.block_ids.push_back(meta.id);
            stats_.bytes_stored += chunks[i].data.size();
        }
    }
    return manifest;
}

std::vector<uint8_t> DedupEngine::read(const FileManifest& manifest) {
    std::vector<uint8_t> result;
    result.reserve(manifest.original_size);

    auto blocks = block_store_.all_blocks();
    std::unordered_map<BlockID, BlockMeta> by_id;
    by_id.reserve(blocks.size());
    for (const auto& m : blocks) by_id[m.id] = m;

    for (BlockID id : manifest.block_ids) {
        auto it = by_id.find(id);
        if (it == by_id.end()) continue;
        auto block_data = block_store_.read(it->second);
        result.insert(result.end(), block_data.begin(), block_data.end());
    }
    return result;
}

void DedupEngine::remove(const FileManifest& manifest) {
    for (BlockID id : manifest.block_ids) {
        bool dead = block_store_.dec_ref(id);
        (void)dead;
    }
}

uint64_t DedupEngine::gc() {
    GarbageCollector gc(block_store_);
    uint64_t reclaimed = gc.run();
    stats_.bytes_reclaimed += reclaimed;
    return reclaimed;
}

void DedupEngine::print_stats() const {
    std::cout << stats_.summary() << std::endl;
}

std::vector<uint8_t> DedupEngine::load_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open file: " + path);
    return std::vector<uint8_t>(
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()
    );
}
