#include "block_store.h"
#include <stdexcept>
#include <cstring>
#include <algorithm>
#include <filesystem>

BlockStore::BlockStore(const std::string& store_path)
    : store_path_(store_path) {
    store_file_.open(store_path_, std::ios::in | std::ios::out | std::ios::binary);
    if (!store_file_.is_open()) {
        // Create fresh
        std::ofstream create(store_path_, std::ios::binary);
        create.close();
        store_file_.open(store_path_, std::ios::in | std::ios::out | std::ios::binary);
    }
    if (!store_file_.is_open()) {
        throw std::runtime_error("Failed to open block store: " + store_path_);
    }
    store_file_.seekg(0, std::ios::end);
    write_offset_ = static_cast<uint64_t>(store_file_.tellg());
}

BlockStore::~BlockStore() {
    if (store_file_.is_open()) store_file_.close();
}

BlockMeta BlockStore::write(const std::vector<uint8_t>& data) {
    std::lock_guard<std::mutex> lock(meta_mutex_);

    BlockMeta meta;
    meta.id        = next_id_++;
    meta.offset    = write_offset_;
    meta.length    = static_cast<uint32_t>(data.size());
    meta.ref_count = 1;

    store_file_.seekp(write_offset_);
    store_file_.write(reinterpret_cast<const char*>(data.data()), data.size());
    store_file_.flush();

    write_offset_ += data.size();
    meta_index_[meta.id] = meta;

    return meta;
}

std::vector<uint8_t> BlockStore::read(const BlockMeta& meta) const {
    std::lock_guard<std::mutex> lock(meta_mutex_);

    std::vector<uint8_t> buf(meta.length);
    store_file_.seekg(meta.offset);
    store_file_.read(reinterpret_cast<char*>(buf.data()), meta.length);
    return buf;
}

void BlockStore::inc_ref(BlockID id) {
    std::lock_guard<std::mutex> lock(meta_mutex_);
    auto it = meta_index_.find(id);
    if (it != meta_index_.end()) ++it->second.ref_count;
}

bool BlockStore::dec_ref(BlockID id) {
    std::lock_guard<std::mutex> lock(meta_mutex_);
    auto it = meta_index_.find(id);
    if (it == meta_index_.end()) return false;
    if (it->second.ref_count > 0) --it->second.ref_count;
    return it->second.ref_count == 0;
}

std::vector<BlockMeta> BlockStore::all_blocks() const {
    std::lock_guard<std::mutex> lock(meta_mutex_);
    std::vector<BlockMeta> result;
    result.reserve(meta_index_.size());
    for (const auto& [id, meta] : meta_index_) result.push_back(meta);
    return result;
}

uint64_t BlockStore::compact() {
    std::lock_guard<std::mutex> lock(meta_mutex_);

    std::vector<BlockMeta> all;
    all.reserve(meta_index_.size());
    for (const auto& [id, meta] : meta_index_) all.push_back(meta);
    std::sort(all.begin(), all.end(),
              [](const BlockMeta& a, const BlockMeta& b){ return a.offset < b.offset; });

    std::string tmp_path = store_path_ + ".tmp";
    std::fstream tmp(tmp_path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!tmp.is_open()) throw std::runtime_error("Cannot create temp store for compaction");

    uint64_t new_offset = 0;
    uint64_t reclaimed  = 0;

    for (auto& meta : all) {
        if (meta.ref_count == 0) {
            reclaimed += meta.length;
            meta_index_.erase(meta.id);
            continue;
        }
        store_file_.seekg(meta.offset);
        std::vector<uint8_t> buf(meta.length);
        store_file_.read(reinterpret_cast<char*>(buf.data()), meta.length);

        tmp.write(reinterpret_cast<char*>(buf.data()), meta.length);
        meta_index_[meta.id].offset = new_offset;
        new_offset += meta.length;
    }
    tmp.close();
    store_file_.close();

    std::filesystem::rename(tmp_path, store_path_);

    store_file_.open(store_path_, std::ios::in | std::ios::out | std::ios::binary);
    write_offset_ = new_offset;

    return reclaimed;
}

uint64_t BlockStore::total_bytes_stored() const {
    std::lock_guard<std::mutex> lock(meta_mutex_);
    uint64_t total = 0;
    for (const auto& [id, meta] : meta_index_) total += meta.length;
    return total;
}

uint64_t BlockStore::live_bytes() const {
    std::lock_guard<std::mutex> lock(meta_mutex_);
    uint64_t live = 0;
    for (const auto& [id, meta] : meta_index_)
        if (meta.ref_count > 0) live += meta.length;
    return live;
}
