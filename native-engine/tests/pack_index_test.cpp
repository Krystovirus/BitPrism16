#include "pack/prism_pack_loader.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace bitprism::pack;

int main() {
    const std::string tmpPath = "bitprism_test_index.bin";

    constexpr uint32_t kBuckets = 32;
    PackHeader hdr{};
    hdr.magic       = kPackMagic;
    hdr.version     = kPackVersion;
    hdr.tileSizePx  = 64;
    hdr.paddingPx   = 4;
    hdr.atlasWidth  = 2048;
    hdr.atlasHeight = 2048;
    hdr.bucketCount = kBuckets;
    hdr.tileCount   = 2;

    std::vector<TileAtlasEntry> table(kBuckets);
    // Intentional hash collision: both map to slot (0x05 & 31) == 5
    const uint64_t hashA = 0x1122334455660005ull;
    const uint64_t hashB = 0xAABBCCDDEEFF0025ull;

    TileAtlasEntry entryA{hashA, 0, 3, 4, 1, 0, 1.25f, 0.0f};
    TileAtlasEntry entryB{hashB, 1, 7, 9, 7, 1, 1.50f, 2.2f};

    table[5] = entryA;
    table[6] = entryB; // Linear probed next slot

    {
        std::ofstream out(tmpPath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
        out.write(reinterpret_cast<const char*>(table.data()),
                  static_cast<std::streamsize>(table.size() * sizeof(TileAtlasEntry)));
    }

    PrismPackIndex idx;
    if (!idx.open(tmpPath)) {
        std::fprintf(stderr, "FAIL: Could not open valid BPPK index\n");
        std::remove(tmpPath.c_str());
        return 1;
    }

    const TileAtlasEntry* foundA = idx.find(hashA);
    const TileAtlasEntry* foundB = idx.find(hashB);
    const TileAtlasEntry* foundMiss = idx.find(0xDEADBEEF00000005ull);

    if (!foundA || foundA->cellX != 3 || foundA->cellY != 4 || foundA->materialTag != 1) {
        std::fprintf(stderr, "FAIL: Entry A lookup mismatch\n");
        idx.close();
        std::remove(tmpPath.c_str());
        return 1;
    }
    if (!foundB || foundB->pageIndex != 1 || foundB->cellX != 7 || foundB->flags != 1) {
        std::fprintf(stderr, "FAIL: Entry B linear-probing collision lookup failed\n");
        idx.close();
        std::remove(tmpPath.c_str());
        return 1;
    }
    if (foundMiss != nullptr) {
        std::fprintf(stderr, "FAIL: Missing hash unexpectedly matched\n");
        idx.close();
        std::remove(tmpPath.c_str());
        return 1;
    }
    idx.close();

    // Verify corrupt header rejection
    hdr.magic = 0xDEADBEEFu;
    {
        std::ofstream out(tmpPath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    }
    if (idx.open(tmpPath)) {
        std::fprintf(stderr, "FAIL: Corrupt BPPK header was accepted\n");
        idx.close();
        std::remove(tmpPath.c_str());
        return 1;
    }

    std::remove(tmpPath.c_str());
    std::printf("PASS: pack_index_test (BPPK v1 mmap/MapViewOfFile + linear-probe collision + corrupt rejection)\n");
    return 0;
}
