#pragma once
#include "common.h"
#include <unordered_map>
#include <mutex>
#include <fstream>
#include <string>

class BlockStore {
public:
    explicit BlockStore(const std::string& store_path);
    ~BlockStore();

    BlockMeta write(const std::vector<uint8_t>& data);
    std::vector<uint8_t> read(const BlockMeta& meta) const;

    void inc_ref(BlockID id);
    bool dec_ref(BlockID id);

    std::vector<BlockMeta> all_blocks() const;
    uint64_t compact();

    uint64_t total_bytes_stored() const;
    uint64_t live_bytes() const;

private:
    std::string store_path_;
    mutable std::fstream store_file_;

    mutable std::mutex meta_mutex_;
    std::unordered_map<BlockID, BlockMeta> meta_index_;
    BlockID next_id_{0};
    uint64_t write_offset_{0};
};
