#pragma once
#include <cstdint>
#include <atomic>
#include <chrono>
#include <string>

struct Stats {
    std::atomic<uint64_t> bytes_ingested{0};
    std::atomic<uint64_t> bytes_stored{0};
    std::atomic<uint64_t> chunks_total{0};
    std::atomic<uint64_t> chunks_deduped{0};
    std::atomic<uint64_t> blocks_reclaimed{0};
    std::atomic<uint64_t> bytes_reclaimed{0};

    std::chrono::steady_clock::time_point start_time;

    double dedup_ratio() const;
    double space_savings_pct() const;
    double throughput_mbps() const;

    void reset();
    std::string summary() const;
};
