// endereço escondido e lista que se atualiza sozinha: pasta.exe <servidor.exe> <porta> <pasta-temp>
#define private public
#include "../app/ui.h"
#undef private
#include "../core/i18n.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <winsock2.h>
namespace fs = std::filesystem; extern std::string g_sd; static int bad = 0;
static void ck(bool ok, const std::string& n) { printf("%s %s\n", ok ? "OK   " : "FALHA", n.c_str()); bad += !ok; }
static void put(const std::string& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
static std::vector<char> rd(const char* p) { std::ifstream f(p, std::ios::binary); return std::vector<char>((std::istreambuf_iterator<char>(f)), {}); }
int main(int, char** a) {
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd); setvbuf(stdout, nullptr, _IONBF, 0); std::string T0 = a[3], A = T0 + "/a", B = T0 + "/b"; g_sd = T0 + "/sd";
    for (auto d : {A + "/jogos", B, g_sd}) fs::create_directories(d);
    put(A + "/um.zip", "1"); put(A + "/dois.zip", "22"); put(A + "/tres.zip", "333"); put(A + "/jogos/x.nro", "x"); put(B + "/outro.nsp", "o");
    PROCESS_INFORMATION pi{}; auto up = [&](const std::string& root) { STARTUPINFOA si{}; si.cb = sizeof si; std::string c = std::string("\"") + a[1] + "\" \"" + root + "\" " + a[2]; CreateProcessA(nullptr, &c[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi); Sleep(1200); };
    auto down = [&] { TerminateProcess(pi.hProcess, 0); WaitForSingleObject(pi.hProcess, 5000); };
    up(A); plat::mkdirs("/switch/ponte"); std::string e;
    auto cfg = [&](const std::string& d) { auto f = plat::open("/switch/ponte/config.txt", (int64_t)d.size(), true, e); plat::write(f, 0, d.data(), d.size(), e); plat::close(f); };
    std::string base = std::string("127.0.0.1:") + a[2] + "\nlang=pt\n"; cfg(base);
    Canvas c; auto s = rd("C:/Windows/Fonts/segoeui.ttf"), j = rd("C:/Windows/Fonts/msgothic.ttc"), z = rd("C:/Windows/Fonts/msyh.ttc");
    {
        App app; auto spin = [&](int ms, std::function<bool()> ok) { auto t = plat::nowMs(); while (plat::nowMs() - t < ms) { app.update(0); if (!app.busy && !app.after && ok()) return true; Sleep(10); } return false; };
        auto key = [&](uint32_t k) { app.update(k); spin(15000, [] { return true; }); };
        auto has = [&](const std::string& n) { for (auto& r : app.items) if (r.name == n) return true; return false; };
        ck(app.hide, "config antiga: endereço já vem escondido");
        ck(app.mask("não achei o PC \"127.0.0.1\"").find("127.0.0.1") == std::string::npos, "mensagem de erro sem endereço");
        std::string pre; app.keyboard = [&](const std::string&, std::string& t) { pre += t + "|"; return false; }; app.askAddress(); ck(pre == "192.168.|", "teclado não mostra o endereço guardado");
        app.update(K_A); spin(8000, [&] { return app.screen == App::Browse; }); ck(app.items.size() == 4, "lista a pasta");
        for (size_t i = 0; i < app.items.size(); i++) if (app.items[i].name == "tres.zip") app.sel = (int)i;
        app.marked = {"/um.zip", "/tres.zip"}; app.chosen = {}; for (auto& r : app.items) if (app.marked.count(r.path)) app.chosen.push_back(r);
        put(A + "/abc.zip", "novo"); fs::remove(A + "/um.zip"); ck(spin(8000, [&] { return has("abc.zip") && !has("um.zip"); }), "arquivo novo e apagado aparecem sozinhos");
        ck(app.items[app.sel].name == "tres.zip" && app.marked == std::set<std::string>{"/tres.zip"}, "não perde o lugar nem as marcas que valem");
        put(A + "/tres.zip", "maior agora"); ck(spin(8000, [&] { for (auto& r : app.chosen) if (r.name == "tres.zip") return r.size == 11; return false; }), "arquivo que mudou de tamanho");
        put(A + "/botao.zip", "b"); key(K_LANG); ck(has("botao.zip") && g_lang == L_PT, "botão Atualizar");
        app.openFolder("/jogos"); spin(8000, [&] { return app.cwd == "/jogos"; }); ck(has("x.nro"), "entra na pasta");
        down(); up(B); ck(spin(20000, [&] { return app.cwd == "/" && has("outro.nsp"); }) && app.items.size() == 1 && app.marked.empty(), "trocou a pasta no PC: volta para o começo dela");
        down(); up(A); ck(spin(20000, [&] { return has("dois.zip"); }) && !has("outro.nsp"), "trocou de novo, estando no começo");
        down(); app.update(K_LANG); Sleep(1500); app.update(0); app.draw(c); ck(app.busy, "PC fechado: tenta de novo sem travar"); app.update(K_B); spin(15000, [] { return true; }); up(A); app.openFolder("/"); spin(15000, [&] { return has("dois.zip"); });
        for (int l = 0; l < L_COUNT; l++) { g_lang = l; if (l == L_ZH) c.fonts({z.data(), s.data()}); else c.fonts({s.data(), j.data(), z.data()});
            for (int n = 0; n < 4; n++) { app.marked = {"/a", "/b", "/c", "/d", "/e", "/f", "/g", "/h", "/i", "/j", "/k", "/l"}; app.hide = n % 2 == 0; app.screen = n < 2 ? App::Browse : App::Address; app.draw(c); std::ofstream q(T0 + fmt("/%d_%d.ppm", l, n), std::ios::binary); q << "P6 1280 720 255\n"; for (auto p : c.px) q.write((char*)&p, 3); } }
        g_lang = 0; app.screen = App::Browse; app.hide = true; app.update(K_EYE); ck(!app.hide, "olho mostra");
    }
    { App app; ck(!app.hide && app.host.addr == "127.0.0.1", "lembra a escolha do olho"); app.requestStop(); }
    down(); printf(bad ? "HOUVE FALHA\n" : "TODOS PASSARAM\n"); return bad;
}
