// BAKUGAN: PlayStation buttons and keyboard keycaps. The game's buttons are in nine pictures: its font's (font/font.bin, U+2460.., the line below every menu), common_16.xtx,
// the window's win_16.xtx, and the battle's, the name page's and the rule page's (g_16_button, g_16_3, wii_16, ps3_g_16, name_16, Rule_1_16). ReGPU knows them by a hash of one button's guest data (the languages' own pictures differ elsewhere) and, while bakugan.exe asks for other icons,
// uploads them decoded with our own buttons in their places. The MK9_BUTTON_ICONS environment variable (nobk_setup.cpp, from the "Button icons" setting):
//   "ps"                        PlayStation buttons (bakugan_button_icons.inc, drawn by tools/py/make_button_icons.py and make_button_icons2.py)
//   "kb:a=J;b=K;x=U;...;"       keycaps with the player's keys (the SDK's keybind names), drawn here with GDI
//   anything else               the game's own Xbox buttons
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace
{
#include "bakugan_button_icons.inc"

uint64_t Fnv1a(const uint8_t* p, size_t n)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

std::string IconsEnv()
{
    char v[1024] = {};
    const DWORD n = GetEnvironmentVariableA("MK9_BUTTON_ICONS", v, sizeof(v));
    return n && n < sizeof(v) ? std::string(v, n) : std::string();
}
bool IsKeyboard(const std::string& e) { return e.size() >= 3 && e.compare(0, 3, "kb:") == 0; }

// "kb:a=J;b=K;..." -> {"a": "J", ...}
std::map<std::string, std::string> ParseKeys(const std::string& e)
{
    std::map<std::string, std::string> keys;
    size_t p = 3;
    while (p < e.size())
    {
        const size_t end = e.find(';', p), eq = e.find('=', p);
        if (end == std::string::npos || eq == std::string::npos || eq > end)
            break;
        keys[e.substr(p, eq - p)] = e.substr(eq + 1, end - eq - 1);
        p = end + 1;
    }
    return keys;
}

// The SDK's key name as it should read on a small keycap.
std::wstring CapLabel(const std::string& key)
{
    static const std::map<std::string, const wchar_t*> names = {
        { "Return", L"Enter" }, { "Backspace", L"Bksp" }, { "Escape", L"Esc" }, { "Space", L"Space" }, { "Tab", L"Tab" },
        { "Up", L"↑" }, { "Down", L"↓" }, { "Left", L"←" }, { "Right", L"→" },
        { "LShift", L"Shift" }, { "RShift", L"Shift" }, { "LCtrl", L"Ctrl" }, { "RCtrl", L"Ctrl" },
        { "LAlt", L"Alt" }, { "RAlt", L"Alt" },
    };
    if (const auto it = names.find(key); it != names.end())
        return it->second;
    std::wstring w;
    for (char c : key)
        w += wchar_t(uint8_t(c));
    return w.size() > 5 ? w.substr(0, 5) : w;
}

// A keycap with `label` in the glyph's rectangle (RGBA8, straight alpha).
void PaintKeycap(uint8_t* rgba, uint32_t width, uint32_t height, const Glyph& g, const std::wstring& label)
{
    const int w = int(g.x + g.w <= width ? g.w : width - g.x), h = int(g.y + g.h <= height ? g.h : height - g.y);
    if (w < 8 || h < 8)
        return;
    // the text's coverage, from GDI (white on black, greyscale antialiasing)
    std::vector<uint8_t> text(size_t(w) * h, 0);
    if (HDC dc = CreateCompatibleDC(nullptr))
    {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        if (HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0))
        {
            HGDIOBJ oldBmp = SelectObject(dc, bmp);
            memset(bits, 0, size_t(w) * h * 4);
            int px = label.size() <= 1 ? int(h * 0.60f) : label.size() <= 2 ? int(h * 0.46f) : int(h * 0.34f);
            HFONT font = nullptr;
            for (; px >= 7; px--)
            {
                if (font)
                    DeleteObject(font);
                font = CreateFontW(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                    ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
                SelectObject(dc, font);
                SIZE ts{};
                GetTextExtentPoint32W(dc, label.c_str(), int(label.size()), &ts);
                if (ts.cx <= w - 8)
                    break;
            }
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            RECT rc{ 0, -1, w, h - 2 };
            DrawTextW(dc, label.c_str(), int(label.size()), &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            GdiFlush();
            const uint8_t* b = static_cast<const uint8_t*>(bits);
            for (size_t i = 0; i < text.size(); i++)
                text[i] = b[i * 4 + 1];
            SelectObject(dc, oldBmp);
            if (font)
                DeleteObject(font);
            DeleteObject(bmp);
        }
        DeleteDC(dc);
    }
    // the cap: a rounded square, light grey with a dark rim and a darker bottom edge (the key's side)
    const float cx = w * 0.5f, cy = (h - 2) * 0.5f, hx = w * 0.5f - 1.5f, hy = (h - 2) * 0.5f - 1.0f, r = std::min(hx, hy) * 0.38f;
    auto sdf = [&](float x, float y, float dy) {
        const float qx = std::fabs(x - cx) - (hx - r), qy = std::fabs(y - cy - dy) - (hy - r);
        const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
        return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
    };
    for (int y = 0; y < h; y++)
    {
        uint8_t* dst = rgba + (size_t(g.y + y) * width + g.x) * 4;
        for (int x = 0; x < w; x++, dst += 4)
        {
            const float px = x + 0.5f, py = y + 0.5f;
            const float side = std::clamp(0.5f - sdf(px, py, 2.0f), 0.0f, 1.0f);   // the key's side, 2 px lower
            const float d = sdf(px, py, 0.0f);
            const float top = std::clamp(0.5f - d, 0.0f, 1.0f), face = std::clamp(0.5f - (d + 1.6f), 0.0f, 1.0f);
            const float a = std::max(top, side);
            if (a <= 0.0f)
            {
                dst[0] = dst[1] = dst[2] = 40; dst[3] = 0; // transparent: the rim's colour (no fringe when filtered)
                continue;
            }
            const float grad = 1.0f - 0.22f * (py / h);                // lighter at the top
            float cr = 40, cg = 40, cb = 44;                             // rim / side
            if (top > 0.0f)
            {
                const float fr = 244 * grad, fg = 244 * grad, fb = 246 * grad;
                cr = cr + (fr - cr) * face; cg = cg + (fg - cg) * face; cb = cb + (fb - cb) * face;
            }
            const float t = face * text[size_t(y) * w + x] / 255.0f;   // the key's name, dark on the face
            cr += (22 - cr) * t; cg += (22 - cg) * t; cb += (26 - cb) * t;
            dst[0] = uint8_t(cr); dst[1] = uint8_t(cg); dst[2] = uint8_t(cb); dst[3] = uint8_t(a * 255.0f + 0.5f);
        }
    }
}
} // namespace

// True while the atlases need our pixels (PlayStation glyphs or keycaps).
bool Mk9ButtonIconsPS()
{
    const std::string e = IconsEnv();
    return e == "ps" || IsKeyboard(e);
}

// Changes whenever the painted pixels would: mixed into the atlases' content hash, so they are uploaded again
// when the player switches icons or changes a key. 0 = the game's own glyphs.
uint64_t Mk9ButtonIconsKey()
{
    const std::string e = IconsEnv();
    if (e == "ps")
        return 0x5053000000000000ull;
    if (IsKeyboard(e))
        return Fnv1a(reinterpret_cast<const uint8_t*>(e.data()), e.size()) | 1;
    return 0;
}

// The atlas a DXT4_5 texture is (index into kAtlases), or -1. guest: its data in guest memory (tiled).
int Mk9ButtonAtlas(const uint8_t* guest, uint32_t width, uint32_t height, uint32_t format)
{
    if (!guest)
        return -1;
    for (int i = 0; i < int(sizeof(kAtlases) / sizeof(kAtlases[0])); i++)
    {
        const Atlas& a = kAtlases[i];
        if (a.width != width || a.height != height || a.format != format)
            continue;
        const uint32_t lb = format == 6 ? 2 : 4, aw = ((format == 6 ? width : width / 4) + 31) & ~31u;
        uint64_t h = 0xCBF29CE484222325ull;
        for (uint32_t y = a.y0; y < a.y1; y++)
            for (uint32_t x = a.x0; x < a.x1; x++)
            {
                const uint32_t macro = ((x >> 5) + (y >> 5) * (aw >> 5)) << (lb + 7), micro = ((x & 7) + ((y & 6) << 2)) << lb; // XGAddress2DTiledOffset
                const uint32_t o = macro + ((micro & ~15u) << 1) + (micro & 15) + ((y & 8) << (3 + lb)) + ((y & 1) << 4);
                const uint8_t* p = guest + ((o & ~511u) << 3) + ((o & 448) << 2) + (o & 63) + ((y & 16) << 7) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6);
                for (uint32_t k = 0; k < 1u << lb; k++)
                    h = (h ^ p[k]) * 0x100000001B3ull;
            }
        if (h == a.fnv)
            return i;
    }
    return -1;
}

// Paints the PlayStation glyphs or the keycaps over the decoded atlas (RGBA8, width texels a row).
void Mk9PaintButtons(int atlas, uint8_t* rgba, uint32_t width)
{
    if (atlas < 0 || atlas >= int(sizeof(kAtlases) / sizeof(kAtlases[0])))
        return;
    const Atlas& a = kAtlases[atlas];
    if (width != a.width)
        return;
    const std::string env = IconsEnv();
    if (IsKeyboard(env))
    {
        const auto keys = ParseKeys(env);
        for (uint32_t g = a.first; g < uint32_t(a.first) + a.count; g++)
            if (const auto it = keys.find(kGlyphs[g].key); it != keys.end() && !it->second.empty())
                PaintKeycap(rgba, a.width, a.height, kGlyphs[g], CapLabel(it->second));
        return;
    }
    for (uint32_t g = a.first; g < uint32_t(a.first) + a.count; g++)
    {
        const Glyph& gl = kGlyphs[g];
        const uint8_t* src = kGlyphPixels + gl.offset;
        for (uint32_t y = 0; y < gl.h && gl.y + y < a.height; y++)
        {
            const uint32_t w = gl.x + gl.w <= a.width ? gl.w : a.width - gl.x;
            uint8_t* dst = rgba + (size_t(gl.y + y) * width + gl.x) * 4;
            const uint8_t* s = src + size_t(y) * gl.w * 4;
            for (uint32_t x = 0; x < w; x++, dst += 4, s += 4)
            {
                // Transparent texels take the outline's colour (no dark or bright fringe when filtered).
                if (s[3] == 0)
                {
                    dst[0] = dst[1] = dst[2] = 20; dst[3] = 0;
                }
                else
                    memcpy(dst, s, 4);
            }
        }
    }
}

// For our own screens in bakugan.exe (src/menu/online_screen.cpp): the font's buttons as the game shows them now.
extern "C" __declspec(dllexport) uint64_t nobk_regpu_buttons_key() { return Mk9ButtonIconsKey(); }
extern "C" __declspec(dllexport) void nobk_regpu_paint_buttons(uint8_t* rgba, uint32_t width)
{
    if (Mk9ButtonIconsPS())
        Mk9PaintButtons(0, rgba, width);
}
