// BAKUGAN: every shader in the player's game files, for ReGPU to compile on the first start (Host::staticShaders),
// and the screen shown meanwhile (Host::bootScreen).
//
// UE3 keeps BAKUGAN's shaders in its packages (Game\Asset\*.xxx) as XGMicrocode containers (0x102A11xx: virtual
// part, then the physical part with the microcode). Most packages are LZO-compressed in 128 KB blocks. The
// search decompresses every chunk, finds the containers and hands ReGPU their microcode exactly as the game
// later loads it into memory (big endian, trimmed to the instructions it uses: ReGPU's runtime hash). Pixel
// shaders match the game's 1:1; vertex shaders are the shipped ones ReGPU rebuilds the game's patched
// variants from (VertexPatch, the seed's "V" lines). The list is saved in <cache>\regpu\bakugan_static_shaders.bin
// (the player's own game data, on the player's PC), so only the first start searches.
//
// The package search and the LZO1X decoder follow bakugan-lauta's shaders/tools/ue3_shader_scan.cpp
// (MIT, hedge-dev and contributors; see THIRD_PARTY_NOTICES.md).
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "regpu/regpu.h"
#include "gpu/ucode.h"
#include "bakugan_iso.h"

std::wstring BakuganGameImage(); // regpu_graphics_system.cpp: the game's disc image (.iso), or empty

namespace fs = std::filesystem;

extern const char kBakuganPipelineSeed[]; // regpu\seed\pipelines.manifest (players' pipelines), compiled in

namespace
{
// ---------------------------------------------------------------- LZO1X (lzo1x_decompress_safe), bounds-checked
bool Lzo(const uint8_t* in, size_t in_len, uint8_t* out, size_t out_len)
{
    const uint8_t* ip = in;
    const uint8_t* const ie = in + in_len;
    uint8_t* op = out;
    uint8_t* const oe = out + out_len;
    size_t t = 0;
    const uint8_t* m;
    auto need_in = [&](size_t n) { return size_t(ie - ip) >= n; };
    auto need_out = [&](size_t n) { return size_t(oe - op) >= n; };
    auto lit = [&](size_t n) {
        if (!need_in(n) || !need_out(n))
            return false;
        std::memcpy(op, ip, n);
        op += n;
        ip += n;
        return true;
    };
    auto copy = [&](const uint8_t* from, size_t n) {
        if (from < out || !need_out(n))
            return false;
        for (size_t i = 0; i < n; ++i)
            op[i] = from[i];
        op += n;
        return true;
    };
    auto run = [&](size_t base) -> bool {
        size_t v = base;
        while (need_in(1) && *ip == 0)
        {
            v += 255;
            ++ip;
        }
        if (!need_in(1))
            return false;
        t = v + *ip++;
        return true;
    };
    if (!need_in(1))
        return false;
    bool first = false;
    if (*ip > 17)
    {
        t = *ip++ - 17;
        if (t < 4)
            goto match_next;
        if (!lit(t))
            return false;
        first = true;
    }
    for (;;)
    {
        if (!first)
        {
            if (!need_in(1))
                return false;
            t = *ip++;
            if (t >= 16)
                goto match;
            if (t == 0 && !run(15))
                return false;
            if (!lit(t + 3))
                return false;
        }
        first = false;
        if (!need_in(1))
            return false;
        t = *ip++;
        if (t < 16)
        {
            if (!need_in(1))
                return false;
            m = op - (1 + 0x0800) - (t >> 2) - (size_t(*ip++) << 2);
            if (!copy(m, 3))
                return false;
            goto match_done;
        }
    match:
        for (;;)
        {
            if (t >= 64)
            {
                if (!need_in(1))
                    return false;
                m = op - 1 - ((t >> 2) & 7) - (size_t(*ip++) << 3);
                t = (t >> 5) - 1;
                if (!copy(m, t + 2))
                    return false;
            }
            else if (t >= 32)
            {
                t &= 31;
                if (t == 0 && !run(31))
                    return false;
                if (!need_in(2))
                    return false;
                m = op - 1 - ((ip[0] >> 2) + (size_t(ip[1]) << 6));
                ip += 2;
                if (!copy(m, t + 2))
                    return false;
            }
            else if (t >= 16)
            {
                m = op - (size_t(t & 8) << 11);
                t &= 7;
                if (t == 0 && !run(7))
                    return false;
                if (!need_in(2))
                    return false;
                m -= (ip[0] >> 2) + (size_t(ip[1]) << 6);
                ip += 2;
                if (m == op)
                    return op == oe; // end of stream
                m -= 0x4000;
                if (!copy(m, t + 2))
                    return false;
            }
            else
            {
                if (!need_in(1))
                    return false;
                m = op - 1 - (t >> 2) - (size_t(*ip++) << 2);
                if (!copy(m, 2))
                    return false;
            }
        match_done:
            t = ip[-2] & 3;
            if (t == 0)
                break;
        match_next:
            if (!lit(t))
                return false;
            if (!need_in(1))
                return false;
            t = *ip++;
        }
    }
}

uint32_t BE(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

uint64_t Fnv(const void* data, size_t bytes)
{
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < bytes; i++)
        h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

struct Found
{
    std::mutex mutex;
    std::unordered_set<uint64_t> seen;
    std::vector<regpu::ScannedShader> shaders;
};

// The containers in one buffer (a package's decompressed data).
void ScanContainers(const std::vector<uint8_t>& b, Found& found)
{
    const size_t n = b.size();
    for (size_t i = 0; i + 28 <= n; ++i)
    {
        if (b[i] != 0x10 || b[i + 1] != 0x2A || b[i + 2] != 0x11)
            continue;
        const uint32_t sig = BE(&b[i]), vs = BE(&b[i + 4]), ps = BE(&b[i + 8]);
        if (vs < 24 || vs > 0x40000 || ps == 0 || ps > 0x40000 || i + vs + ps > n)
            continue;
        const uint32_t header = BE(&b[i + 24]);
        if (size_t(header) + 8 > vs)
            continue;
        const size_t start = i + vs + BE(&b[i + header]);
        const uint32_t size = BE(&b[i + header + 4]);
        if (!size || (size & 3) || size > 0x20000 || start + size > i + vs + ps)
            continue;
        const bool pixel = !(sig & 1);
        // The microcode as the game puts it in memory: the bytes as they are (big-endian words).
        std::vector<uint32_t> code(size / 4);
        std::memcpy(code.data(), &b[start], size);
        code.resize(ucode::UsedDwords(code.data(), uint32_t(code.size())));
        if (code.empty())
            continue;
        const uint64_t hash = Fnv(code.data(), code.size() * 4) ^ (pixel ? 1 : 0);
        std::lock_guard lock(found.mutex);
        if (found.seen.insert(hash).second)
            found.shaders.push_back({ pixel, std::move(code) });
    }
}

// One package's bytes: every compressed chunk decompressed (the raw file when it has none).
void ScanPackageData(const std::vector<uint8_t>& d, Found& found)
{
    std::vector<uint8_t> plain;
    // A chunk: the tag, the tag again (BAKUGAN: the block size 0x20000), compressed and uncompressed sizes, then
    // (compressed, uncompressed) per 128 KB block, then the LZO blocks.
    for (size_t off = 0; off + 16 <= d.size(); ++off)
    {
        if (d[off] != 0x9E || BE(&d[off]) != 0x9E2A83C1u || (BE(&d[off + 4]) != 0x9E2A83C1u && BE(&d[off + 4]) != 0x20000u))
            continue;
        const uint32_t csize = BE(&d[off + 8]), usize = BE(&d[off + 12]);
        if (usize == 0 || usize > 0x4000000 || csize == 0 || csize > d.size())
            continue;
        const size_t blocks = (usize + 0x1FFFF) / 0x20000;
        const size_t table = off + 16;
        size_t data = table + blocks * 8;
        if (data > d.size())
            continue;
        uint64_t sumC = 0, sumU = 0;
        for (size_t k = 0; k < blocks; ++k)
        {
            sumC += BE(&d[table + k * 8]);
            sumU += BE(&d[table + k * 8 + 4]);
        }
        if (sumC != csize || sumU != usize || data + csize > d.size())
            continue;
        const size_t at = plain.size();
        plain.resize(at + usize);
        size_t produced = 0;
        bool ok = true;
        for (size_t k = 0; k < blocks && ok; ++k)
        {
            const uint32_t bc = BE(&d[table + k * 8]), bu = BE(&d[table + k * 8 + 4]);
            ok = Lzo(&d[data], bc, plain.data() + at + produced, bu);
            produced += bu;
            data += bc;
        }
        if (!ok)
        {
            plain.resize(at);
            continue;
        }
        off = data - 1;
    }
    // (Not the raw file of a compressed package: a container's magic can sit among the LZO literals.)
    ScanContainers(plain.empty() ? d : plain, found);
}

// One package in the game folder.
void ScanPackage(const fs::path& path, Found& found)
{
    std::vector<uint8_t> d;
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f)
        return;
    const std::streamsize size = f.tellg();
    if (size <= 0)
        return;
    d.resize(size_t(size));
    f.seekg(0);
    if (f.read(reinterpret_cast<char*>(d.data()), size))
        ScanPackageData(d, found);
}

// [bakuganisoshaders] One package inside a disc image, read in place (a few tries: reads through a share can come
// back short now and then).
void ScanIsoPackage(const std::wstring& iso, const BakuganIsoFile& file, Found& found)
{
    if (!file.size)
        return;
    FILE* f = _wfopen(iso.c_str(), L"rb");
    if (!f)
        return;
    std::vector<uint8_t> d(file.size);
    bool ok = false;
    for (int tries = 0; tries < 3 && !ok; tries++)
        ok = _fseeki64(f, int64_t(file.offset), SEEK_SET) == 0 && fread(d.data(), 1, d.size(), f) == d.size();
    fclose(f);
    if (ok)
        ScanPackageData(d, found);
}

// ---------------------------------------------------------------- the saved list
constexpr uint32_t kSavedMagic = 0x4D4B3953; // "BAKUGANS"
constexpr uint32_t kSavedVersion = 1;

fs::path SavedPath()
{
    return regpu::GetConfig().userDir / "bakugan_static_shaders.bin";  // finds nothing here and needs not: ~80 shaders in all, 0.4 s at a first start (BAKUGAN.md, checklist 9)
}

bool Load(std::vector<regpu::ScannedShader>& out)
{
    std::ifstream f(SavedPath(), std::ios::binary);
    uint32_t head[3] = {};
    if (!f.read(reinterpret_cast<char*>(head), sizeof(head)) || head[0] != kSavedMagic || head[1] != kSavedVersion)
        return false;
    out.reserve(head[2]);
    for (uint32_t i = 0; i < head[2]; i++)
    {
        uint32_t meta[2] = {};
        if (!f.read(reinterpret_cast<char*>(meta), sizeof(meta)) || meta[1] == 0 || meta[1] > 0x8000)
            return false;
        regpu::ScannedShader s{ meta[0] != 0, std::vector<uint32_t>(meta[1]) };
        if (!f.read(reinterpret_cast<char*>(s.code.data()), std::streamsize(meta[1] * 4)))
            return false;
        out.push_back(std::move(s));
    }
    return true;
}

void Save(const std::vector<regpu::ScannedShader>& shaders)
{
    std::error_code ec;
    fs::create_directories(SavedPath().parent_path(), ec);
    const fs::path tmp = SavedPath().wstring() + L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        const uint32_t head[3] = { kSavedMagic, kSavedVersion, uint32_t(shaders.size()) };
        f.write(reinterpret_cast<const char*>(head), sizeof(head));
        for (const auto& s : shaders)
        {
            const uint32_t meta[2] = { s.pixel ? 1u : 0u, uint32_t(s.code.size()) };
            f.write(reinterpret_cast<const char*>(meta), sizeof(meta));
            f.write(reinterpret_cast<const char*>(s.code.data()), std::streamsize(s.code.size() * 4));
        }
        if (!f)
            return;
    }
    fs::rename(tmp, SavedPath(), ec);
}

// The game's folder (bakugan.exe sets BAKUGAN_GAME_DIR to its game_data_root); empty for a disc image (BakuganGameImage).
fs::path GameDir()
{
    wchar_t buf[4096] = {};
    const DWORD n = GetEnvironmentVariableW(L"BAKUGAN_GAME_DIR", buf, DWORD(std::size(buf)));
    if (!n || n >= std::size(buf))
        return {};
    std::error_code ec;
    const fs::path dir = buf;
    return fs::is_directory(dir / "Asset", ec) ? dir : fs::path{};
}

// What the first start compiles: the pixel shaders players' pipelines use (the seed's "P vs ps ..." lines;
// all 17,000 would take FXC about an hour) and every vertex shader, which ReGPU only registers (the game draws
// patched copies of them, rebuilt from the seed's "V" lines).
std::vector<regpu::ScannedShader> ForFirstStart(std::vector<regpu::ScannedShader> all)
{
    std::unordered_set<uint64_t> used;
    for (const char* p = kBakuganPipelineSeed; p && *p;)
    {
        const char* end = std::strchr(p, '\n');
        if (p[0] == 'P' && p[1] == ' ')
        {
            char* next = nullptr;
            std::strtoull(p + 2, &next, 16);                        // vertex shader
            used.insert(std::strtoull(next, nullptr, 16));          // pixel shader
        }
        p = end ? end + 1 : p + std::strlen(p);
    }
    std::vector<regpu::ScannedShader> out;
    for (auto& s : all)
        if (!s.pixel || used.count(Fnv(s.code.data(), s.code.size() * 4) ^ 1))
            out.push_back(std::move(s));
    return out;
}
} // namespace

bool BakuganStaticShadersSaved()  // finds nothing here and needs not: ~80 shaders in all, 0.4 s at a first start (BAKUGAN.md, checklist 9)
{
    std::error_code ec;
    return fs::exists(SavedPath(), ec);
}

std::vector<regpu::ScannedShader> BakuganStaticShaders()  // finds nothing here and needs not: ~80 shaders in all, 0.4 s at a first start (BAKUGAN.md, checklist 9)
{
    std::vector<regpu::ScannedShader> out;
    if (Load(out))
        return ForFirstStart(std::move(out));
    out.clear();
    // The packages: Game\Asset\*.xxx in the game folder, or asset/*.xxx inside the disc image.
    struct Package
    {
        fs::path path;
        BakuganIsoFile inIso;
        uint64_t size;
    };
    std::vector<Package> packages;
    std::wstring image;
    std::error_code ec;
    if (const fs::path game = GameDir(); !game.empty())
    {
        for (auto it = fs::directory_iterator(game / "Asset", ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension() == ".xxx")
                packages.push_back({ it->path(), {}, uint64_t(fs::file_size(it->path(), ec)) });
    }
    else if (image = BakuganGameImage(); !image.empty())
    {
        std::vector<BakuganIsoFile> files;
        BakuganIsoFiles(image, files);
        for (auto& file : files)
            if (file.name.rfind("asset/", 0) == 0 && file.name.size() > 4 && file.name.compare(file.name.size() - 4, 4, ".xxx") == 0)
                packages.push_back({ {}, file, file.size });
    }
    if (packages.empty())
        return out;
    // Largest first: the threads finish together.
    std::sort(packages.begin(), packages.end(), [](const Package& a, const Package& b) { return a.size > b.size; });
    Found found;
    std::atomic<size_t> next{ 0 };
    // From a disc image fewer threads at a time: one file, read from many places at once, is slower.
    const unsigned threads = std::clamp(std::thread::hardware_concurrency() / 2, 2u, image.empty() ? 8u : 4u);
    std::vector<std::thread> workers;
    for (unsigned t = 0; t < threads; t++)
        workers.emplace_back([&] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            for (size_t i; (i = next++) < packages.size();)
                if (image.empty())
                    ScanPackage(packages[i].path, found);
                else
                    ScanIsoPackage(image, packages[i].inIso, found);
        });
    for (auto& w : workers)
        w.join();
    out = std::move(found.shaders);
    if (!out.empty())
        Save(out); // all of them: a newer seed picks from the same list
    return ForFirstStart(std::move(out));
}
