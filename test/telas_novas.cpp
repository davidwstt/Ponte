// telas da versão nova e do aviso de velocidade nos 5 idiomas: telas_novas.exe <porta> <pasta-sd> <saida>
#define private public
#include "../app/ui.h"
#undef private
#include "../core/i18n.h"
#include <fstream>
#include <iterator>
#include <winsock2.h>
extern std::string g_sd;
static std::vector<char> rd(const char* p) { std::ifstream f(p, std::ios::binary); return std::vector<char>((std::istreambuf_iterator<char>(f)), {}); }
int main(int, char** a) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); g_sd = a[2]; Canvas c; auto s = rd("C:/Windows/Fonts/segoeui.ttf"), j = rd("C:/Windows/Fonts/msgothic.ttc"), z = rd("C:/Windows/Fonts/msyh.ttc");
    std::string e; plat::mkdirs("/switch/ponte"); std::string nro(4000, 'x'); memcpy(&nro[16], "NRO0", 4);
    plat::Sha h; uint8_t o[32]; plat::shaInit(h); plat::shaUpdate(h, nro.data(), nro.size()); plat::shaFinal(h, o); std::string hex; for (auto b : o) hex += fmt("%02x", b);
    for (int l = 0; l < L_COUNT; l++) {
        auto put = [&](const char* p, const std::string& d) { auto f = plat::open(p, (int64_t)d.size(), true, e); plat::write(f, 0, d.data(), d.size(), e); plat::close(f); };
        put("/switch/ponte/config.txt", std::string("127.0.0.1:") + a[1] + "\nlang=" + LangCode[l] + "\n"); put("/switch/ponte/ponte.nro", "velho"); plat::remove("/Downloads/lento.bin");
        App app; if (g_lang == L_ZH) c.fonts({z.data(), s.data()}); else c.fonts({s.data(), j.data(), z.data()}); int n = 0;
        auto shot = [&] { app.draw(c); std::ofstream q(fmt("%s/%d_%d.ppm", a[3], l, n++), std::ios::binary); q << "P6 1280 720 255\n"; for (auto p : c.px) q.write((char*)&p, 3); };
        auto key = [&](uint32_t k) { app.update(k); while (app.working()) Sleep(3); app.update(0); };
        app.signal = [] { return 1; }; app.self = "/switch/ponte/ponte.nro";
        app.https = [&](const std::string& u, std::string& out, size_t, Shared&) { out = u.find("versao") != std::string::npos ? "99.1\n" + hex + "\n4000\n" : nro; return true; };
        app.lookForUpdate(); Sleep(150); key(K_A); key(0); key(0); shot(); key(K_A); shot(); bool out = !app.update(K_A), swapped = plat::stat(app.self).size == 4000;
        { App again; again.self = app.self; again.https = app.https; again.lookForUpdate(); Sleep(150); again.update(K_A); while (again.working()) Sleep(3); again.update(0); again.update(0); printf("%s abriu de novo depois de atualizar: sem aviso\n", again.found == 0 ? "OK" : "FALHA"); }
        put("/switch/ponte/ponte.nro", "velho");
        { App no; no.self = app.self; no.https = app.https; no.lookForUpdate(); Sleep(150); no.update(K_A); for (int i = 0; i < 3; i++) { while (no.working()) Sleep(3); no.update(0); } no.update(K_B); }
        { App no; no.self = app.self; no.https = app.https; no.lookForUpdate(); Sleep(150); printf("%s disse agora não: não pergunta mais\n", no.found == 0 ? "OK" : "FALHA"); }
        printf("%s idioma %d: sai para abrir a nova=%d\n", out && app.relaunch && swapped ? "OK" : "FALHA", l, out);
    }
    { App app; c.fonts({s.data()}); g_lang = 0; app.signal = [] { return 1; }; app.update(K_A); while (app.working()) Sleep(3); app.update(0); app.update(K_A); while (app.working()) Sleep(3); app.update(0); app.update(K_A);
      for (int i = 0; i < 160; i++) { Sleep(20); app.update(0); } app.draw(c); std::ofstream q(std::string(a[3]) + "/copia.ppm", std::ios::binary); q << "P6 1280 720 255\n"; for (auto p : c.px) q.write((char*)&p, 3); app.requestStop(); }
}
