// digita endereço e porta separados e vê se conecta: porta.exe <porta> <pasta-sd> <saida.ppm>
#include "../app/ui.h"
#include <fstream>
#include <iterator>
#include <winsock2.h>
extern std::string g_sd;
int main(int, char** a) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); g_sd = a[2]; Canvas c; std::ifstream ff("C:/Windows/Fonts/segoeui.ttf", std::ios::binary); std::vector<char> font((std::istreambuf_iterator<char>(ff)), {}); c.fonts({font.data()});
    int asks = 0; std::string pre;
    { App app; app.keyboard = [&](const std::string& t, std::string& s) { asks++; if (asks == 2) { pre = s; s = a[1]; } else s = "127.0.0.1"; return true; };
      app.draw(c); { std::ofstream z(std::string(a[3]) + "0.ppm", std::ios::binary); z << "P6 1280 720 255\n"; for (auto p : c.px) z.write((char*)&p, 3); } app.update(K_A);
      app.draw(c); std::ofstream f(a[3], std::ios::binary); f << "P6 1280 720 255\n"; for (auto p : c.px) f.write((char*)&p, 3);
      app.update(K_A); while (app.working()) Sleep(5); app.update(0); app.draw(c); std::ofstream g(std::string(a[3]) + "2.ppm", std::ios::binary); g << "P6 1280 720 255\n"; for (auto p : c.px) g.write((char*)&p, 3); }
    std::string e; auto h = plat::open("/switch/ponte/config.txt", 0, false, e); char b[64] = {}; plat::read(h, 0, b, 60); plat::close(h);
    bool ok = asks == 2 && pre == "2121" && startsWith(b, std::string("127.0.0.1:") + a[1]); printf("%s perguntas=%d sugerida=%s guardado=%s\n", ok ? "OK" : "FALHA", asks, pre.c_str(), b); return !ok;
}
