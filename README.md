# MiniDedup — Block-Level Data Deduplication Engine

This document explains **everything** about this project — from "what even is deduplication" all the way down to the bytes inside the block store file. After reading this, you should understand exactly how data flows through MiniDedup without needing to read the code.

---

## Table of Contents

1. [What is Deduplication?](#1-what-is-deduplication)
2. [Storage Background](#2-storage-background)
3. [Project Overview](#3-project-overview)
4. [File Structure](#4-file-structure)
5. [The Journey of a File (Write Path)](#5-the-journey-of-a-file-write-path)
6. [The Journey of a File (Read Path)](#6-the-journey-of-a-file-read-path)
7. [Deep Dive: Each Component](#7-deep-dive-each-component)
8. [How Content-Defined Chunking Works](#8-how-content-defined-chunking-works)
9. [How Garbage Collection Works](#9-how-garbage-collection-works)
10. [Building and Running](#10-building-and-running)
11. [Understanding the Output](#11-understanding-the-output)
12. [Extending the Project](#12-extending-the-project)

---

## 1. What is Deduplication?

**Data deduplication** is a storage technique that eliminates redundant copies of data. Instead of storing the same bytes over and over, you store them *once* and keep pointers to that single copy everywhere else they appear.

### Real-World Uses:

- **Backup systems** (Veeam, restic, Borg): the same OS files appear in every nightly snapshot — dedup means each unique block is stored once across all snapshots.
- **All-flash arrays** (Pure Storage / Everpure, NetApp): VMs spun from the same base image share 90%+ of their blocks. Dedup turns "100 VMs × 50 GB" into "1 × 50 GB + small deltas."
- **Cloud storage** (Dropbox, S3 with dedup tiers): identical files uploaded by different users are coalesced.
- **WAN replication**: only transmit blocks the remote side doesn't already have.

### What Our Dedup Engine Does:

```
Input File(s) → [MiniDedup] → Block Store + Manifest(s)
                     ↓
              - Splits file into chunks (CDC)
              - Hashes each chunk (SHA-256)
              - Stores unique chunks once
              - Returns a manifest (recipe to rebuild file)
```

If you ingest the *same* 10 MB file 5 times, the disk only holds ~10 MB — not 50 MB.

---

## 2. Storage Background

### The Layers of a Storage Stack

When you write a file, the bytes travel through several layers:

```
┌─────────────────────────────────────────────────────────┐
│ Application                │ "Save my document.pdf"     │
├─────────────────────────────────────────────────────────┤
│ Filesystem (ext4, APFS)    │ Inodes, directories, perms │
├─────────────────────────────────────────────────────────┤
│ Dedup / Compression Layer  │ ← MiniDedup lives here     │
├─────────────────────────────────────────────────────────┤
│ Block Device               │ Raw 4 KB sectors           │
├─────────────────────────────────────────────────────────┤
│ Physical Media (SSD/HDD)   │ Actual silicon / platters  │
└─────────────────────────────────────────────────────────┘
```

A real array (Pure FlashArray, etc.) intercepts writes between the filesystem and the device and performs dedup transparently. MiniDedup is the simplified educational version of that layer.

### Fixed-Size vs. Variable-Size Chunking

How you cut data into chunks completely determines how well dedup works.

**Fixed-size chunking** — cut every 4 KB:

```
Original file:   [AAAA][BBBB][CCCC][DDDD][EEEE]
After inserting one byte at the start:
                 [XAAA][ABBB][BCCC][CDDD][DEEE][E]
                  ↑     ↑     ↑     ↑     ↑     ↑
                  ALL CHUNKS DIFFERENT — 0% DEDUP HITS!
```

**Content-Defined Chunking (CDC)** — cut at content-defined boundaries:

```
Original file:   [AAAA|BBBBB|CCC|DDDDDD|EEEE]
After inserting one byte at the start:
                 [XAAAA|BBBBB|CCC|DDDDDD|EEEE]
                  ↑     ↑     ↑   ↑      ↑
                  only first chunk changed — rest dedup perfectly
```

This is why every serious dedup system uses CDC. MiniDedup implements it with a **Rabin-Karp rolling hash**.

### The Five Things Every Dedup System Needs

| Thing | What it does | In MiniDedup |
|---|---|---|
| Chunker | Cuts data into pieces | `Chunker` (CDC or fixed) |
| Fingerprint | Identifies each chunk | `Hash256` (SHA-256) |
| Hash Index | Maps fingerprint → block | `HashIndex` |
| Block Store | Holds the actual bytes | `BlockStore` (flat file) |
| Garbage Collector | Reclaims dead blocks | `GarbageCollector` |

---

## 3. Project Overview

### What This Project Does

```
┌──────────────┐     ┌──────────────┐     ┌──────────────┐
│ Input File   │     │  MiniDedup   │     │ Block Store  │
│ (any bytes)  │ ──► │              │ ──► │ (.bin file)  │
└──────────────┘     │ - Chunk      │     └──────────────┘
                     │ - Hash       │     ┌──────────────┐
                     │ - Dedup      │ ──► │  Manifest    │
                     │ - Store      │     │ (BlockIDs)   │
                     │ - GC         │     └──────────────┘
                     └──────────────┘
```

### Key Properties

| Property | Value |
|---|---|
| Language | C++17 |
| Chunking | CDC via Rabin-Karp (default) or fixed-size |
| Fingerprint | SHA-256 (OpenSSL) |
| Concurrency | Custom thread pool, parallel hashing |
| Hash Index | `std::unordered_map` under `std::shared_mutex` |
| Block Store | Flat append-only binary file + in-memory metadata |
| GC | Mark-and-compact (rewrites live blocks) |
| Tests | GoogleTest (16 tests, fetched via CMake) |

---

## 4. File Structure

```
MiniDedup/
├── CMakeLists.txt              # Root build configuration
├── README.md                   # This file!
├── include/                    # Header files (declarations)
│   ├── common.h                # Hash256, BlockID, BlockMeta, constants
│   ├── chunker.h               # Splits buffers into chunks
│   ├── hash_index.h            # SHA-256 → BlockID lookup table
│   ├── block_store.h           # Persistent flat-file backend
│   ├── thread_pool.h           # Generic worker thread pool
│   ├── dedup_engine.h          # ★ Top-level orchestrator ★
│   ├── gc.h                    # Garbage collector wrapper
│   └── stats.h                 # Telemetry counters
│
├── src/                        # Implementation files
│   ├── chunker.cpp             # Rabin-Karp boundary search
│   ├── hash_index.cpp          # Reader/writer locked map
│   ├── block_store.cpp         # File I/O + metadata index
│   ├── thread_pool.cpp         # Worker loop
│   ├── dedup_engine.cpp        # ★ The write/read/remove path ★
│   ├── gc.cpp                  # Compaction trigger
│   └── stats.cpp               # Ratio / throughput math
│
├── cli/
│   └── main.cpp                # CLI: write / read / gc / stats / bench
│
├── tests/                      # GoogleTest suite
│   ├── CMakeLists.txt
│   ├── test_chunker.cpp        # CDC + fixed-size correctness
│   ├── test_hash_index.cpp     # Concurrent insert/lookup safety
│   ├── test_dedup_engine.cpp   # End-to-end write/read/dedup/GC
│   └── test_gc.cpp             # Reclamation correctness
│
└── data/                       # (Sample inputs go here)
```

---

## 5. The Journey of a File (Write Path)

Let's trace what happens when you call `engine.write("/path/to/file.iso")`.

### Step 1: Load File Into Memory

```cpp
auto data = load_file(filepath);   // std::vector<uint8_t>
stats_.bytes_ingested += data.size();
```

The whole file is read into a byte buffer. (A real system would stream it; we load for simplicity.)

### Step 2: Chunk the File

```cpp
auto chunks = chunker_.chunk(data);
stats_.chunks_total += chunks.size();
```

The chunker walks `data` and produces a list of `Chunk` objects. Each chunk is a `std::vector<uint8_t>` of variable length (~2 KB to 16 KB for CDC, target average 4 KB).

```
Input bytes:   [████████████████████████████████████████]
                ↓ CDC boundaries determined by rolling hash
Chunks:        [██████][████][██████████][████][████████]
                C0     C1    C2          C3    C4
```

### Step 3: Hash Each Chunk in Parallel

```cpp
std::vector<std::future<Hash256>> hash_futures;
for (const auto& chunk : chunks) {
    hash_futures.push_back(
        thread_pool_.submit([this, &chunk]{
            return hash_chunk(chunk);   // SHA-256
        })
    );
}
```

SHA-256 is CPU-bound — perfect for parallelism. The thread pool spreads the work across all hardware threads.

```
              ┌──► Worker 0 ──► SHA-256(C0) ──► hash0
Chunks ──┬───►├──► Worker 1 ──► SHA-256(C1) ──► hash1
         │   ├──► Worker 2 ──► SHA-256(C2) ──► hash2
         │   ├──► Worker 3 ──► SHA-256(C3) ──► hash3
         │   └──► Worker 4 ──► SHA-256(C4) ──► hash4
         │                              ↓
         │   Futures gathered in original chunk order
```

### Step 4: For Each Chunk — Dedup or Store

We walk the futures *in order* (so the manifest matches file order):

```cpp
for (size_t i = 0; i < chunks.size(); ++i) {
    Hash256 hash = hash_futures[i].get();
    auto existing = hash_index_.lookup(hash);

    if (existing.has_value()) {
        // DUPLICATE — we already have this exact block
        block_store_.inc_ref(*existing);
        manifest.block_ids.push_back(*existing);
        stats_.chunks_deduped++;
    } else {
        // NEW — write to disk, register in index
        BlockMeta meta = block_store_.write(chunks[i].data);
        hash_index_.insert(hash, meta.id);
        manifest.block_ids.push_back(meta.id);
        stats_.bytes_stored += chunks[i].data.size();
    }
}
```

The two paths in pictures:

```
Hash exists in index?
  ├── YES (duplicate) ─► inc ref_count, record existing BlockID
  └── NO  (unique)    ─► append bytes to .bin file
                          insert hash → new BlockID
                          record new BlockID
```

### Step 5: Return a Manifest

```cpp
struct FileManifest {
    std::string name;             // "/path/to/file.iso"
    std::vector<BlockID> block_ids;  // [7, 4, 9, 4, 12, ...]
    uint64_t original_size;       // 10485760
};
```

The manifest is the **recipe** to rebuild the file: an ordered list of block IDs. Notice block IDs can repeat — that's the whole point. The same block ID appearing 100 times means the file references that one block 100 times.

---

## 6. The Journey of a File (Read Path)

To rebuild the file from a manifest:

```cpp
auto bytes = engine.read(manifest);
```

### Internally

```cpp
// Snapshot the metadata index once (instead of scanning per block)
auto blocks = block_store_.all_blocks();
std::unordered_map<BlockID, BlockMeta> by_id;
for (const auto& m : blocks) by_id[m.id] = m;

// Concatenate blocks in manifest order
for (BlockID id : manifest.block_ids) {
    auto data = block_store_.read(by_id[id]);
    result.insert(result.end(), data.begin(), data.end());
}
```

Each `block_store_.read()` seeks to the recorded offset and reads `length` bytes from the flat file. Because the manifest preserves order, the rebuilt buffer is byte-identical to the original.

```
manifest.block_ids:  [7, 4, 9, 4, 12, ...]
                      │  │  │  │  │
                      ▼  ▼  ▼  ▼  ▼
Block Store File:    ...[b7]...[b4]...[b9]...[b12]...
                      │  │  │  │  │
                      ▼  ▼  ▼  ▼  ▼
Reassembled output:  [b7][b4][b9][b4][b12]...   ← same as original input
```

---

## 7. Deep Dive: Each Component

### `common.h`

**Purpose:** Type aliases and constants shared by everyone.

```cpp
using Hash256 = std::array<uint8_t, 32>;   // SHA-256 digest
using BlockID = uint64_t;

struct BlockMeta {
    BlockID id;
    uint64_t offset;     // Where in the .bin file the block starts
    uint32_t length;     // How many bytes long
    uint32_t ref_count;  // How many manifests reference this block
};
```

CDC parameters live here too — `CDC_MIN_CHUNK = 2 KB`, `CDC_MAX_CHUNK = 16 KB`, `CDC_AVG_CHUNK = 4 KB`, `RABIN_MOD = 1 << 13` (controls cut frequency).

### `chunker.h` / `chunker.cpp`

**Purpose:** Split a byte buffer into chunks.

Two strategies:

- `FIXED_SIZE`: trivial — cut every N bytes.
- `CDC`: slide a Rabin-Karp rolling hash window; cut when `(hash & RABIN_MOD) == 0`.

The CDC implementation enforces a minimum chunk size (prevents pathologically small chunks) and a maximum (caps memory and ensures progress on data that never hits the boundary fingerprint).

### `hash_index.h` / `hash_index.cpp`

**Purpose:** Fast lookup from `Hash256` to `BlockID`.

It's a `std::unordered_map` guarded by `std::shared_mutex`. The reason: lookups vastly outnumber inserts during a typical write of a duplicate-heavy file, and `shared_mutex` allows concurrent readers.

```cpp
std::shared_lock<std::shared_mutex>  lock(mutex_);  // Readers: parallel
std::unique_lock<std::shared_mutex>  lock(mutex_);  // Writers: exclusive
```

There's also a custom hasher for `std::array<uint8_t, 32>` because the standard library doesn't provide one — it folds the 32 bytes into a `size_t` with FNV-style mixing.

### `block_store.h` / `block_store.cpp`

**Purpose:** Persistent storage of block bytes + an in-memory metadata index.

**On disk:** one flat binary file. Blocks are appended sequentially with no header per block — just raw bytes back-to-back.

**In memory:** `unordered_map<BlockID, BlockMeta>` recording where every block lives.

```
.bin file layout (after writing 3 unique blocks):
   ┌────────────┬────────────┬────────────┐
   │ Block 0    │ Block 1    │ Block 2    │
   │ 4096 bytes │ 3072 bytes │ 5120 bytes │
   └────────────┴────────────┴────────────┘
   offset=0     offset=4096  offset=7168

meta_index_ (in RAM):
   {0 → {id=0, offset=0,    length=4096, ref_count=3}}
   {1 → {id=1, offset=4096, length=3072, ref_count=1}}
   {2 → {id=2, offset=7168, length=5120, ref_count=7}}
```

Thread safety: a single `std::mutex` (`meta_mutex_`) protects both the file handle and the metadata map. Held across writes, reads, ref-count changes, and the full compaction routine.

### `thread_pool.h` / `thread_pool.cpp`

**Purpose:** Run callable tasks on a fixed pool of worker threads.

The classic pattern:

```cpp
template<typename F, typename... Args>
auto submit(F&& f, Args&&... args) {
    auto task = std::make_shared<std::packaged_task<ReturnType()>>(
        std::bind(std::forward<F>(f), std::forward<Args>(args)...)
    );
    auto future = task->get_future();
    { lock queue; tasks_.push([task]{ (*task)(); }); }
    cv_.notify_one();
    return future;
}
```

Each worker thread loops:

```cpp
while (true) {
    wait until tasks_ is non-empty (or stop_);
    if (stop_ && empty) return;
    pop task; run task;
}
```

The destructor sets `stop_ = true`, notifies all workers, and joins.

### `dedup_engine.h` / `dedup_engine.cpp`

**Purpose:** The conductor. Owns the chunker, hash index, block store, thread pool, and stats — and wires them together for `write`, `read`, `remove`, and `gc`.

This is the only class the CLI actually talks to.

### `gc.h` / `gc.cpp`

**Purpose:** Wrap `BlockStore::compact()` with logging and a no-op shortcut.

```cpp
uint64_t GarbageCollector::run() {
    // 1. Snapshot blocks
    // 2. Count dead (ref_count == 0)
    // 3. If zero, return early
    // 4. Otherwise call store_.compact()
}
```

### `stats.h` / `stats.cpp`

**Purpose:** Telemetry counters and derived metrics.

Counters are `std::atomic<uint64_t>` for lock-free increments from any thread. Derived values:

```
dedup_ratio       = bytes_ingested / bytes_stored
space_savings_pct = (1 - 1/ratio) × 100
throughput_mbps   = bytes_ingested / elapsed_seconds / 1e6
```

---

## 8. How Content-Defined Chunking Works

CDC is the secret sauce. Without it, dedup ratios collapse the moment data shifts by even one byte.

### The Idea

Slide a fixed-size *window* across the buffer. At every position, compute a rolling hash of the bytes currently in the window. Whenever the hash matches a chosen fingerprint (we use `hash & RABIN_MOD == 0`), declare a chunk boundary at that position.

Because the cut depends only on the *content of the recent N bytes*, inserting or deleting bytes elsewhere doesn't move the cut points around the unchanged regions.

### Rabin-Karp Rolling Hash

The rolling hash is a polynomial in a prime base:

```
hash(b₀, b₁, ..., bₙ₋₁) = (b₀·Pⁿ⁻¹ + b₁·Pⁿ⁻² + ... + bₙ₋₁) mod 2⁶⁴
```

The magic: when the window slides by one byte, you don't recompute from scratch. You subtract the byte falling out and shift in the new byte:

```cpp
hash -= window_pow * data[i - WINDOW];   // remove old byte
hash = hash * PRIME + data[i];           // shift in new byte
```

That's O(1) per byte instead of O(WINDOW).

### Our Boundary-Search Loop (simplified)

```cpp
size_t Chunker::find_boundary(const std::vector<uint8_t>& data, size_t offset) {
    constexpr uint32_t WINDOW = 48;
    constexpr uint64_t PRIME  = 31;

    size_t min_end = offset + CDC_MIN_CHUNK;   // 2 KB floor
    size_t max_end = offset + CDC_MAX_CHUNK;   // 16 KB ceiling

    // 1. Prime the hash over the first window
    uint64_t hash = 0, window_pow = 1;
    for (size_t i = offset; i < min_end; ++i) {
        hash = hash * PRIME + data[i];
        if (i >= offset + WINDOW) window_pow *= PRIME;
    }

    // 2. Slide forward, looking for fingerprint match
    for (size_t i = min_end; i < max_end; ++i) {
        hash -= window_pow * data[i - WINDOW];
        hash = hash * PRIME + data[i];
        if ((hash & RABIN_MOD) == 0) return i + 1;   // CUT!
    }
    return max_end;   // forced cut at the cap
}
```

### Why the Min / Max Bounds?

| Bound | Why |
|---|---|
| `CDC_MIN_CHUNK = 2 KB` | Prevents tiny chunks. Without this you get nasty metadata overhead. |
| `CDC_MAX_CHUNK = 16 KB` | Guarantees forward progress on input where the fingerprint never matches. |
| `CDC_AVG_CHUNK = 4 KB` | Implied by `RABIN_MOD = 1<<13` — average ~one cut per 4 KB of data. |

### The Byte-Shift Test

`tests/test_chunker.cpp` includes the canonical correctness test for CDC:

```cpp
TEST(ChunkerCDC, ByteShiftStability) {
    // Create a buffer, then prepend one byte.
    // After the first chunk absorbs the shift, the rest should match.
    EXPECT_GT(matches, 70% of trailing chunks);
}
```

For fixed-size chunking this test would score 0%. For CDC it's typically 80–90%.

---

## 9. How Garbage Collection Works

Reference counting handles deletes lazily — `dec_ref` is O(1) and just decrements. Actual reclamation happens during a separate **compaction** pass.

### The Lifecycle

```
[Block alive, ref_count = 3]
        │
        │  manifest A deleted → dec_ref → ref_count = 2
        │  manifest B deleted → dec_ref → ref_count = 1
        │  manifest C deleted → dec_ref → ref_count = 0
        ▼
[Block DEAD — bytes still on disk, but no one references them]
        │
        │  engine.gc() called
        ▼
[GarbageCollector::run]
   ├── scan meta_index_ for ref_count == 0
   ├── if none: return 0
   └── else call BlockStore::compact()
        │
        ▼
[BlockStore::compact]
   1. acquire meta_mutex_ (hold for the whole operation)
   2. sort blocks by offset
   3. open tmp file
   4. for each block:
        if ref_count == 0: skip, accumulate "reclaimed" bytes
        else: read old offset, write to tmp at new offset, update meta
   5. close files
   6. std::filesystem::rename(tmp, store_path_)
   7. reopen store_file_, update write_offset_
   8. return reclaimed
```

### Visual

Before:

```
.bin file:
  ┌────┬────┬────┬────┬────┐
  │ B0 │ B1 │ B2 │ B3 │ B4 │   ref_counts: [2, 0, 5, 0, 1]
  └────┴────┴────┴────┴────┘                    ↑       ↑
                                                dead    dead
```

After `compact()`:

```
.bin file (rewritten):
  ┌────┬────┬────┐
  │ B0 │ B2 │ B4 │   ref_counts: [2, 5, 1]
  └────┴────┴────┘
  meta_index_ updated to new offsets; B1 and B3 erased.
  Reclaimed bytes = len(B1) + len(B3).
```

### Why Hold the Lock Across the Whole Compaction?

Because `meta_index_` is the only source of truth for "where is block N on disk?". If we released the lock mid-compaction, another thread could call `read(meta)` and get bytes from the wrong place. By holding it for the entire read-rewrite-rename sequence, no other thread can observe a half-compacted state.

(This is the "hardest bug" mentioned in interview talking points — the spec text originally locked too narrowly and would have deadlocked when `compact()` called `all_blocks()` which itself locks. The implementation fixes it by inlining the snapshot under one lock acquisition.)

---

## 10. Building and Running

### Prerequisites

- **macOS or Linux**
- A C++17 compiler (`clang++` or `g++`)
- **CMake ≥ 3.16**
- **OpenSSL** (for SHA-256)

On macOS:

```bash
brew install cmake openssl
```

On Ubuntu/Debian:

```bash
sudo apt-get install cmake libssl-dev build-essential
```

### Build

```bash
cd MiniDedup
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=RelWithDebInfo
make -j$(sysctl -n hw.ncpu)   # or: make -j$(nproc) on Linux
```

This produces:

- `build/minidedup` — the CLI
- `build/tests/minidedup_tests` — the GoogleTest binary

The `CMakeLists.txt` auto-detects Homebrew OpenSSL on macOS via `brew --prefix openssl`.

### Run Tests

```bash
./tests/minidedup_tests
```

You should see 16 tests across 5 suites, all green.

### Run the CLI

```bash
# Ingest a single file
./minidedup write /tmp/store.bin /path/to/some/file

# Print stats (note: see §11 about per-process state)
./minidedup stats /tmp/store.bin

# Force a garbage-collection pass
./minidedup gc /tmp/store.bin

# Benchmark: write the same file N times and print final stats
./minidedup bench /tmp/store.bin /path/to/some/file 10
```

### Generate a High-Dedup Test File

```bash
python3 -c "
import os
block = os.urandom(4096)
with open('/tmp/dedup_test.bin', 'wb') as f:
    for _ in range(2560): f.write(block)   # 10 MB
"

rm -f /tmp/store.bin
./minidedup bench /tmp/store.bin /tmp/dedup_test.bin 5
```

Expected: a dedup ratio well above 5× (the file itself is internally redundant, so each single write is already heavily deduped; doing it 5× compounds the effect).

---

## 11. Understanding the Output

### Sample Output

```
Benchmarking: writing "/tmp/dedup_test.bin" 5 times...

===== MiniDedup Stats =====
  Bytes ingested  : 52428800
  Bytes stored    : 2163001
  Dedup ratio     : 24.24x
  Space savings   : 95.87%
  Chunks total    : 25580
  Chunks deduped  : 24524
  Throughput      : 219.31 MB/s
  Bytes reclaimed : 0
===========================
```

### What Each Line Means

| Field | Meaning |
|---|---|
| `Bytes ingested` | Total bytes you handed to `engine.write()` |
| `Bytes stored` | Bytes physically written to the .bin file (unique blocks only) |
| `Dedup ratio` | `ingested / stored` — bigger is better |
| `Space savings` | `(1 − 1/ratio) × 100`, the more intuitive percentage |
| `Chunks total` | Number of chunks produced across all writes |
| `Chunks deduped` | Of those, how many matched an existing hash |
| `Throughput` | Ingest rate (MB/s) — limited by SHA-256 + I/O |
| `Bytes reclaimed` | Bytes recovered by GC compactions in this process |

### Important: Per-Process State

Each `./minidedup ...` invocation is a **fresh process**. The `Stats` struct, the `HashIndex`, and the in-memory `meta_index_` all start empty.

That means:

- The `.bin` file persists on disk.
- The *bytes* are still there.
- But the metadata that says "block 7 starts at offset 18432 with ref_count 3" is **rebuilt empty** on startup.

So running `stats` or `gc` in a separate command sees an empty engine, even though `/tmp/store.bin` is non-empty. To get meaningful cross-invocation results, do everything inside one `bench` run.

This is a known, deliberate simplification — the spec doesn't include serialization of the indexes. **Persisting `meta_index_` and the hash index to a sidecar file on shutdown and reloading them on startup is the natural next feature.**

---

## 12. Extending the Project

### Ideas for Improvement

1. **Persist the metadata index**
   - On shutdown, write `meta_index_` and the hash index to `store.meta`.
   - On startup, reload them. Suddenly `stats` and `gc` work across runs.

2. **Stream large files instead of loading into RAM**
   - Replace `load_file()` with a chunk-by-chunk reader.
   - Lets you ingest files larger than memory.

3. **Swap SHA-256 for BLAKE3 or xxHash128**
   - SHA-256 is collision-resistant but slow.
   - BLAKE3 is ~10× faster on modern CPUs and still cryptographically strong.

4. **Add a compression layer**
   - After dedup, run each unique block through LZ4 or zstd.
   - Dedup + compression stack naturally (dedup removes whole-block repeats; compression removes intra-block repeats).

5. **Add a delta-replication command**
   - Given a remote manifest, transmit only block IDs the remote doesn't have.
   - This is exactly the WAN-replication problem real storage teams work on.

6. **Bloom filter in front of the hash index**
   - For very large block counts, a Bloom filter rejects "definitely not present" lookups in O(1) without hitting the map.

7. **Multi-file manifests**
   - Save manifests to disk so you can `read` a file in a separate invocation.

---

## Summary

This dedup engine demonstrates:

1. **Content-Defined Chunking** — why byte-shift stability matters, and how a rolling hash gives it to you.
2. **Cryptographic Fingerprinting** — using SHA-256 as a content address.
3. **Reference Counting** — O(1) deletes with deferred reclamation.
4. **Mark-and-Compact GC** — reclaiming dead bytes without blocking writes for too long.
5. **Concurrent Pipelines** — using a thread pool to parallelize CPU-bound hashing, plus reader/writer locks on the hot read path.
6. **End-to-End Telemetry** — measuring the thing you actually care about (the dedup ratio).

The big idea: **identity is content, not name**. Once you address blocks by what's inside them, redundant copies become free.
