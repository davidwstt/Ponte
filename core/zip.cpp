// Lê o índice de um zip (e zip64) que está no PC, sem baixar o resto.
#include "zip.h"
#include "i18n.h"
#include <algorithm>
static uint16_t u16(const uint8_t* p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t* p) { return u16(p) | (uint32_t)u16(p + 2) << 16; }
static uint64_t u64(const uint8_t* p) { return u32(p) | (uint64_t)u32(p + 4) << 32; }

static bool isUtf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        uint8_t c = s[i]; int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (n < 0 || i + n >= s.size() + (n == 0)) return false;
        for (int k = 1; k <= n; k++) if (((uint8_t)s[i + k] >> 6) != 2) return false;
        i += n + 1;
    }
    return true;
}
static std::string cp437(const std::string& s) {
    static const uint16_t t[128] = {
        0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xA2,0xA3,0xA5,0x20A7,0x192,
        0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0x2310,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
        0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
        0x3B1,0xDF,0x393,0x3C0,0x3A3,0x3C3,0xB5,0x3C4,0x3A6,0x398,0x3A9,0x3B4,0x221E,0x3C6,0x3B5,0x2229,0x2261,0xB1,0x2265,0x2264,0x2320,0x2321,0xF7,0x2248,0xB0,0x2219,0xB7,0x221A,0x207F,0xB2,0x25A0,0xA0};
    std::string o;
    for (uint8_t c : s) {
        uint16_t u = c < 128 ? c : t[c - 128];
        if (u < 0x80) o += (char)u;
        else if (u < 0x800) { o += (char)(0xC0 | u >> 6); o += (char)(0x80 | (u & 63)); }
        else { o += (char)(0xE0 | u >> 12); o += (char)(0x80 | ((u >> 6) & 63)); o += (char)(0x80 | (u & 63)); }
    }
    return o;
}

std::vector<ZipEntry> zipList(uint64_t size, const ReadAt& rd) {
    const Fatal bad(T("este zip está estragado ou incompleto no PC"));
    if (size < 22) throw bad;
    uint64_t tl = std::min<uint64_t>(size, 65536 + 22 + 20);
    auto t = rd(size - tl, tl);
    int64_t i = (int64_t)tl - 22;
    while (i >= 0 && !(u32(&t[i]) == 0x06054b50 && i + 22 + u16(&t[i + 20]) <= (int64_t)tl)) i--;
    if (i < 0) throw bad;
    const uint8_t* e = &t[i];
    uint64_t count = u16(e + 10), cdSize = u32(e + 12), cdOff = u32(e + 16);
    if (u16(e + 4) && u16(e + 4) != 0xFFFF) throw Fatal(T("zip dividido em partes não é aceito"));
    if (i >= 20 && u32(&t[i - 20]) == 0x07064b50) {
        uint64_t p = u64(&t[i - 12]);
        if (size < 56 || p > size - 56) throw bad;
        auto z = rd(p, 56);
        if (u32(z.data()) != 0x06064b50) throw bad;
        count = u64(&z[32]); cdSize = u64(&z[40]); cdOff = u64(&z[48]);
    }
    if (cdOff > size || cdSize > size - cdOff) throw bad;
    if (cdSize > (96u << 20)) throw Fatal(T("zip com arquivos demais"));
    auto d = cdSize ? rd(cdOff, cdSize) : std::vector<uint8_t>();
    std::vector<ZipEntry> out;
    for (size_t p = 0; p < d.size() && out.size() < count;) {
        if (p + 46 > d.size() || u32(&d[p]) != 0x02014b50) throw bad;
        const uint8_t* h = &d[p];
        uint16_t flag = u16(h + 8), nl = u16(h + 28), xl = u16(h + 30), cl = u16(h + 32);
        if (p + 46 + nl + xl + cl > d.size()) throw bad;
        ZipEntry z; z.method = u16(h + 10); z.crc = u32(h + 16); z.csize = u32(h + 20); z.usize = u32(h + 24); z.off = u32(h + 42);
        z.name.assign((const char*)h + 46, nl);
        if (!(flag & 0x800) && !isUtf8(z.name)) z.name = cp437(z.name);
        for (auto& c : z.name) if (c == '\\') c = '/';
        const uint8_t *x = h + 46 + nl, *xe = x + xl;
        while (x + 4 <= xe) {
            uint16_t id = u16(x), l = u16(x + 2); const uint8_t *q = x + 4, *qe = q + l; if (qe > xe) break;
            if (id == 1) {
                if (z.usize == 0xFFFFFFFF) { if (q + 8 > qe) throw bad; z.usize = u64(q); q += 8; }
                if (z.csize == 0xFFFFFFFF) { if (q + 8 > qe) throw bad; z.csize = u64(q); q += 8; }
                if (z.off == 0xFFFFFFFF) { if (q + 8 > qe) throw bad; z.off = u64(q); q += 8; }
            }
            x = qe;
        }
        z.dir = endsWith(z.name, "/");
        if (!z.dir) {
            if (flag & 1) throw Fatal(T("este zip tem senha"));
            if (z.method != 0 && z.method != 8) throw Fatal(tr("este zip usa uma compactação que não conheço (%d). Refaça como zip normal", z.method));
            if (z.method == 0 && z.csize != z.usize) throw bad;
            if (z.off > cdOff || z.csize > cdOff - z.off) throw bad;
        }
        out.push_back(z);
        p += 46 + nl + xl + cl;
    }
    if (out.size() != count) throw bad;
    std::stable_sort(out.begin(), out.end(), [](const ZipEntry& a, const ZipEntry& b) { return a.off < b.off; });
    return out;
}
