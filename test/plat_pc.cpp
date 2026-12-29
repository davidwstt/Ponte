// plat.h para o PC: o "cartão SD" é uma pasta comum. Só para os testes.
#include "../core/engine.h"
#include <windows.h>
#include <chrono>
#include <cstdarg>
#include <filesystem>
#include <map>
#include <thread>
namespace fs = std::filesystem;
std::string g_sd; bool g_quiet = false; int64_t g_free = -1;
static fs::path P(const std::string& p) { return fs::u8path(g_sd + p); }
struct plat::File { HANDLE h; };
namespace plat {
Info stat(const std::string& p) { Info i; std::error_code e; auto s = fs::status(P(p), e); i.exists = fs::exists(s); i.dir = fs::is_directory(s); if (i.exists && !i.dir) i.size = (int64_t)fs::file_size(P(p), e); return i; }
bool mkdirs(const std::string& p) { std::error_code e; fs::create_directories(P(p), e); return fs::is_directory(P(p), e); }
std::vector<std::string> list(const std::string& d) { std::vector<std::string> v; std::error_code e; for (auto& x : fs::directory_iterator(P(d), e)) if (x.is_regular_file()) v.push_back(x.path().filename().u8string()); return v; }
File* open(const std::string& p, int64_t size, bool create, std::string& err) {
    if (create && size > g_free && g_free >= 0) { err = "sem espaço"; return nullptr; }
    HANDLE h = CreateFileW(P(p).c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, create ? CREATE_ALWAYS : OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = "erro " + std::to_string(GetLastError()); return nullptr; }
    if (create) { LARGE_INTEGER l; l.QuadPart = size; SetFilePointerEx(h, l, nullptr, FILE_BEGIN); SetEndOfFile(h); }
    return new File{h};
}
bool write(File* f, int64_t o, const void* p, size_t n, std::string& err) { OVERLAPPED v{}; v.Offset = (DWORD)o; v.OffsetHigh = (DWORD)(o >> 32); DWORD w = 0; if (!WriteFile(f->h, p, (DWORD)n, &w, &v) || w != n) { err = "erro"; return false; } return true; }
int64_t read(File* f, int64_t o, void* p, size_t n) { OVERLAPPED v{}; v.Offset = (DWORD)o; v.OffsetHigh = (DWORD)(o >> 32); DWORD r = 0; ReadFile(f->h, p, (DWORD)n, &r, &v); return r; }
bool flush(File*) { return true; }
void close(File* f) { CloseHandle(f->h); delete f; }
bool remove(const std::string& p) { std::error_code e; return fs::is_regular_file(P(p), e) && fs::remove(P(p), e); }
bool rename(const std::string& a, const std::string& b) { if (stat(b).exists) return false; std::error_code e; fs::rename(P(a), P(b), e); return !e; }   // como no Switch: não troca
int64_t freeSpace() { if (g_free >= 0) return g_free; std::error_code e; return (int64_t)fs::space(g_sd, e).available; }
int64_t nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void threadRole(int) {}
std::string hardwareError() { return "erro do PC"; }
// SHA-256 pequeno (FIPS 180-4)
struct S { uint32_t h[8]; uint64_t n; uint8_t b[64]; };
static const uint32_t K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static uint32_t R(uint32_t x, int n) { return x >> n | x << (32 - n); }
static void block(S& s, const uint8_t* p) {
    uint32_t w[64], v[8]; for (int i = 0; i < 16; i++) w[i] = p[i*4] << 24 | p[i*4+1] << 16 | p[i*4+2] << 8 | p[i*4+3];
    for (int i = 16; i < 64; i++) w[i] = w[i-16] + (R(w[i-15],7) ^ R(w[i-15],18) ^ w[i-15] >> 3) + w[i-7] + (R(w[i-2],17) ^ R(w[i-2],19) ^ w[i-2] >> 10);
    for (int i = 0; i < 8; i++) v[i] = s.h[i];
    for (int i = 0; i < 64; i++) { uint32_t a = v[7] + (R(v[4],6) ^ R(v[4],11) ^ R(v[4],25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (R(v[0],2) ^ R(v[0],13) ^ R(v[0],22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2])); for (int k = 7; k; k--) v[k] = v[k-1]; v[4] += a; v[0] = a + b; }
    for (int i = 0; i < 8; i++) s.h[i] += v[i];
}
size_t shaSize() { return sizeof(S); }
void shaInit(Sha& x) { S s{{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19},0,{}}; memcpy(x.state, &s, sizeof s); }
void shaUpdate(Sha& x, const void* p, size_t n) { S& s = *(S*)x.state; auto b = (const uint8_t*)p; while (n) { size_t o = s.n % 64, k = std::min(n, 64 - o); memcpy(s.b + o, b, k); s.n += k; b += k; n -= k; if (s.n % 64 == 0) block(s, s.b); } }
void shaFinal(Sha& x, uint8_t o[32]) { S& s = *(S*)x.state; uint64_t bits = s.n * 8; uint8_t z = 0x80; shaUpdate(x, &z, 1); z = 0; while (s.n % 64 != 56) shaUpdate(x, &z, 1); uint8_t l[8]; for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - i * 8)); shaUpdate(x, l, 8); for (int i = 0; i < 32; i++) o[i] = (uint8_t)(s.h[i/4] >> (24 - i % 4 * 8)); }
}
void logf(const char* f, ...) { if (g_quiet) return; char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); printf("  log: %s\n", b); fflush(stdout); }

// "console" de mentira: conteúdos em /nand, para testar a ordem e a retomada do NSP
struct FakeStore : ContentStore {
    std::string hex(const std::vector<uint8_t>& p) { std::string s; for (auto c : p) s += fmt("%02x", c); return s; }
    void begin() override { plat::mkdirs("/nand/ph"); plat::mkdirs("/nand/reg"); plat::mkdirs("/nand/db"); }
    int64_t freeSpace() override { return plat::freeSpace(); }
    bool has(const std::string& id) override { return plat::stat("/nand/reg/" + id).exists; }
    std::vector<uint8_t> create(const std::string& id, uint64_t size) override { std::vector<uint8_t> v(16); for (int i = 0; i < 16; i++) v[i] = (uint8_t)(rand() ^ id[i]); std::string e; plat::close(plat::open("/nand/ph/" + hex(v), size, true, e)); return v; }
    bool exists(const std::vector<uint8_t>& p) override { return !p.empty() && plat::stat("/nand/ph/" + hex(p)).exists; }
    void write(const std::vector<uint8_t>& ph, uint64_t o, const void* p, size_t n) override { std::string e; auto f = plat::open("/nand/ph/" + hex(ph), 0, false, e); if (!f) throw Fatal("placeholder"); plat::write(f, o, p, n, e); plat::close(f); }
    void flush() override {}
    void registerContent(const std::string& id, const std::vector<uint8_t>& p) override { if (!plat::rename("/nand/ph/" + hex(p), "/nand/reg/" + id)) throw Fatal("register"); }
    void removePlaceholder(const std::vector<uint8_t>& p) override { plat::remove("/nand/ph/" + hex(p)); }
    void removeContent(const std::string& id) override { plat::remove("/nand/reg/" + id); }
    std::vector<uint8_t> readMeta(const std::string& id) override { auto i = plat::stat("/nand/reg/" + id); std::string e; auto f = plat::open("/nand/reg/" + id, 0, false, e); std::vector<uint8_t> v((size_t)i.size); plat::read(f, 0, v.data(), v.size()); plat::close(f); return v; }
    std::string key(const std::vector<uint8_t>& m) { return "/nand/db/" + hex(std::vector<uint8_t>(m.begin(), m.begin() + 12)); }
    bool installed(const std::vector<uint8_t>& m) override { return plat::stat(key(m)).exists; }
    void commit(const std::vector<uint8_t>& m, const std::string&, uint64_t) override { std::string e; plat::close(plat::open(key(m), 0, true, e)); }
};
ContentStore* makeStore() { return new FakeStore; }
