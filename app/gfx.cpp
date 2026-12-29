#include "gfx.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../terceiros/imstb_truetype.h"
#include <algorithm>
#include <cmath>
static std::vector<stbtt_fontinfo> Fs;
void Canvas::fonts(const std::vector<const void*>& v) {
    cache.clear(); Fs.clear();
    for (auto d : v) { stbtt_fontinfo f; auto b = (const unsigned char*)d; if (d && stbtt_InitFont(&f, b, stbtt_GetFontOffsetForIndex(b, 0))) Fs.push_back(f); }
}
static inline uint32_t mix(uint32_t bg, Color c, int a) {
    if (a >= 255) return c.r | c.g << 8 | c.b << 16 | 0xFF000000u;
    int r = bg & 255, g = bg >> 8 & 255, b = bg >> 16 & 255;
    r += (c.r - r) * a / 255; g += (c.g - g) * a / 255; b += (c.b - b) * a / 255;
    return r | g << 8 | b << 16 | 0xFF000000u;
}
void Canvas::rect(int x, int y, int w, int h, Color c, int rad) {
    rad = std::min({rad, w / 2, h / 2});
    for (int j = std::max(0, y); j < std::min(H, y + h); j++) for (int i = std::max(0, x); i < std::min(W, x + w); i++) {
        int a = c.a;
        if (rad > 0) {
            float dx = std::max({(float)(x + rad) - i - .5f, i + .5f - (x + w - rad), 0.f}), dy = std::max({(float)(y + rad) - j - .5f, j + .5f - (y + h - rad), 0.f});
            float d = std::sqrt(dx * dx + dy * dy) - rad + .5f; if (d >= 1) continue; if (d > 0) a = (int)(a * (1 - d));
        }
        px[j * W + i] = mix(px[j * W + i], c, a);
    }
}
static uint32_t next(const std::string& s, size_t& i) {
    uint8_t c = s[i++]; int n = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : -1;
    if (n <= 0) return n ? '?' : c;
    uint32_t u = c & (0x3F >> n); while (n-- && i < s.size()) u = u << 6 | (s[i++] & 63);
    return u;
}
float Canvas::ascent(int size) { if (Fs.empty()) return 0; auto& F = Fs[0]; int a, d, g; stbtt_GetFontVMetrics(&F, &a, &d, &g); return a * stbtt_ScaleForPixelHeight(&F, (float)size); }
const Canvas::Glyph& Canvas::glyph(int size, uint32_t cp) {
    uint32_t k = (uint32_t)size << 21 | (cp & 0x1FFFFF); auto it = cache.find(k); if (it != cache.end()) return it->second;
    if (cache.size() > 3000) cache.clear();
    Glyph g{}; if (Fs.empty()) return cache.emplace(k, g).first->second;
    size_t n = 0; while (n < Fs.size() && !stbtt_FindGlyphIndex(&Fs[n], cp)) n++;
    auto& F = Fs[n < Fs.size() ? n : 0]; float s = stbtt_ScaleForPixelHeight(&F, (float)size); int adv, lsb; stbtt_GetCodepointHMetrics(&F, cp, &adv, &lsb); g.adv = adv * s;
    auto b = stbtt_GetCodepointBitmap(&F, s, s, cp, &g.w, &g.h, &g.x, &g.y); if (b) { g.a.assign(b, b + g.w * g.h); stbtt_FreeBitmap(b, nullptr); }
    return cache.emplace(k, std::move(g)).first->second;
}
int Canvas::measure(int size, const std::string& s) { float x = 0; for (size_t i = 0; i < s.size();) x += glyph(size, next(s, i)).adv; return (int)std::ceil(x); }
int Canvas::text(int x0, int y0, int size, Color c, const std::string& str, int maxW) {
    std::string s = str;
    if (maxW && measure(size, s) > maxW) {
        int dots = measure(size, "..."); float w = 0; size_t i = 0, cut = 0;
        while (i < s.size()) { w += glyph(size, next(s, i)).adv; if (w + dots > maxW) break; cut = i; }
        s = s.substr(0, cut) + "...";
    }
    float x = (float)x0; int base = y0 + (int)std::lround(ascent(size));
    for (size_t i = 0; i < s.size();) {
        auto& g = glyph(size, next(s, i)); int gx = (int)std::lround(x) + g.x, gy = base + g.y;
        for (int v = 0; v < g.h; v++) for (int u = 0; u < g.w; u++) { int X = gx + u, Y = gy + v; if (X < 0 || Y < 0 || X >= W || Y >= H) continue; int a = g.a[v * g.w + u]; if (a) px[Y * W + X] = mix(px[Y * W + X], c, a * c.a / 255); }
        x += g.adv;
    }
    return (int)std::ceil(x) - x0;
}
std::vector<std::string> Canvas::wrap(int size, const std::string& s, int maxW) {
    std::vector<std::string> out; std::string line, word;
    auto put = [&](bool space) {
        if (!line.empty() && measure(size, line + word) > maxW) { while (!line.empty() && line.back() == ' ') line.pop_back(); out.push_back(line); line.clear(); }
        line += word; word.clear(); if (space && !line.empty()) line += ' ';
    };
    for (size_t i = 0; i < s.size();) {
        size_t a = i; uint32_t u = next(s, i);
        if (u == ' ') put(true);
        else if (u == '\n') { put(false); out.push_back(line); line.clear(); }
        else { word.append(s, a, i - a); if (u >= 0x2E80 || measure(size, word) > maxW - size) put(false); }   // chinês e japonês quebram em qualquer letra
    }
    put(false); if (!line.empty()) out.push_back(line);
    return out;
}
