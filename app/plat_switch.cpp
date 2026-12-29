// plat.h no Switch: usa o serviço de arquivos direto (libnx), para poder reservar o espaço
// e criar arquivos de 4 GB ou mais em cartão FAT32.
#include "../core/plat.h"
#include "../core/i18n.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <ctime>
#include <switch.h>
static FsFileSystem* sd() { static FsFileSystem* f = fsdevGetDeviceFileSystem("sdmc"); return f; }
static Result g_last = 0;
static bool ok(Result r) { if (R_FAILED(r)) g_last = r; return R_SUCCEEDED(r); }
static std::string code(Result r) {
    char b[64]; snprintf(b, sizeof b, "%04d-%04d", 2000 + (int)R_MODULE(r), (int)R_DESCRIPTION(r)); std::string s = b;
    if (R_MODULE(r) == 2 && R_DESCRIPTION(r) >= 30 && R_DESCRIPTION(r) < 60) s += " (" + std::string(T("sem espaço no SD")) + ")";
    return s;
}
struct Path { char p[FS_MAX_PATH]; Path(const std::string& s) { memset(p, 0, sizeof p); strncpy(p, s.c_str(), sizeof p - 1); } operator const char*() const { return p; } };
struct plat::File { FsFile f; };
namespace plat {
Info stat(const std::string& p) {
    Info i; FsDirEntryType t; if (R_FAILED(fsFsGetEntryType(sd(), Path(p), &t))) return i;
    i.exists = true; i.dir = t == FsDirEntryType_Dir;
    if (!i.dir) { FsFile f; if (R_SUCCEEDED(fsFsOpenFile(sd(), Path(p), FsOpenMode_Read, &f))) { s64 n = 0; fsFileGetSize(&f, &n); i.size = n; fsFileClose(&f); } }
    return i;
}
bool mkdirs(const std::string& p) {
    if (p.empty() || p == "/") return true;
    auto i = stat(p); if (i.exists) return i.dir;
    for (size_t s = p.find('/', 1);; s = p.find('/', s + 1)) {
        std::string d = p.substr(0, s); auto k = stat(d);
        if (!k.exists) { if (!ok(fsFsCreateDirectory(sd(), Path(d)))) return false; } else if (!k.dir) return false;
        if (s == std::string::npos) return true;
    }
}
std::vector<std::string> list(const std::string& d) {
    std::vector<std::string> v; FsDir h; if (R_FAILED(fsFsOpenDirectory(sd(), Path(d), FsDirOpenMode_ReadFiles, &h))) return v;
    std::vector<FsDirectoryEntry> e(16); s64 n = 0; while (R_SUCCEEDED(fsDirRead(&h, &n, e.size(), e.data())) && n > 0) for (s64 i = 0; i < n; i++) v.push_back(e[i].name);
    fsDirClose(&h); return v;
}
File* open(const std::string& p, int64_t size, bool create, std::string& err) {
    if (create) {
        auto i = stat(p); if (i.exists && !i.dir) fsFsDeleteFile(sd(), Path(p));
        Result r = fsFsCreateFile(sd(), Path(p), size, 0);
        if (R_FAILED(r) && size >= 0xFFFFFFFFll) { fsFsDeleteFile(sd(), Path(p)); r = fsFsCreateFile(sd(), Path(p), size, FsCreateOption_BigFile); }   // FAT32: o Horizon divide sozinho
        if (!ok(r)) { err = code(r); return nullptr; }
    }
    auto f = new File; Result r = fsFsOpenFile(sd(), Path(p), FsOpenMode_Read | FsOpenMode_Write, &f->f);
    if (R_FAILED(r)) r = fsFsOpenFile(sd(), Path(p), FsOpenMode_Read, &f->f);
    if (!ok(r)) { err = code(r); delete f; return nullptr; }
    return f;
}
bool write(File* f, int64_t o, const void* p, size_t n, std::string& err) { Result r = fsFileWrite(&f->f, o, p, n, FsWriteOption_None); if (!ok(r)) { err = code(r); return false; } return true; }
int64_t read(File* f, int64_t o, void* p, size_t n) { u64 got = 0; if (!ok(fsFileRead(&f->f, o, p, n, FsReadOption_None, &got))) return -1; return (int64_t)got; }
bool flush(File* f) { return ok(fsFileFlush(&f->f)); }
void close(File* f) { fsFileClose(&f->f); delete f; }
bool remove(const std::string& p) { auto i = stat(p); return i.exists && !i.dir && ok(fsFsDeleteFile(sd(), Path(p))); }
bool rename(const std::string& a, const std::string& b) { return ok(fsFsRenameFile(sd(), Path(a), Path(b))); }
int64_t freeSpace() { s64 n = 0; fsFsGetFreeSpace(sd(), "/", &n); return n; }
int64_t nowMs() { return (int64_t)(armTicksToNs(armGetSystemTick()) / 1000000); }
void sleepMs(int ms) { svcSleepThread((s64)ms * 1000000); }
void threadRole(int r) { int c = r == 0 ? 1 : 2; svcSetThreadCoreMask(CUR_THREAD_HANDLE, c, 1u << c); }   // rede no núcleo 1, gravação no 2, tela no 0
std::string hardwareError() { return code(g_last); }
size_t shaSize() { return sizeof(Sha256Context); }
static_assert(sizeof(Sha256Context) <= sizeof(Sha));
void shaInit(Sha& s) { sha256ContextCreate((Sha256Context*)s.state); }
void shaUpdate(Sha& s, const void* p, size_t n) { sha256ContextUpdate((Sha256Context*)s.state, p, n); }
void shaFinal(Sha& s, uint8_t o[32]) { sha256ContextGetHash((Sha256Context*)s.state, o); }
}
void logf(const char* f, ...) {
    static std::mutex m; std::lock_guard<std::mutex> l(m);
    static const char *P = "sdmc:/switch/ponte/ponte.log", *O = "sdmc:/switch/ponte/ponte-antigo.log";
    plat::mkdirs("/switch/ponte");
    FILE* h = fopen(P, "a"); if (!h) return;
    if (ftell(h) > (1 << 20)) { fclose(h); ::remove(O); ::rename(P, O); h = fopen(P, "a"); if (!h) return; }
    time_t t = time(nullptr); tm* k = localtime(&t); if (k) fprintf(h, "%04d-%02d-%02d %02d:%02d:%02d  ", k->tm_year + 1900, k->tm_mon + 1, k->tm_mday, k->tm_hour, k->tm_min, k->tm_sec);
    va_list a; va_start(a, f); vfprintf(h, f, a); va_end(a); fputc('\n', h); fclose(h);
}
