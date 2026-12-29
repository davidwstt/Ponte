// Mexe no app de verdade no PC e guarda cada tela em .ppm: telas.exe <porta> <pasta-sd> <saida>
#include "../app/ui.h"
#include <fstream>
#include <iterator>
#include <winsock2.h>
extern std::string g_sd; extern int64_t g_free;
int main(int, char** a) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); g_sd = a[2]; std::string out = a[3];
    std::ifstream ff("C:/Windows/Fonts/segoeui.ttf", std::ios::binary); std::vector<char> font((std::istreambuf_iterator<char>(ff)), {}); Canvas c; c.fonts({font.data()});
    int n = 0; auto app = std::make_unique<App>(); std::string typed = "127.0.0.1:1";
    auto hook = [&] { app->keyboard = [&](const std::string&, std::string& t) { t = typed; return true; }; }; hook(); app->update(K_A);
    auto shot = [&](const char* nm) { app->draw(c); std::ofstream f(out + "/" + fmt("%02d_%s.ppm", ++n, nm), std::ios::binary); f << "P6 1280 720 255\n"; for (auto p : c.px) f.write((char*)&p, 3); };
    auto idle = [&] { while (app->working()) Sleep(5); app->update(0); app->update(0); };
    auto key = [&](uint32_t k) { app->update(k); idle(); };
    shot("inicio"); app->update(K_A); Sleep(1500); shot("sem_conexao"); key(K_B); shot("cancelado");
    typed = "127.0.0.1:" + std::string(a[1]); key(K_X); shot("arquivos");
    // embrulho.zip, com quedas no meio e parada
    auto find = [&](int downs) { for (int i = 0; i < downs; i++) app->update(K_DOWN); };
    int row = atoi(a[4]), row2 = atoi(a[5]); find(row); key(K_A); shot("conferir"); app->update(K_A); while (app->working() && n < 6) { app->update(0); Sleep(60); shot("copiando"); if (n == 6) break; }
    app->update(K_B); shot("parar"); app->update(K_DOWN); app->update(K_A); idle(); shot("parado");
    app.reset(); app = std::make_unique<App>(); hook(); app->update(K_A); idle(); shot("continuar"); key(K_A); shot("conferir_continuar"); app->update(K_A); while (app->working()) { app->update(0); Sleep(20); } idle(); shot("pronto");
    key(K_A); find(row); key(K_A); app->update(K_A); shot("ja_existe"); key(K_B); g_free = 1000; key(K_B); key(K_A); shot("sem_espaco"); g_free = -1; key(K_B);
    find(row2 - row); app->update(K_Y); app->update(K_Y); shot("marcados"); key(K_PLUS); shot("conferir_dois"); app.reset(); return 0;
}
