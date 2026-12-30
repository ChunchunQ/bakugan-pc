// [midframes] Bakugan draws 30 pictures a second, one fixed step each; ReGPU makes the ones between (regpu::SetPictureRate).
// Its shader constants: c5- the bones (three rows each), c224-227 the thing's place, c200-203 the view (its place in the fourth row),
// c204-207 view x projection, c216-219 and c220-223 something x view x projection. ReGPU blends every one by itself; what the game
// multiplied is multiplied again here from the blended view, so that a turning camera bends nothing.
#include "bakugan_steps.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
namespace
{
using M = float[4][4];
void Get(const uint8_t* p, M m) { for (int i = 0; i < 16; i++) { uint32_t v; memcpy(&v, p + i * 4, 4); v = __builtin_bswap32(v); memcpy(&m[i / 4][i % 4], &v, 4); } }
void Put(uint8_t* p, const M m) { for (int i = 0; i < 16; i++) { uint32_t v; memcpy(&v, &m[i / 4][i % 4], 4); v = __builtin_bswap32(v); memcpy(p + i * 4, &v, 4); } }
void Mul(const M a, const M b, M o) { M r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { double s = 0; for (int k = 0; k < 4; k++) s += double(a[i][k]) * b[k][j]; r[i][j] = float(s); } memcpy(o, r, sizeof(M)); }
bool Invert(const M a, M o)
{
    double m[4][8];
    for (int i = 0; i < 4; i++) for (int j = 0; j < 8; j++) m[i][j] = j < 4 ? a[i][j] : (j - 4 == i);
    for (int c = 0; c < 4; c++)
    {
        int p = c;
        for (int i = c + 1; i < 4; i++) if (std::fabs(m[i][c]) > std::fabs(m[p][c])) p = i;
        if (!(std::fabs(m[p][c]) > 1e-9)) return false;
        for (int j = 0; j < 8; j++) std::swap(m[c][j], m[p][j]);
        const double d = 1 / m[c][c];
        for (int j = 0; j < 8; j++) m[c][j] *= d;
        for (int i = 0; i < 4; i++) if (i != c) { const double f = m[i][c]; for (int j = 0; j < 8; j++) m[i][j] -= f * m[c][j]; }
    }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) o[i][j] = float(m[i][j + 4]);
    return true;
}
void Mix(const M a, const M b, float t, M o) { for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) o[i][j] = a[i][j] + (b[i][j] - a[i][j]) * t; }

// `x` = something x `base`: the something of both pictures, blended, through the blended base.
bool Through(const M x0, const M x1, const M base0, const M base1, const M base, float t, M o)
{
    M i0, i1, s0, s1, s;
    if (!Invert(base0, i0) || !Invert(base1, i1)) return false;
    Mul(x0, i0, s0), Mul(x1, i1, s1);
    Mix(s0, s1, t, s);
    Mul(s, base, o);
    return true;
}
}

bool BakuganBlendConstants(uint64_t, uint64_t, const uint8_t* from, const uint8_t* to, float t, uint8_t* out)
{
    constexpr int kView = 200 * 16, kViewProj = 204 * 16;
    if (!memcmp(from + kView, to + kView, 8 * 16)) return false; // the camera stands still
    static thread_local uint8_t f0[24 * 16], t0[24 * 16], o0[24 * 16];
    static thread_local float at = -1;
    static thread_local bool jumped = false;
    if (at == t && !memcmp(f0, from + kView, sizeof(f0)) && !memcmp(t0, to + kView, sizeof(t0))) { memcpy(out + kViewProj, o0 + 4 * 16, 4 * 16); memcpy(out + 216 * 16, o0 + 16 * 16, 8 * 16); return jumped; }
    M v0, v1, v, p0, p1, p, i0, i1, m;
    Get(from + kView, v0), Get(to + kView, v1), Get(out + kView, v), Get(from + kViewProj, p0), Get(to + kViewProj, p1);
    if (!Invert(v0, i0) || !Invert(v1, i1)) return false;
    Mul(i0, p0, i0), Mul(i1, p1, i1); // the projections
    jumped = memcmp(from + kView, to + kView, 4 * 16) && !memcmp(out + kView, to + kView, 4 * 16);
    if (jumped) memcpy(m, i1, sizeof(m)); // a cut: the new view with its own projection
    else Mix(i0, i1, t, m);
    Mul(v, m, p);
    Put(out + kViewProj, p);
    for (int c : {216 * 16, 220 * 16})
    {
        M x0, x1, x;
        Get(from + c, x0), Get(to + c, x1);
        if (Through(x0, x1, p0, p1, p, t, x)) Put(out + c, x);
    }
    memcpy(f0, from + kView, sizeof(f0)), memcpy(t0, to + kView, sizeof(t0)), memcpy(o0, out + kView, sizeof(o0)), at = t;
    return jumped;
}
