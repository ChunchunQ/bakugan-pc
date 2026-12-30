#include "bakugan_iso.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <utility>

// [bakuganisoshaders] Every file in a game given as a disc image (.iso, XDVDFS; Redump images have the game partition
// at one of the offsets below): lower-case path ("media/d00.bin"), byte offset in the image, size.
// Used for the title picture and music (src/menu/boot_media.cpp) and for the shader search (bakugan_static_shaders.cpp).
bool BakuganIsoFiles(const std::wstring& iso, std::vector<BakuganIsoFile>& files)
{
    files.clear();
    FILE* f = _wfopen(iso.c_str(), L"rb");
    if (!f)
        return false;
    // Reads through a network share can come back short now and then: a few tries.
    auto readAt = [&](uint64_t off, void* dst, size_t n) {
        for (int tries = 0; tries < 3; tries++)
            if (_fseeki64(f, int64_t(off), SEEK_SET) == 0 && fread(dst, 1, n, f) == n)
                return true;
        return false;
    };
    uint64_t base = UINT64_MAX;
    for (uint64_t off : { 0ull, 0x2080000ull, 0xFD90000ull, 0x18300000ull })
    {
        char magic[20];
        if (readAt(off + 0x10000, magic, 20) && std::memcmp(magic, "MICROSOFT*XBOX*MEDIA", 20) == 0)
        {
            base = off;
            break;
        }
    }
    uint32_t rootSector = 0, rootSize = 0;
    if (base == UINT64_MAX || !readAt(base + 0x10000 + 20, &rootSector, 4) || !readAt(base + 0x10000 + 24, &rootSize, 4))
    {
        fclose(f);
        return false;
    }
    auto lower = [](std::string x) {
        for (char& c : x)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return x;
    };
    // Each directory is a binary tree of entries (left, right, sector, size, attributes, name).
    std::vector<std::pair<std::string, std::pair<uint32_t, uint32_t>>> dirs{ { "", { rootSector, rootSize } } };
    for (size_t di = 0; di < dirs.size() && di < 4096; di++)
    {
        const auto [prefix, ds] = dirs[di];
        if (ds.second == 0 || ds.second > (16u << 20))
            continue;
        std::vector<uint8_t> d(ds.second);
        if (!readAt(base + uint64_t(ds.first) * 2048, d.data(), d.size()))
            continue;
        std::vector<size_t> stack{ 0 }, seen;
        while (!stack.empty())
        {
            const size_t o = stack.back();
            stack.pop_back();
            if (o + 14 > d.size() || std::find(seen.begin(), seen.end(), o) != seen.end())
                continue;
            seen.push_back(o);
            uint16_t l, r;
            uint32_t sec, sz;
            std::memcpy(&l, &d[o], 2);
            std::memcpy(&r, &d[o + 2], 2);
            std::memcpy(&sec, &d[o + 4], 4);
            std::memcpy(&sz, &d[o + 8], 4);
            const uint8_t attr = d[o + 12], nl = d[o + 13];
            if (l == 0xFFFF || o + 14 + nl > d.size())
                continue;
            if (l)
                stack.push_back(size_t(l) * 4);
            if (r)
                stack.push_back(size_t(r) * 4);
            const std::string name = prefix + lower(std::string(reinterpret_cast<const char*>(&d[o + 14]), nl));
            if (attr & 0x10)
                dirs.push_back({ name + "/", { sec, sz } });
            else
                files.push_back({ name, base + uint64_t(sec) * 2048, sz });
        }
    }
    fclose(f);
    return !files.empty();
}
