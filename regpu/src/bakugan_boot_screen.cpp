// BAKUGAN: the screen ReGPU shows while it compiles the shaders on the first start (Host::bootScreen): 1280x720
// RGBA8, drawn with GDI in the NOBK.Online look (the pre-game window's colours and fonts: Barlow Condensed
// ExtraBold and Michroma from <bakugan.exe folder>\fonts, OFL).
// [bakuganbootsharp] Drawn at the output's 16:9 size through Host::bootScreenSized (owner, 27 Nov: "very pixelated"):
// the layout below is written for 1280x720 and scaled (S()), fonts at the real pixel size.
// [bakuganbootart] Behind it the game's own title screen (its stone wheel and logo). bakugan.exe reads it from the player's
// files (src/menu/boot_media.cpp) and hands it over through nobk_regpu_boot_art; the title music is played there too.
// Without it the plain NOBK screen is shown.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace
{
// [bakuganbootsharp] The size this frame is drawn at: 1280x720, or the output's 16:9 size (Host::bootScreenSized), and
// the layout scale (the layout below is written for 1280x720).
int kW = 1280, kH = 720;
float kS = 1.0f;
int S(float v)
{
    return int(v * kS + 0.5f);
}

void LoadFonts()
{
    static std::once_flag once;
    std::call_once(once, [] {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::filesystem::path dir = std::filesystem::path(exe).parent_path() / "resources" / "fonts";
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) dir = std::filesystem::path(exe).parent_path() / "fonts";  // older layout
        for (const wchar_t* f : { L"BarlowCondensed-ExtraBold.ttf", L"Michroma-Regular.ttf" })
            AddFontResourceExW((dir / f).c_str(), FR_PRIVATE, nullptr);
    });
}

HFONT Font(int px, const wchar_t* face)
{
    return CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

int TextWidth(HDC dc, const std::wstring& s)
{
    SIZE sz{};
    GetTextExtentPoint32W(dc, s.c_str(), int(s.size()), &sz);
    return sz.cx;
}

void Text(HDC dc, int x, int y, const std::wstring& s, COLORREF c)
{
    SetTextColor(dc, c);
    TextOutW(dc, x, y, s.c_str(), int(s.size()));
}

void Centered(HDC dc, int y, const std::wstring& s, COLORREF c)
{
    Text(dc, (kW - TextWidth(dc, s)) / 2, y, s, c);
}

struct Px
{
    uint8_t* bits; // BGRA, top-down
    void Blend(int x, int y, int r, int g, int b, float a)
    {
        if (x < 0 || y < 0 || x >= kW || y >= kH || a <= 0)
            return;
        a = std::min(a, 1.0f);
        uint8_t* p = bits + (size_t(y) * kW + x) * 4;
        p[0] = uint8_t(p[0] + (b - p[0]) * a);
        p[1] = uint8_t(p[1] + (g - p[1]) * a);
        p[2] = uint8_t(p[2] + (r - p[2]) * a);
    }
    void Circle(float cx, float cy, float rad, int r, int g, int b)
    {
        for (int y = int(cy - rad - 1); y <= int(cy + rad + 1); y++)
            for (int x = int(cx - rad - 1); x <= int(cx + rad + 1); x++)
                Blend(x, y, r, g, b, rad + 0.5f - std::hypot(x + 0.5f - cx, y + 0.5f - cy));
    }
    void Rect(int x0, int y0, int x1, int y1, int r, int g, int b, float a = 1.0f)
    {
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
                Blend(x, y, r, g, b, a);
    }
};

// The dark red glow of the pre-game window, behind everything.
const std::vector<uint8_t>& Background()
{
    static std::vector<uint8_t> bg;
    static int bw = 0, bh = 0;
    if (bg.empty() || bw != kW || bh != kH)
    {
        bw = kW;
        bh = kH;
        bg.resize(size_t(kW) * kH * 4);
        for (int y = 0; y < kH; y++)
            for (int x = 0; x < kW; x++)
            {
                const float dx = (x - kW * 0.5f) / (kW * 0.62f), dy = (y - kH * 0.44f) / (kH * 0.72f);
                const float g = std::clamp(1.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
                const float glow = g * g;
                uint8_t* p = &bg[(size_t(y) * kW + x) * 4];
                p[2] = uint8_t(10 + 78 * glow); // red
                p[1] = uint8_t(6 + 10 * glow);
                p[0] = uint8_t(6 + 8 * glow);
                p[3] = 255;
            }
    }
    return bg;
}

// Bilinear resize of a BGRA picture (the 720p title picture to the screen's size: smooth, not blocky).
std::vector<uint8_t> Resize(const std::vector<uint8_t>& src, int sw, int sh, int dw, int dh)
{
    std::vector<uint8_t> dst(size_t(dw) * dh * 4);
    for (int y = 0; y < dh; y++)
    {
        const float fy = std::clamp((y + 0.5f) * sh / dh - 0.5f, 0.0f, float(sh - 1));
        const int y0 = int(fy), y1 = std::min(sh - 1, y0 + 1);
        const float ty = fy - y0;
        for (int x = 0; x < dw; x++)
        {
            const float fx = std::clamp((x + 0.5f) * sw / dw - 0.5f, 0.0f, float(sw - 1));
            const int x0 = int(fx), x1 = std::min(sw - 1, x0 + 1);
            const float tx = fx - x0;
            const uint8_t* a = &src[(size_t(y0) * sw + x0) * 4];
            const uint8_t* b = &src[(size_t(y0) * sw + x1) * 4];
            const uint8_t* c = &src[(size_t(y1) * sw + x0) * 4];
            const uint8_t* d = &src[(size_t(y1) * sw + x1) * 4];
            uint8_t* o = &dst[(size_t(y) * dw + x) * 4];
            for (int k = 0; k < 3; k++)
                o[k] = uint8_t((a[k] * (1 - tx) + b[k] * tx) * (1 - ty) + (c[k] * (1 - tx) + d[k] * tx) * ty + 0.5f);
            o[3] = 255;
        }
    }
    return dst;
}

// The game's title screen (BGRA), given by bakugan.exe before the renderer needs it.
std::mutex g_artMutex;
std::vector<uint8_t> g_art;
int g_artW = 0, g_artH = 0;

// It at this frame's size, darkened at the edges and towards the bottom (where the progress goes). Empty: not given.
const std::vector<uint8_t>& ArtBackground()
{
    static std::vector<uint8_t> art;
    static int aw = 0, ah = 0;
    std::lock_guard<std::mutex> lock(g_artMutex);
    if (g_art.empty())
        return art;
    if (aw != kW || ah != kH)
    {
        std::vector<uint8_t> frame = Resize(g_art, g_artW, g_artH, kW, kH);
        const float fold = 430.0f * kH / 720.0f;
        for (int y = 0; y < kH; y++)
            for (int x = 0; x < kW; x++)
            {
                const float dx = (x - kW * 0.5f) / (kW * 0.5f * 1.15f), dy = (y - kH * 0.5f) / (kH * 0.5f * 1.25f);
                const float edge = std::clamp((std::sqrt(dx * dx + dy * dy) - 0.55f) / 0.6f, 0.0f, 1.0f) * 0.47f;
                const float bottom = y > fold ? 0.92f * float(y - fold) / float(kH - fold) : 0.0f;
                const float keep = (1.0f - edge) * (1.0f - bottom);
                uint8_t* p = &frame[(size_t(y) * kW + x) * 4];
                p[0] = uint8_t(p[0] * keep + 4 * (1.0f - keep));
                p[1] = uint8_t(p[1] * keep + 4 * (1.0f - keep));
                p[2] = uint8_t(p[2] * keep + 8 * (1.0f - keep));
            }
        art = std::move(frame);
        aw = kW;
        ah = kH;
    }
    return art;
}

void CopyOut(const void* bits, std::vector<uint8_t>& rgba)
{
    rgba.resize(size_t(kW) * kH * 4);
    const uint8_t* s = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < size_t(kW) * kH; i++)
    {
        rgba[i * 4 + 0] = s[i * 4 + 2];
        rgba[i * 4 + 1] = s[i * 4 + 1];
        rgba[i * 4 + 2] = s[i * 4 + 0];
        rgba[i * 4 + 3] = 255;
    }
}

// The title screen, the work's title and progress under the game's logo, the small NOBK·ONLINE wordmark top left.
bool DrawArtScreen(HDC dc, void* bits, const std::vector<uint8_t>& art, const wchar_t* title, uint32_t done, uint32_t total)
{
    std::memcpy(bits, art.data(), art.size());
    Px px{ static_cast<uint8_t*>(bits) };
    SetBkMode(dc, TRANSPARENT);
    HFONT brand = Font(S(30), L"Barlow Condensed ExtraBold");
    HGDIOBJ oldFont = SelectObject(dc, brand);
    const int w1 = TextWidth(dc, L"NOBK"), gap = S(16);
    Text(dc, S(40), S(28), L"NOBK", RGB(245, 240, 232));
    Text(dc, S(40) + w1 + gap, S(28), L"ONLINE", RGB(245, 240, 232));
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    std::wstring head = title ? title : L"";
    std::wstring sub = L"Only on the first start, and once after an update. The next starts skip this.";
    if (head == L"PREPARING SHADERS")
    {
        head = L"PREPARING THE GAME";
        sub = L"Looking for the shaders in your game files. This takes a few seconds.";
    }
    HFONT cinzel = Font(S(28), L"Michroma");
    SelectObject(dc, cinzel);
    Centered(dc, S(556), head, RGB(122, 222, 255));
    HFONT small = Font(S(23), L"Barlow Condensed ExtraBold");
    SelectObject(dc, small);
    Centered(dc, S(600), sub, RGB(186, 204, 218));

    const int x0 = S(390), x1 = S(890), y0 = S(640), y1 = S(652), b = std::max(1, S(2));
    GdiFlush();
    px.Circle(S(40) + w1 + gap * 0.5f, S(28) + tm.tmAscent * 0.55f + S(1), 3.5f * kS, 226, 36, 48);
    px.Rect(x0 - b, y0 - b, x1 + b, y1 + b, 70, 110, 150);
    px.Rect(x0, y0, x1, y1, 8, 14, 24);
    if (total)
    {
        const float f = std::clamp(float(done) / float(total), 0.0f, 1.0f);
        const int xe = x0 + int((x1 - x0) * f);
        for (int x = x0; x < xe; x++)
        {
            const float t = float(x - x0) / float(x1 - x0);
            px.Rect(x, y0, x + 1, y1, int(12 + 45 * t), int(120 + 91 * t), int(170 + 85 * t));
        }
        px.Rect(x0, y0, xe, y0 + S(3), 235, 250, 255, 0.35f);
        wchar_t line[96];
        swprintf(line, std::size(line), L"%u / %u   ·   %u%%", done, total, unsigned(f * 100.0f + 0.5f));
        SelectObject(dc, small);
        Centered(dc, S(662), line, RGB(222, 234, 242));
    }
    else
        px.Rect(x0, y0, x1, y1, 122, 222, 255, 0.28f);
    GdiFlush();
    SelectObject(dc, oldFont);
    for (HFONT f : { brand, cinzel, small })
        DeleteObject(f);
    return true;
}
} // namespace

void BakuganBootScreenEnd() {}

// [bakuganprebootart] bakugan.exe gives the title picture it read from the player's files (src/menu/boot_media.cpp)
extern "C" __declspec(dllexport) void nobk_regpu_boot_art(const uint8_t* bgra, int w, int h)
{
    if (!bgra || w <= 0 || h <= 0)
        return;
    std::lock_guard<std::mutex> lock(g_artMutex);
    g_art.assign(bgra, bgra + size_t(w) * h * 4);
    g_artW = w;
    g_artH = h;
}

static bool DrawBootScreen(const wchar_t* title, uint32_t done, uint32_t total, std::vector<uint8_t>& rgba)
{
    LoadFonts();
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = kW;
    bi.bmiHeader.biHeight = -kH; // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!bmp || !bits)
    {
        if (dc)
            DeleteDC(dc);
        return false;
    }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    const std::vector<uint8_t>& art = ArtBackground();
    if (!art.empty())
    {
        const bool ok = DrawArtScreen(dc, bits, art, title, done, total);
        SelectObject(dc, oldBmp);
        if (ok)
            CopyOut(bits, rgba);
        DeleteObject(bmp);
        DeleteDC(dc);
        return ok;
    }
    std::memcpy(bits, Background().data(), Background().size());
    Px px{ static_cast<uint8_t*>(bits) };
    SetBkMode(dc, TRANSPARENT);

    // NOBK·ONLINE, the site's wordmark: white words, a red dot between them
    HFONT brand = Font(S(76), L"Barlow Condensed ExtraBold");
    HGDIOBJ oldFont = SelectObject(dc, brand);
    const int w1 = TextWidth(dc, L"NOBK"), w2 = TextWidth(dc, L"ONLINE"), gap = S(34);
    const int bx = (kW - (w1 + gap + w2)) / 2, by = S(150);
    Text(dc, bx, by, L"NOBK", RGB(245, 240, 232));
    Text(dc, bx + w1 + gap, by, L"ONLINE", RGB(245, 240, 232));
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    GdiFlush();
    px.Circle(bx + w1 + gap * 0.5f, by + tm.tmAscent * 0.55f + S(2), 7.5f * kS, 226, 36, 48);

    // what is being done, in the game's gold
    std::wstring head = title ? title : L"";
    std::wstring sub = L"Only on the first start, and once after an update. The next starts skip this.";
    if (head == L"PREPARING SHADERS")
    {
        head = L"PREPARING THE GAME";
        sub = L"Looking for the shaders in your game files. This takes a few seconds.";
    }
    HFONT cinzel = Font(S(36), L"Michroma");
    SelectObject(dc, cinzel);
    Centered(dc, S(318), head, RGB(122, 222, 255));
    HFONT small = Font(S(26), L"Barlow Condensed ExtraBold");
    SelectObject(dc, small);
    Centered(dc, S(384), sub, RGB(186, 204, 218));

    // the progress bar: gold on a dark track; sliding while the total is not known yet
    const int x0 = S(340), x1 = S(940), y0 = S(444), y1 = S(460), bd = std::max(1, S(2));
    GdiFlush();
    px.Rect(x0 - bd, y0 - bd, x1 + bd, y1 + bd, 70, 110, 150);
    px.Rect(x0, y0, x1, y1, 8, 14, 24);
    if (total)
    {
        const float f = std::clamp(float(done) / float(total), 0.0f, 1.0f);
        const int xe = x0 + int((x1 - x0) * f);
        for (int x = x0; x < xe; x++)
        {
            const float t = float(x - x0) / float(x1 - x0);
            px.Rect(x, y0, x + 1, y1, int(12 + 45 * t), int(120 + 91 * t), int(170 + 85 * t));
        }
        px.Rect(x0, y0, xe, y0 + S(4), 235, 250, 255, 0.35f);
        wchar_t line[96];
        swprintf(line, std::size(line), L"%u / %u   ·   %u%%", done, total, unsigned(f * 100.0f + 0.5f));
        SelectObject(dc, small);
        Centered(dc, S(478), line, RGB(222, 234, 242));
    }
    else // searching: no count yet (one frame stays up meanwhile, so no animation)
        px.Rect(x0, y0, x1, y1, 122, 222, 255, 0.28f);
    HFONT foot = Font(S(22), L"Barlow Condensed ExtraBold");
    SelectObject(dc, foot);
    Centered(dc, S(660), L"nobkonline.com", RGB(110, 130, 146));
    GdiFlush();

    rgba.resize(size_t(kW) * kH * 4);
    const uint8_t* s = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < size_t(kW) * kH; i++)
    {
        rgba[i * 4 + 0] = s[i * 4 + 2];
        rgba[i * 4 + 1] = s[i * 4 + 1];
        rgba[i * 4 + 2] = s[i * 4 + 0];
        rgba[i * 4 + 3] = 255;
    }
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBmp);
    for (HFONT f : { brand, cinzel, small, foot })
        DeleteObject(f);
    DeleteObject(bmp);
    DeleteDC(dc);
    return true;
}

bool BakuganBootScreen(const wchar_t* title, uint32_t done, uint32_t total, std::vector<uint8_t>& rgba)
{
    kW = 1280;
    kH = 720;
    kS = 1.0f;
    return DrawBootScreen(title, done, total, rgba);
}

// [bakuganbootsharp] Host::bootScreenSized: drawn at the output's 16:9 size (2560x1440 on a 1440p screen), text and
// bars sharp, the title picture scaled smoothly.
bool BakuganBootScreenSized(const wchar_t* title, uint32_t done, uint32_t total, uint32_t width, uint32_t height,
                        std::vector<uint8_t>& rgba)
{
    if (width < 640 || height < 360 || width > 7680 || height > 4320)
        return false;
    kW = int(width);
    kH = int(height);
    kS = float(height) / 720.0f;
    return DrawBootScreen(title, done, total, rgba);
}
