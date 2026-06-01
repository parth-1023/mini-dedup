#include "stats.h"
#include <sstream>
#include <iomanip>

double Stats::dedup_ratio() const {
    uint64_t stored = bytes_stored.load();
    if (stored == 0) return 1.0;
    return static_cast<double>(bytes_ingested.load()) / stored;
}

double Stats::space_savings_pct() const {
    double ratio = dedup_ratio();
    if (ratio <= 1.0) return 0.0;
    return (1.0 - 1.0 / ratio) * 100.0;
}

double Stats::throughput_mbps() const {
    auto now    = std::chrono::steady_clock::now();
    double secs = std::chrono::duration<double>(now - start_time).count();
    if (secs < 1e-9) return 0.0;
    return (bytes_ingested.load() / 1e6) / secs;
}

void Stats::reset() {
    bytes_ingested   = 0;
    bytes_stored     = 0;
    chunks_total     = 0;
    chunks_deduped   = 0;
    blocks_reclaimed = 0;
    bytes_reclaimed  = 0;
    start_time       = std::chrono::steady_clock::now();
}

std::string Stats::summary() const {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);
    oss << "\n===== MiniDedup Stats =====\n";
    oss << "  Bytes ingested  : " << bytes_ingested.load()  << "\n";
    oss << "  Bytes stored    : " << bytes_stored.load()    << "\n";
    oss << "  Dedup ratio     : " << dedup_ratio()          << "x\n";
    oss << "  Space savings   : " << space_savings_pct()    << "%\n";
    oss << "  Chunks total    : " << chunks_total.load()    << "\n";
    oss << "  Chunks deduped  : " << chunks_deduped.load()  << "\n";
    oss << "  Throughput      : " << throughput_mbps()      << " MB/s\n";
    oss << "  Bytes reclaimed : " << bytes_reclaimed.load() << "\n";
    oss << "===========================\n";
    return oss.str();
}
