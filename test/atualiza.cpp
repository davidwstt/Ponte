// testa a atualização do próprio app com um "site" de mentira: atualiza.exe <pasta-sd>
#include "../core/update.h"
#include "../core/plat.h"
#include <cstring>
extern std::string g_sd;
static int bad = 0;
static void ck(bool ok, const char* n) { printf("%s %s\n", ok ? "OK   " : "FALHA", n); bad += !ok; }
static std::string rd(const std::string& p) { auto i = plat::stat(p); if (!i.exists) return "(nada)"; std::string e, s((size_t)i.size, 0); auto f = plat::open(p, 0, false, e); plat::read(f, 0, &s[0], s.size()); plat::close(f); return s; }
static void wr(const std::string& p, const std::string& s) { std::string e; auto f = plat::open(p, (int64_t)s.size(), true, e); plat::write(f, 0, s.data(), s.size(), e); plat::close(f); }
static std::string sha(const std::string& d) { plat::Sha s; uint8_t h[32]; plat::shaInit(s); plat::shaUpdate(s, d.data(), d.size()); plat::shaFinal(s, h); std::string x; for (auto b : h) x += fmt("%02x", b); return x; }
int main(int, char** a) {
    g_sd = a[1]; plat::mkdirs("/switch/ponte"); const std::string self = "/switch/ponte/ponte.nro", old = "eu sou a antiga";
    std::string nro(300000, 'x'); memcpy(&nro[0x10], "NRO0", 4); for (size_t i = 100; i < nro.size(); i++) nro[i] = (char)(i * 7 >> 3);
    std::string ver, body = nro; bool net = true;
    Update::Get get = [&](const std::string& u, std::string& o, size_t max) { if (!net) return false; o = u.find("versao.txt") != std::string::npos ? ver : body; return o.size() <= max; };
    auto txt = [&](const std::string& v) { return v + "\r\n" + sha(nro) + "\n" + std::to_string(nro.size()) + "\n"; };
    ck(Update::newer("1.10", "1.9") && Update::newer("2.0", "1.99") && Update::newer("1.4.1", "1.4") && !Update::newer("1.4", "1.4") && !Update::newer("1.3", "1.4") && !Update::newer("1.4.0", "1.4"), "compara versões");
    Update u; ver = txt("99.0"); ck(u.check(get, self) && u.version == "99.0", "acha versão nova");
    { Update x; ver = txt(PONTE_VERSION); ck(!x.check(get, self), "mesma versão: nada"); ver = "<html>404</html>"; ck(!x.check(get, self), "página estranha: nada"); ver = "99.0\nabc\n10\n"; ck(!x.check(get, self), "arquivo de versão ruim: nada"); net = false; ck(!x.check(get, self), "sem internet: nada"); net = true; }
    { Update x; ver = txt("99.0"); wr(self, nro); ck(!x.check(get, self, "", "1.4"), "já tenho o arquivo do site: não oferece, mesmo se a versão estiver errada"); wr(self, old); ck(x.check(get, self, "", "1.4"), "arquivo antigo: oferece"); }
    { Update x; ver = txt("99.0"); ck(!x.check(get, self, "99.0"), "recusou a 99.0: não pergunta de novo"); ver = txt("99.1"); ck(x.check(get, self, "99.0"), "saiu a 99.1: pergunta"); }
    auto fails = [&](const char* n) { bool t = false; wr(self, old); try { u.install(get, self); } catch (Fatal&) { t = true; } ck(t && rd(self) == old && !plat::stat(self + ".novo").exists && !plat::stat(self + ".velho").exists, n); };
    body = nro; body[5000] ^= 1; fails("um byte errado: não troca"); body = nro.substr(0, 1000); fails("baixou pela metade: não troca"); body = nro + "a"; fails("maior que o certo: não troca"); net = false; fails("rede caiu: não troca"); net = true;
    body = nro; wr(self, old); wr(self + ".velho", "lixo"); u.install(get, self); ck(rd(self) == nro && !plat::stat(self + ".velho").exists && !plat::stat(self + ".novo").exists, "troca certa");
    plat::rename(self, self + ".velho"); Update::recover(self); ck(rd(self) == nro, "desligou no meio da troca: volta o antigo");
    wr(self + ".novo", "resto"); Update::recover(self); ck(rd(self) == nro && !plat::stat(self + ".novo").exists, "limpa resto de download");
    printf(bad ? "FALHA\n" : "TODOS PASSARAM\n"); return bad;
}
