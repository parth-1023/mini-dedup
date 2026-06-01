#pragma once
#include "common.h"
#include <unordered_map>
#include <shared_mutex>
#include <optional>

class HashIndex {
public:
    std::optional<BlockID> lookup(const Hash256& hash) const;
    void insert(const Hash256& hash, BlockID id);
    void remove(const Hash256& hash);
    size_t size() const;

private:
    struct Hash256Hasher {
        size_t operator()(const Hash256& h) const;
    };

    mutable std::shared_mutex mutex_;
    std::unordered_map<Hash256, BlockID, Hash256Hasher> index_;
};
