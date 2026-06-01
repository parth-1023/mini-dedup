#include "dedup_engine.h"
#include <iostream>
#include <fstream>
#include <string>
#include <cstring>

void print_usage(const char* prog) {
    std::cerr << "Usage:\n"
              << "  " << prog << " write  <store> <file>     Ingest a file\n"
              << "  " << prog << " read   <store> <file>     Read back a file (prints hex)\n"
              << "  " << prog << " gc     <store>            Run garbage collection\n"
              << "  " << prog << " stats  <store>            Print store statistics\n"
              << "  " << prog << " bench  <store> <file> <N> Write file N times (dedup test)\n";
}

int main(int argc, char* argv[]) {
    if (argc < 3) { print_usage(argv[0]); return 1; }

    const std::string cmd        = argv[1];
    const std::string store_path = argv[2];

    DedupEngine engine(store_path, ChunkingStrategy::CDC);

    if (cmd == "write") {
        if (argc < 4) { print_usage(argv[0]); return 1; }
        auto manifest = engine.write(argv[3]);
        std::cout << "Wrote \"" << manifest.name << "\" -> "
                  << manifest.block_ids.size() << " blocks, "
                  << manifest.original_size << " bytes\n";
        engine.print_stats();

    } else if (cmd == "gc") {
        uint64_t reclaimed = engine.gc();
        std::cout << "GC complete. Reclaimed " << reclaimed << " bytes.\n";

    } else if (cmd == "stats") {
        engine.print_stats();

    } else if (cmd == "bench") {
        if (argc < 5) { print_usage(argv[0]); return 1; }
        int n = std::stoi(argv[4]);
        std::cout << "Benchmarking: writing \"" << argv[3] << "\" " << n << " times...\n";
        for (int i = 0; i < n; ++i) {
            engine.write(argv[3]);
            if ((i + 1) % 10 == 0)
                std::cout << "  " << (i + 1) << "/" << n << " writes done\n";
        }
        engine.print_stats();

    } else {
        print_usage(argv[0]);
        return 1;
    }

    return 0;
}
