#include "util.h"
#include "i18n.h"
#include <cstring>
#ifdef __ARM_FEATURE_CRC32
#include <arm_acle.h>
#else
#include <zlib.h>
#endif

std::string fmt(const char* f, ...) {
    char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b;
}
std::string human(double n) {
    const char* u[] = {"B", "KB", "MB", "GB", "TB"}; int i = 0;
    while (n >= 1000 && i < 4) { n /= 1024; i++; }
    std::string s = fmt(i == 0 || n >= 100 ? "%.0f %s" : i >= 3 ? "%.2f %s" : "%.1f %s", n, u[i]);
    if (g_lang == L_PT || g_lang == L_ES) for (auto& c : s) if (c == '.') c = ',';
    return s;
}
std::string baseName(const std::string& p) { auto i = p.rfind('/'); return i == std::string::npos ? p : p.substr(i + 1); }
std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
bool endsWith(const std::string& s, const std::string& e) { return s.size() >= e.size() && !s.compare(s.size() - e.size(), e.size(), e); }
bool startsWith(const std::string& s, const std::string& e) { return !s.compare(0, e.size(), e); }

uint32_t crcUpdate(uint32_t crc, const void* p, size_t n) {
#ifdef __ARM_FEATURE_CRC32
    auto b = (const uint8_t*)p; uint32_t c = ~crc;
    while (n >= 8) { uint64_t v; memcpy(&v, b, 8); c = __crc32d(c, v); b += 8; n -= 8; }
    while (n--) c = __crc32b(c, *b++);
    return ~c;
#else
    return (uint32_t)crc32(crc, (const Bytef*)p, (uInt)n);
#endif
}
