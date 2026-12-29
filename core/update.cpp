#include "update.h"
#include "i18n.h"
#include "plat.h"
#include <cstdlib>
#include <cstring>
static const char* Site = "https://davidwstt.github.io/Ponte/";
static const size_t MaxNro = 32u << 20;

static std::string sha256(const void* p, size_t n) {
    plat::Sha s; uint8_t h[32]; plat::shaInit(s); plat::shaUpdate(s, p, n); plat::shaFinal(s, h);
    std::string x; for (auto b : h) x += fmt("%02x", b); return x;
}
static bool okVersion(const std::string& v) {
    if (v.empty() || v.size() > 15 || v.front() == '.' || v.back() == '.') return false;
    return v.find_first_not_of("0123456789.") == std::string::npos && v.find("..") == std::string::npos;
}
bool Update::newer(const std::string& a, const std::string& b) {
    const char *x = a.c_str(), *y = b.c_str();
    while (*x || *y) {
        long i = strtol(x, (char**)&x, 10), j = strtol(y, (char**)&y, 10);
        if (i != j) return i > j;
        if (*x == '.') x++; else if (*x) return false;
        if (*y == '.') y++; else if (*y) return false;
    }
    return false;
}
bool Update::parse(const std::string& t, Update& u) {
    std::vector<std::string> l(1);
    for (char c : t) { if (c == '\n') l.emplace_back(); else if (c != '\r') l.back() += c; }
    if (l.size() < 3 || !okVersion(l[0]) || l[1].size() != 64 || l[1].find_first_not_of("0123456789abcdef") != std::string::npos) return false;
    if (l[2].empty() || l[2].size() > 9 || l[2].find_first_not_of("0123456789") != std::string::npos) return false;
    u.version = l[0]; u.sha = l[1]; u.size = strtoull(l[2].c_str(), nullptr, 10);
    return u.size > 0x80 && u.size <= MaxNro;
}
static bool sameFile(const std::string& p, const Update& u) {
    auto i = plat::stat(p); if (!i.exists || i.size != (int64_t)u.size) return false;
    std::string e, d((size_t)i.size, 0); auto f = plat::open(p, 0, false, e); if (!f) return false;
    bool ok = plat::read(f, 0, &d[0], d.size()) == (int64_t)d.size(); plat::close(f);
    return ok && sha256(d.data(), d.size()) == u.sha;
}
bool Update::check(const Get& get, const std::string& self, const std::string& no, const std::string& mine) {
    std::string t; Update u;
    if (!get(std::string(Site) + "versao.txt", t, 4096) || !parse(t, u) || !newer(u.version, mine) || u.version == no) return false;
    if (sameFile(self, u)) return false;
    *this = u; return true;
}
void Update::install(const Get& get, const std::string& self) const {
    std::string d, e;
    if (!get(std::string(Site) + "ponte.nro?v=" + version, d, (size_t)size)) throw Fatal(T("não consegui baixar a versão nova. Tente mais tarde"));
    if (d.size() != size || memcmp(&d[0x10], "NRO0", 4) || sha256(d.data(), d.size()) != sha) throw Fatal(T("a versão nova chegou diferente do original; não troquei nada"));
    const std::string fresh = self + ".novo", old = self + ".velho";
    auto fail = [&](const std::string& why) { plat::remove(fresh); throw Fatal(tr("não consegui gravar %s: %s", self.c_str(), why.c_str())); };
    auto f = plat::open(fresh, (int64_t)d.size(), true, e); if (!f) fail(e);
    bool ok = plat::write(f, 0, d.data(), d.size(), e) && plat::flush(f);
    std::string back(d.size(), 0); ok = ok && plat::read(f, 0, &back[0], back.size()) == (int64_t)back.size() && back == d;   // relê do cartão
    plat::close(f); if (!ok) fail(e);
    plat::remove(old);
    if (!plat::rename(self, old)) fail(plat::hardwareError());
    if (!plat::rename(fresh, self)) { std::string why = plat::hardwareError(); plat::rename(old, self); fail(why); }
    plat::remove(old);
}
void Update::recover(const std::string& self) {
    if (!plat::stat(self).exists) { plat::rename(self + ".velho", self); return; }
    for (auto x : {".velho", ".novo"}) if (plat::stat(self + x).exists) plat::remove(self + x);
}
