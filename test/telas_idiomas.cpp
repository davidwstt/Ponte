// telas em cada idioma: telas_idiomas.exe <porta> <pasta-sd> <saida>
#include "../app/ui.h"
#include "../core/i18n.h"
#include <fstream>
#include <iterator>
#include <winsock2.h>
extern std::string g_sd;
static std::vector<char> rd(const char* p) { std::ifstream f(p, std::ios::binary); return std::vector<char>((std::istreambuf_iterator<char>(f)), {}); }
int main(int, char** a) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); g_sd = a[2]; Canvas c; auto s = rd("C:/Windows/Fonts/segoeui.ttf"), j = rd("C:/Windows/Fonts/msgothic.ttc"), z = rd("C:/Windows/Fonts/msyh.ttc");
    auto fonts = [&] { if (g_lang == L_ZH) c.fonts({z.data(), s.data()}); else c.fonts({s.data(), j.size() ? j.data() : z.data(), z.data()}); };
    std::string e; plat::mkdirs("/switch/ponte");
    for (int l = 0; l < L_COUNT; l++) {
        g_lang = l; int n = 0; std::string cfg = std::string("127.0.0.1:") + a[1] + "\nlang=" + LangCode[l] + "\n"; auto f = plat::open("/switch/ponte/config.txt", (int64_t)cfg.size(), true, e); plat::write(f, 0, cfg.data(), cfg.size(), e); plat::close(f);
        App app; fonts(); app.langChanged = fonts;
        auto shot = [&] { app.draw(c); std::ofstream o(fmt("%s/%d_%d.ppm", a[3], l, n++), std::ios::binary); o << "P6 1280 720 255\n"; for (auto p : c.px) o.write((char*)&p, 3); };
        auto key = [&](uint32_t k) { app.update(k); while (app.working()) Sleep(3); app.update(0); };
        shot(); key(K_A); key(0); shot(); key(K_A); shot(); key(K_A); shot(); 
        if (l == 0) { key(K_DOWN); key(0); }
    }
}
