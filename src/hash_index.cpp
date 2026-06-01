#include "hash_index.h"
#include <numeric>

size_t HashIndex::Hash256Hasher::operator()(const Hash256& h) const {
    size_t seed = 0;
    for (uint8_t byte : h) {
        seed ^= static_cast<size_t>(byte) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
    return seed;
}

std::optional<BlockID> HashIndex::lookup(const Hash256& hash) const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = index_.find(hash);
    if (it == index_.end()) return std::nullopt;
    return it->second;
}

void HashIndex::insert(const Hash256& hash, BlockID id) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    index_.emplace(hash, id);
}

void HashIndex::remove(const Hash256& hash) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    index_.erase(hash);
}

size_t HashIndex::size() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return index_.size();
}
