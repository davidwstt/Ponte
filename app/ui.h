// As telas do app. Não sabe nada do Switch: recebe botões e desenha num Canvas.
#pragma once
#include "../core/engine.h"
#include "../core/update.h"
#include "gfx.h"
#include <functional>
#include <set>
enum : uint32_t { K_A = 1, K_B = 2, K_X = 4, K_Y = 8, K_PLUS = 16, K_UP = 32, K_DOWN = 64, K_L = 128, K_R = 256, K_MINUS = 512, K_LANG = 1024, K_EYE = 2048 };

class App {
public:
    App(); ~App();
    std::function<bool(const std::string& title, std::string& text)> keyboard;   // teclado do console
    std::function<void()> langChanged;                                           // troca a ordem das fontes
    std::function<void(bool)> awake;                                             // não deixar a tela apagar
    std::function<bool(const std::string&, std::string&, size_t, Shared&)> https;  // baixa do site oficial
    std::function<int()> signal;         // Wi-Fi: 0 a 3; cabo: -1; não sei: -2
    std::string self;                    // onde este app está no SD
    bool relaunch = false;               // atualizou: abrir a versão nova ao sair
    void lookForUpdate();                // olha no site sem travar a tela
    bool update(uint32_t pressed);       // false = sair
    void draw(Canvas& c);
    void requestStop();                  // o console está fechando o app: guarda o ponto e para
    bool working() const { return busy; }
private:
    enum Screen { Address, Browse, Resume, Plan, Conflict, Copy, AskStop, AskForget, Result, AskUpdate, Updated } screen = Address;
    Host host; std::string cwd = "/"; std::vector<Remote> items; std::set<std::string> marked; std::vector<Remote> chosen;
    int sel = 0, top = 0, menu = 0; std::string msg, wait;
    std::vector<Job> jobs; int64_t need = 0, have = 0;
    std::unique_ptr<Engine> eng; std::thread th; std::atomic<bool> busy{false}; std::string failure; std::function<void()> after;
    int64_t t0 = 0, lastT = 0; uint64_t lastB = 0; double speed = 0; int64_t lastNet = 0, lastCard = 0; int netPct = 0, cardPct = 0, wifi = -2; bool copying = false, leaving = false, credit = true, connecting = false;
    Update fresh; std::thread uth; std::atomic<int> found{0}; Shared ush; Screen before = Address;   // found: 1 = achou, 2 = já perguntei
    std::atomic<bool> gone{false}; std::string noUpdate; bool hide = true;                    // esconde endereço e porta (bom para gravar vídeo)
    std::string mask(std::string s) const;
    // vigia: olha a pasta aberta de tempos em tempos e avisa se mudou no PC
    struct Watch { std::thread th; std::mutex m; std::condition_variable cv; bool quit = false, fresh = false, gone = false; std::string path, seen; Host host; std::vector<Remote> list; Shared sh; } w;
    void watch(); void folderChanged();
    void start(const std::string& what, std::function<void()> work, std::function<void()> done);
    void saveHost(); void askAddress(); void openFolder(const std::string& p, const std::string& focus = ""); void makePlan(std::vector<Remote> v);
    void toPlan(); void beginCopy(); int confl() const; void resetEngine();
    void frame(Canvas& c, const std::string& title, const std::vector<std::pair<std::string, std::string>>& keys);
};
