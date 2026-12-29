#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace bitprism::pack {

constexpr uint32_t kPackMagic   = 0x4B505042u; // "BPPK"
constexpr uint32_t kPackVersion = 1u;

struct PackHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t tileSizePx;
    uint32_t paddingPx;
    uint32_t atlasWidth;
    uint32_t atlasHeight;
    uint32_t bucketCount; // Power of 2 (>= 16)
    uint32_t tileCount;
};

struct TileAtlasEntry {
    uint64_t tileHash;      // 0 = empty slot in open-addressing hash table
    uint16_t pageIndex;     // Texture2DArray layer
    uint16_t cellX;         // Cell X coordinate
    uint16_t cellY;         // Cell Y coordinate
    uint8_t  materialTag;   // MaterialTag mirror
    uint8_t  flags;         // bit 0: hasEmissive, bit 1: isSprite
    float    normalScale;   // Normal relief intensity (default 1.0)
    float    emissiveBoost; // Radiance Cascades emissive boost
};

static_assert(sizeof(PackHeader) == 32, "PackHeader layout mismatch");
static_assert(sizeof(TileAtlasEntry) == 24, "TileAtlasEntry layout mismatch");

class PrismPackIndex {
public:
    PrismPackIndex() = default;
    ~PrismPackIndex() { close(); }

    PrismPackIndex(const PrismPackIndex&) = delete;
    PrismPackIndex& operator=(const PrismPackIndex&) = delete;

    bool open(const std::string& indexPath) {
        close();

        void* mapped = nullptr;
        size_t fileSize = 0;

#if defined(_WIN32)
        HANDLE hFile = ::CreateFileA(indexPath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                     nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE) return false;

        LARGE_INTEGER liSize{};
        if (!::GetFileSizeEx(hFile, &liSize) || liSize.QuadPart < static_cast<LONGLONG>(sizeof(PackHeader))) {
            ::CloseHandle(hFile);
            return false;
        }
        fileSize = static_cast<size_t>(liSize.QuadPart);

        HANDLE hMap = ::CreateFileMappingA(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
        ::CloseHandle(hFile);
        if (!hMap) return false;

        mapped = ::MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
        if (!mapped) {
            ::CloseHandle(hMap);
            return false;
        }
        m_winMapHandle = hMap;
#else
        const int fd = ::open(indexPath.c_str(), O_RDONLY);
        if (fd < 0) return false;

        struct stat st{};
        if (::fstat(fd, &st) != 0 || st.st_size < static_cast<off_t>(sizeof(PackHeader))) {
            ::close(fd);
            return false;
        }
        fileSize = static_cast<size_t>(st.st_size);
        mapped = ::mmap(nullptr, fileSize, PROT_READ, MAP_PRIVATE, fd, 0);
        ::close(fd);
        if (mapped == MAP_FAILED) return false;
#endif

        const auto* hdr = reinterpret_cast<const PackHeader*>(mapped);
        const bool isPow2 = (hdr->bucketCount >= 16u) && ((hdr->bucketCount & (hdr->bucketCount - 1u)) == 0u);
        const size_t expectedSize = sizeof(PackHeader) +
                                    static_cast<size_t>(hdr->bucketCount) * sizeof(TileAtlasEntry);

        if (hdr->magic != kPackMagic || hdr->version != kPackVersion ||
            !isPow2 || fileSize < expectedSize) {
            m_base = mapped;
            m_fileSize = fileSize;
            close();
            return false;
        }

        m_base     = mapped;
        m_fileSize = fileSize;
        m_header   = hdr;
        m_entries  = reinterpret_cast<const TileAtlasEntry*>(
            static_cast<const uint8_t*>(mapped) + sizeof(PackHeader)
        );
        return true;
    }

    void close() {
        if (m_base) {
#if defined(_WIN32)
            ::UnmapViewOfFile(m_base);
            if (m_winMapHandle) {
                ::CloseHandle(m_winMapHandle);
                m_winMapHandle = nullptr;
            }
#else
            ::munmap(m_base, m_fileSize);
#endif
            m_base     = nullptr;
            m_fileSize = 0;
            m_header   = nullptr;
            m_entries  = nullptr;
        }
    }

    bool isOpen() const { return m_header != nullptr; }
    const PackHeader* header() const { return m_header; }

    // O(1) open-addressing lookup with linear probing
    const TileAtlasEntry* find(uint64_t tileHash) const {
        if (!m_entries || tileHash == 0u) return nullptr;

        const uint32_t mask = m_header->bucketCount - 1u;
        uint32_t slot = static_cast<uint32_t>(tileHash) & mask;

        for (uint32_t probe = 0; probe < m_header->bucketCount; ++probe) {
            const TileAtlasEntry& e = m_entries[slot];
            if (e.tileHash == 0u) return nullptr;
            if (e.tileHash == tileHash) return &e;
            slot = (slot + 1u) & mask;
        }
        return nullptr;
    }

private:
    void*                 m_base     = nullptr;
    size_t                m_fileSize = 0;
    const PackHeader*     m_header   = nullptr;
    const TileAtlasEntry* m_entries  = nullptr;
#if defined(_WIN32)
    HANDLE                m_winMapHandle = nullptr;
#endif
};

} // namespace bitprism::pack
