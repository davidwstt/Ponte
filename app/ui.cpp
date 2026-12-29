#include "ui.h"
#include "../core/i18n.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
static const Color BG{24, 26, 32}, CARD{38, 42, 52}, SEL{0, 120, 215}, TXT{240, 243, 248}, DIM{165, 173, 188}, OKC{70, 200, 120}, WARN{255, 190, 70}, BAD{255, 105, 100};
static const char* CFG = "/switch/ponte/config.txt";
static const int Rows = 9;

App::App() {
    std::string e; auto i = plat::stat(CFG);
    if (i.exists && i.size < 300) if (auto f = plat::open(CFG, 0, false, e)) {
        std::string s((size_t)i.size, 0); plat::read(f, 0, &s[0], s.size()); plat::close(f);
        auto c = s.find(':'); if (c != std::string::npos) { host.addr = s.substr(0, c); host.port = atoi(s.c_str() + c + 1); if (host.port < 1 || host.port > 65535) host.port = 2121; }
        auto l = s.find("\nlang="); if (l != std::string::npos) for (int i = 0; i < L_COUNT; i++) if (s.compare(l + 6, 2, LangCode[i]) == 0) g_lang = i;
        auto u = s.find("\npular="); if (u != std::string::npos) noUpdate = s.substr(u + 7, s.find('\n', u + 7) - u - 7);
        hide = s.find("\nocultar=0") == std::string::npos;
    }
    resetEngine();
    if (!host.addr.empty()) openFolder("/");
}
App::~App() { requestStop(); }
void App::resetEngine() { eng.reset(); eng.reset(new Engine(host)); }
std::string App::mask(std::string s) const {
    if (hide && !host.addr.empty()) for (size_t i; (i = s.find(host.addr)) != std::string::npos;) s.replace(i, host.addr.size(), "*****");
    return s;
}
void App::watch() {
    plat::threadRole(0); std::unique_ptr<Ftp> f; Host at; std::unique_lock<std::mutex> l(w.m);
    while (!w.quit) {
        if (w.path.empty()) { if (f && f->connected()) { l.unlock(); f->drop(); l.lock(); continue; } w.cv.wait_for(l, std::chrono::milliseconds(500)); continue; }
        std::string p = w.path; Host h = w.host; l.unlock();
        bool ok = false, gone = false; std::vector<Remote> v; int64_t t0 = plat::nowMs();
        try {
            if (!f || h.addr != at.addr || h.port != at.port) { f.reset(new Ftp(h, w.sh)); at = h; }
            if (!f->connected()) f->connect();
            v = f->list(p); ok = true;
        } catch (Refused&) { gone = true; f->drop(); } catch (std::exception&) { f->drop(); } catch (Cancelled&) { f->drop(); }   // sem rede: tenta de novo depois
        int64_t pause = std::max<int64_t>(2500, (plat::nowMs() - t0) * 10);   // pasta enorme: olha menos
        l.lock();
        if (ok || gone) { w.seen = p; w.list = std::move(v); w.gone = gone; w.fresh = true; }
        w.cv.wait_for(l, std::chrono::milliseconds(pause), [this] { return w.quit; });
    }
    l.unlock(); if (f) f->drop();
}
// a lista nova chegou: troca sem perder o lugar nem as marcas que ainda valem
void App::folderChanged() {
    std::vector<Remote> v; bool lost = false;
    { std::lock_guard<std::mutex> l(w.m); if (!w.fresh) return; w.fresh = false; if (w.seen != cwd) return; if (w.gone) { if (cwd == "/") return; lost = true; } else v = std::move(w.list); }
    if (lost) { marked.clear(); openFolder("/"); return; }          // a pasta sumiu ou trocaram a pasta no PC
    auto same = [](const Remote& a, const Remote& b) { return a.path == b.path && a.dir == b.dir && a.size == b.size && a.mdtm == b.mdtm; };
    if (v.size() == items.size() && std::equal(v.begin(), v.end(), items.begin(), same)) return;
    std::set<std::string> now; for (auto& r : v) now.insert(r.path);
    bool any = false; for (auto& r : items) { if (now.count(r.path)) any = true; else marked.erase(r.path); }
    if (!any && !items.empty()) marked.clear();                       // nada em comum: é outra pasta do PC
    for (auto& r : v) for (auto& c : chosen) if (c.path == r.path) c = r;
    std::string at = sel < (int)items.size() ? items[sel].path : ""; items = std::move(v);
    int keep = sel; sel = std::max(0, std::min(keep, (int)items.size() - 1)); for (size_t i = 0; i < items.size(); i++) if (items[i].path == at) sel = (int)i;
    msg.clear(); logf("A pasta mudou no PC: lista atualizada.");
}
void App::requestStop() { { std::lock_guard<std::mutex> l(w.m); w.quit = true; } w.sh.cancel = true; w.cv.notify_all(); if (w.th.joinable()) w.th.join(); ush.cancel = true; if (eng) eng->sh.cancel = true; if (th.joinable()) th.join(); if (uth.joinable()) uth.join(); }
void App::lookForUpdate() {
    if (!https || self.empty() || uth.joinable()) return;
    Update::recover(self);
    uth = std::thread([this] {
        try { if (fresh.check([this](const std::string& u, std::string& o, size_t m) { return https(u, o, m, ush); }, self, noUpdate)) { logf("Versão nova no site: %s (esta é a %s).", fresh.version.c_str(), PONTE_VERSION); found = 1; } }
        catch (std::exception& x) { logf("Atualização: %s", x.what()); }
    });
}
void App::saveHost() {
    std::string e, s = host.addr + ":" + std::to_string(host.port) + "\nlang=" + LangCode[g_lang] + "\nocultar=" + (hide ? "1" : "0") + "\n" + (noUpdate.empty() ? "" : "pular=" + noUpdate + "\n"); plat::mkdirs("/switch/ponte");
    if (auto f = plat::open(CFG, (int64_t)s.size(), true, e)) { plat::write(f, 0, s.data(), s.size(), e); plat::flush(f); plat::close(f); }
}
void App::start(const std::string& what, std::function<void()> work, std::function<void()> done) {
    if (th.joinable()) th.join();
    failure.clear(); wait = what; eng->sh.cancel = false; eng->sh.retry = 0; busy = true; after = done;
    th = std::thread([this, work] { try { work(); } catch (Cancelled&) { failure = T("Cancelado."); } catch (std::exception& x) { failure = x.what(); } busy = false; });
}
void App::askAddress() {
    std::string t = host.addr.empty() || hide ? "192.168." : host.addr;
    if (!keyboard || !keyboard(T("1 de 2: ENDEREÇO do PC (aparece no FTP Everything)"), t)) return;
    t.erase(std::remove_if(t.begin(), t.end(), [](unsigned char c) { return isspace(c); }), t.end());
    if (startsWith(lower(t), "ftp://")) t.erase(0, 6);
    while (!t.empty() && t.back() == '/') t.pop_back();
    for (auto& c : t) if (c == ',') c = '.';
    Host h; auto c = t.find(':'); h.addr = t.substr(0, c); 
    std::string p = c != std::string::npos ? t.substr(c + 1) : hide ? "2121" : std::to_string(host.port);
    if (c == std::string::npos && !keyboard(T("2 de 2: PORTA (aparece no FTP Everything, normal é 2121)"), p)) return;
    h.port = atoi(p.c_str());
    if (h.addr.empty() || h.port < 1 || h.port > 65535) { msg = "Endereço ou porta não parece certo. Exemplo: endereço 192.168.0.10 e porta 2121"; return; }
    host = h; saveHost(); resetEngine(); marked.clear(); openFolder("/");
}
void App::openFolder(const std::string& p, const std::string& focus) {
    msg.clear(); auto out = std::make_shared<std::vector<Remote>>();
    connecting = true; start(hide ? std::string("Conectando no PC...") : tr("Conectando no PC %s, porta %d...", host.addr.c_str(), host.port), [this, p, out] { gone = false; try { *out = eng->list(p); } catch (GaveUp&) { gone = true; throw; } }, [this, p, out, focus] {
        connecting = false;
        if (!failure.empty()) { if (screen == Browse && p != "/" && gone) { marked.clear(); openFolder("/"); return; } msg = failure; if (screen != Browse) screen = Address; return; }
        bool first = screen == Address; cwd = p; items = *out; sel = top = 0; screen = Browse;
        for (size_t i = 0; i < items.size(); i++) if (items[i].path == focus) sel = (int)i;
        if (first) { jobs = Engine::pending(); if (!jobs.empty()) { screen = Resume; menu = 0; } }
    });
}
void App::makePlan(std::vector<Remote> v) {
    if (v.empty()) return;
    chosen = v; msg.clear(); auto out = std::make_shared<std::vector<Job>>();
    start("Olhando os arquivos...", [this, v, out] { for (auto& r : v) out->push_back(eng->plan(r)); }, [this, out] {
        if (!failure.empty()) { msg = failure; screen = Browse; return; }
        jobs = *out; toPlan();
    });
}
void App::toPlan() { Engine::checkSpace(jobs, need, have); sel = top = 0; screen = Plan; }
int App::confl() const { int n = 0; for (auto& j : jobs) n += j.conflicts(); return n; }
void App::beginCopy() {
    if (need > have) return;
    if (confl()) { screen = Conflict; menu = 0; return; }
    screen = Copy; copying = true; t0 = lastT = plat::nowMs(); lastB = 0; speed = 0; eng->sh.received = 0; eng->sh.drops = 0; eng->sh.waitNet = 0; eng->sh.waitCard = 0; lastNet = lastCard = 0; netPct = cardPct = 0;
    if (awake) awake(true);
    start("", [this] { eng->run(jobs); }, [this] { copying = false; if (awake) awake(false); marked.clear(); sel = top = 0; screen = Result; resetEngine(); });
}

bool App::update(uint32_t k) {
    {   // o vigia só trabalha com a lista de arquivos aberta e parada
        bool on = screen == Browse && !busy && !after && !credit;
        std::lock_guard<std::mutex> l(w.m); w.path = on ? cwd : ""; w.host = host;
        if (on && !w.th.joinable() && !w.quit) w.th = std::thread([this] { watch(); });
    }
    if ((k & K_EYE) && !credit) { hide = !hide; saveHost(); return true; }
    if ((k & K_LANG) && (credit || (screen == Address && !busy))) { g_lang = (g_lang + 1) % L_COUNT; if (langChanged) langChanged(); saveHost(); return true; }
    if (credit) { if (k & K_A) credit = false; return !(k & K_PLUS); }
    if (after && !busy) { if (th.joinable()) th.join(); auto f = after; after = nullptr; f(); return !leaving; }
    if (copying) {
        int64_t now = plat::nowMs();
        if (now - lastT >= 1000) { uint64_t b = eng->sh.received; double v = (b - lastB) * 1000.0 / (now - lastT); speed = lastB || speed ? speed * .7 + v * .3 : v; lastB = b; int64_t dt = now - lastT, n = eng->sh.waitNet, d = eng->sh.waitCard; netPct = (int)((n - lastNet) * 100 / dt); cardPct = (int)((d - lastCard) * 100 / dt); lastNet = n; lastCard = d; lastT = now; if (signal) wifi = signal(); }
        if (screen == Copy && (k & K_B)) { screen = AskStop; menu = 0; }
        else if (screen == AskStop) { if (k & (K_UP | K_DOWN)) menu ^= 1; if (k & K_B) screen = Copy; else if (k & K_A) { if (menu) eng->sh.cancel = true; screen = Copy; } }
        return true;
    }
    if (busy) { if (k & K_B) { eng->sh.cancel = true; if (screen == AskUpdate) ush.cancel = true; } return true; }
    if (found == 1 && (screen == Address || screen == Browse)) { found = 2; before = screen; screen = AskUpdate; menu = 0; msg.clear(); return true; }   // só com o app parado
    auto move = [&](int n) { if (n <= 0) return; if (k & K_UP) sel = sel ? sel - 1 : n - 1; if (k & K_DOWN) sel = sel + 1 < n ? sel + 1 : 0; if (k & K_L) sel = std::max(0, sel - Rows); if (k & K_R) sel = std::min(n - 1, sel + Rows); };
    switch (screen) {
    case Address:
        if (k & K_PLUS) return false;
        if (k & K_X) askAddress(); else if ((k & K_A) && !host.addr.empty()) openFolder("/"); else if (k & K_A) askAddress();
        break;
    case Browse:
        if (k & K_MINUS) return false;
        if (k & K_LANG) { openFolder(cwd, items.empty() ? "" : items[sel].path); break; }
        if (!k) { folderChanged(); if (busy) break; }
        move((int)items.size());
        if (k & K_X) { askAddress(); break; }
        if (k & K_B) { if (cwd != "/") { auto s = cwd.rfind('/'); openFolder(s ? cwd.substr(0, s) : "/", cwd); } break; }
        if (k & K_PLUS) { std::vector<Remote> v; for (auto& r : chosen) if (marked.count(r.path)) v.push_back(r); makePlan(v); break; }
        if (items.empty()) break;
        if (k & K_Y) { auto& r = items[sel]; if (!marked.erase(r.path)) { marked.insert(r.path); chosen.erase(std::remove_if(chosen.begin(), chosen.end(), [&](const Remote& x) { return x.path == r.path; }), chosen.end()); chosen.push_back(r); } if (sel + 1 < (int)items.size()) sel++; }
        else if (k & K_A) { if (items[sel].dir) openFolder(items[sel].path); else makePlan({items[sel]}); }
        break;
    case Resume:
        if (k & (K_UP | K_DOWN)) menu = (menu + ((k & K_DOWN) ? 1 : 2)) % 3;
        if (k & K_B) screen = Browse;
        else if (k & K_A) {
            if (menu == 1) screen = Browse; else if (menu == 2) { screen = AskForget; menu = 0; }
            else start("Conferindo com o PC...", [this] { for (auto& j : jobs) eng->replan(j); }, [this] {
                if (!failure.empty()) { msg = failure; screen = Browse; return; } toPlan(); });
        }
        break;
    case AskForget:
        if (k & (K_UP | K_DOWN)) menu ^= 1;
        if ((k & K_B) || ((k & K_A) && !menu)) { screen = Resume; menu = 0; }
        else if (k & K_A) { for (auto& j : jobs) Engine::forget(j); jobs.clear(); screen = Browse; }
        break;
    case Plan:
        move((int)jobs.size());
        if (k & K_B) { screen = Browse; sel = top = 0; }
        else if ((k & K_Y) && !jobs[sel].resumed && jobs[sel].options.size() > 1) {
            int s = sel; auto j = std::make_shared<Job>(jobs[s]);
            start("Mudando o destino...", [this, j] { for (size_t n = 0; n < j->options.size(); n++) try { eng->choose(*j, j->option + 1); return; } catch (Fatal& x) { if (n + 1 == j->options.size()) throw; } }, [this, s, j] { if (failure.empty()) jobs[s] = *j; else msg = failure; toPlan(); sel = s; });
        } else if (k & K_A) beginCopy();
        break;
    case Conflict:
        if (k & (K_UP | K_DOWN)) menu = (menu + ((k & K_DOWN) ? 1 : 2)) % 3;
        if ((k & K_B) || ((k & K_A) && menu == 0)) screen = Plan;
        else if (k & K_A) {
            for (auto& j : jobs) for (auto& e : j.e) if ((e.flags & F_CONFLICT) && !(e.flags & (F_DONE | F_REPLACE | F_SKIP))) e.flags |= menu == 1 ? F_SKIP : F_REPLACE;
            toPlan(); beginCopy();
        }
        break;
    case AskUpdate:
        if (k & (K_UP | K_DOWN)) menu ^= 1;
        if ((k & K_B) || ((k & K_A) && menu)) { screen = before; noUpdate = fresh.version; saveHost(); }   // recusou: não pergunta mais desta versão
        else if (k & K_A) { ush.cancel = false; start(tr("Baixando a versão %s...", fresh.version.c_str()), [this] { fresh.install([this](const std::string& u, std::string& o, size_t m) { return https(u, o, m, ush); }, self); }, [this] {
            if (failure.empty()) { logf("Atualizada para a %s.", fresh.version.c_str()); screen = Updated; } else { msg = failure; screen = before; } }); }
        break;
    case Updated: if (k & K_A) { relaunch = true; return false; } break;
    case Result: move((int)jobs.size()); if (k & (K_A | K_B)) { jobs.clear(); openFolder(cwd); } break;
    default: break;
    }
    return !leaving;
}

void App::frame(Canvas& c, const std::string& title, const std::vector<std::pair<std::string, std::string>>& keys) {
    c.clear(BG); c.rect(0, 0, Canvas::W, 78, CARD); c.text(40, 18, 40, TXT, "Ponte"); c.text(180, 27, 28, DIM, T(title), 620);
    if (!host.addr.empty()) { std::string s = hide ? "PC *****" : tr("PC %s   porta %d", host.addr.c_str(), host.port); c.text(1240 - c.measure(24, s), 29, 24, DIM, s); }
    c.rect(0, 656, Canvas::W, 64, CARD); int x = 40, size = 25, gap = 34;
    auto wide = [&] { int t = 0; for (auto& k : keys) t += std::max(36, c.measure(24, k.first) + 20) + 10 + c.measure(size, T(k.second)) + gap; return t - gap; };
    while (wide() > 1200 && size > 15) { if (gap > 16) gap -= 6; else size--; }      // não coube: aperta até caber
    for (auto& k0 : keys) { std::pair<std::string, std::string> k{k0.first, T(k0.second)}; int w = std::max(36, c.measure(24, k.first) + 20); c.rect(x, 670, w, 36, TXT, 18); c.text(x + (w - c.measure(24, k.first)) / 2, 675, 24, BG, k.first); x += w + 10; x += c.text(x, 674 + (25 - size) / 2, size, TXT, k.second) + gap; }
}
static std::string dur(int64_t s) { return s >= 3600 ? fmt("%d h %02d min", (int)(s / 3600), (int)(s / 60 % 60)) : s >= 60 ? fmt("%d min %02d s", (int)(s / 60), (int)(s % 60)) : fmt("%d s", (int)s); }

// crédito do autor, como nos jogos: aparece ao abrir, até apertar A
static void drawCredit(Canvas& c) {
    c.clear({0, 0, 0});
    auto mid = [&](int y, int size, Color col, const std::string& s) { c.text((Canvas::W - c.measure(size, s)) / 2, y, size, col, s); };
    mid(165, 44, {200, 200, 200}, "PONTE"); mid(222, 30, {160, 160, 160}, T("Do PC para o Nintendo Switch"));
    const char* name = "@Davidwstt"; int size = 84, w = c.measure(size, name), lh = 76, lw = 108, x = (Canvas::W - lw - 24 - w) / 2, y = 305;
    c.rect(x, y, lw, lh, {255, 0, 0}, 21);
    for (int j = -18; j <= 18; j++) c.rect(x + lw / 2 - 14, y + lh / 2 + j, (18 - (j < 0 ? -j : j)) * 34 / 18, 1, {255, 255, 255});
    c.text(x + lw + 24, y - 4, size, {255, 255, 255}, name);
    mid(410, 40, {230, 230, 230}, "youtube.com/@Davidwstt"); mid(470, 30, {255, 80, 80}, T("Se inscreva no canal!"));
    mid(120, 24, {110, 110, 110}, PONTE_VERSION); mid(660, 26, {160, 160, 160}, std::string("ZL:  Idioma / Language / 言語 / 语言  -  ") + LangName[g_lang]);
    mid(590, 34, {255, 255, 255}, T("Pressione A para continuar"));
}

void App::draw(Canvas& c) {
    if (credit) { drawCredit(c); return; }
    auto para = [&](int y, int size, Color col, const std::string& s) { for (auto& l : c.wrap(size, mask(T(s)), 1180)) { c.text(50, y, size, col, l); y += size + 8; } return y; };
    auto scroll = [&](int n) { top = std::max(0, std::min(top, n - Rows)); if (sel < top) top = sel; if (sel >= top + Rows) top = sel - Rows + 1; };
    auto choice = [&](int y, const std::vector<std::string>& v) { for (size_t i = 0; i < v.size(); i++) { c.rect(50, y, 1180, 62, (int)i == menu ? SEL : CARD, 10); c.text(74, y + 14, 30, TXT, T(v[i]), 1130); y += 74; } };
    if (busy && !copying) {
        frame(c, "", {{"B", "Cancelar"}}); int y = para(240, 38, TXT, wait);
        if (eng->sh.retry) { y = para(y + 20, 30, WARN, tr("Sem conexão. Tentando de novo (%d)...", (int)eng->sh.retry)); y = para(y, 26, DIM, tr("Motivo: %s", mask(eng->sh.getNet()).c_str())); }
        if (connecting) para(y + 24, 26, DIM, "No PC: abra o FTP Everything e deixe a janela aberta. O PC e o Switch precisam estar na mesma rede.");
        return;
    }
    switch (screen) {
    case Address: {
        frame(c, "Conectar no PC", host.addr.empty() ? std::vector<std::pair<std::string, std::string>>{{"A", "Digitar endereço e porta"}, {"ZL", "Idioma"}, {"+", "Sair"}} : std::vector<std::pair<std::string, std::string>>{{"A", "Conectar"}, {"X", "Mudar endereço e porta"}, {"ZL", "Idioma"}, {"ZR", hide ? "Mostrar" : "Esconder"}, {"+", "Sair"}});
        int y = para(120, 34, TXT, "1. No PC, abra o programa FTP Everything."); y = para(y + 12, 34, TXT, "2. Veja o endereço e a porta em letras grandes na janela dele."); y = para(y + 12, 34, TXT, "3. Aqui, digite o endereço e depois a porta.");
        if (!host.addr.empty()) y = para(y + 40, 34, OKC, hide ? std::string("Endereço guardado: *****") : tr("Guardado: endereço %s, porta %d", host.addr.c_str(), host.port));
        if (!msg.empty()) para(y + 30, 28, BAD, msg);
        break; }
    case Browse: {
        frame(c, cwd == "/" ? "Arquivos do PC" : cwd, {{"A", "Abrir / instalar"}, {"Y", "Marcar"}, {"+", marked.empty() ? "Instalar marcados" : tr("Instalar marcados (%d)", (int)marked.size())}, {"B", "Voltar"}, {"ZL", "Atualizar"}, {"ZR", hide ? "Mostrar PC" : "Esconder PC"}, {"X", "PC"}, {"-", "Sair"}});
        if (!msg.empty()) { c.rect(40, 594, 1200, 56, {70, 34, 38}, 8); c.text(56, 608, 24, BAD, mask(T(msg)), 1170); }
        if (items.empty()) para(260, 32, DIM, "Esta pasta está vazia."); scroll((int)items.size());
        int rows = msg.empty() ? Rows : Rows - 1; if (sel >= top + rows) top = sel - rows + 1;
        for (int i = 0; i < rows && top + i < (int)items.size(); i++) {
            auto& r = items[top + i]; int y = 88 + i * 62; bool s = top + i == sel, m = marked.count(r.path); std::string l = lower(r.name);
            c.rect(40, y, 1200, 56, s ? SEL : CARD, 8);
            c.rect(56, y + 14, 28, 28, m ? OKC : BG, 6);
            c.text(102, y + 13, 28, TXT, r.name, 790);
            std::string kind = r.dir ? "Pasta" : endsWith(l, ".zip") ? "Zip" : endsWith(l, ".nsp") ? "NSP" : endsWith(l, ".nro") ? "App" : "Arquivo";
            c.text(920, y + 15, 24, s ? TXT : DIM, T(kind)); if (!r.dir) { auto h = human((double)r.size); c.text(1222 - c.measure(24, h), y + 15, 24, s ? TXT : DIM, h); }
        }
        break; }
    case Resume: {
        frame(c, "Cópia parada", {{"A", "Escolher"}, {"B", "Voltar"}}); int y = para(105, 34, TXT, "Tem cópia que não terminou:");
        for (size_t i = 0; i < jobs.size() && i < 3; i++) { c.text(70, y + 8, 28, TXT, jobs[i].src.name, 760); c.text(850, y + 8, 28, WARN, jobs[i].note, 380); y += 42; }
        if (jobs.size() > 3) c.text(70, y + 8, 26, DIM, tr("e mais %d", (int)jobs.size() - 3));
        choice(350, {"Continuar de onde parou", "Agora não (fica guardada)", "Desistir e apagar os pedaços"}); break; }
    case AskUpdate: {
        frame(c, "Versão nova", {{"A", "Escolher"}, {"B", "Voltar"}}); int y = para(120, 40, OKC, tr("Saiu o Ponte %s. Você tem o %s.", fresh.version.c_str(), PONTE_VERSION));
        para(y + 14, 28, DIM, "Baixa do site oficial e confere antes de trocar. Suas cópias paradas e o endereço continuam guardados."); choice(330, {"Atualizar agora", "Agora não"}); break; }
    case Updated: frame(c, "Versão nova", {{"A", "Abrir a versão nova"}}); para(200, 44, OKC, tr("Pronto! O Ponte %s está instalado.", fresh.version.c_str())); break;
    case AskForget: frame(c, "Desistir?", {{"A", "Escolher"}, {"B", "Voltar"}}); para(130, 34, TXT, "Isso apaga só o pedaço que ficou pela metade. O que já foi copiado inteiro continua no SD."); choice(330, {"Não, voltar", "Sim, apagar os pedaços"}); break;
    case Plan: {
        bool room = need <= have; bool canDest = !jobs[sel].resumed && jobs[sel].options.size() > 1;
        std::vector<std::pair<std::string, std::string>> k; if (room) k.push_back({"A", jobs[0].resumed ? "Continuar" : "Começar"}); if (canDest) k.push_back({"Y", "Mudar o destino"}); k.push_back({"B", "Voltar"});
        frame(c, "Conferir antes de copiar", k); scroll((int)jobs.size()); int shown = std::min(4, (int)jobs.size()); int t = std::max(0, std::min(sel - 1, (int)jobs.size() - shown));
        for (int i = 0; i < shown; i++) { auto& j = jobs[t + i]; int y = 90 + i * 100; c.rect(40, y, 1200, 92, CARD, 8); if (t + i == sel) c.rect(40, y, 8, 92, SEL, 4);
            c.text(64, y + 10, 30, TXT, j.src.name, 880); auto h = human((double)j.bytesTotal()); c.text(1220 - c.measure(26, h), y + 13, 26, DIM, h);
            c.text(64, y + 50, 26, OKC, tr("Vai para: %s", T(j.dest.label.c_str())), 560); c.text(650, y + 52, 22, j.note.empty() ? DIM : WARN, j.note.empty() ? tr("%d arquivo(s)", (int)j.e.size()) : j.note, 570); }
        bool nspOnly = true; for (auto& j : jobs) if (j.kind != Kind::Nsp) nspOnly = false;
        int y = 505; if (jobs.size() > 4) c.text(1100, y - 6, 24, DIM, tr("%d de %d", sel + 1, (int)jobs.size()));
        y = para(y, 28, room ? TXT : BAD, (nspOnly ? tr("Espaço livre no SD: %s", human((double)have).c_str()) : tr("Precisa de %s. Livre no SD: %s", human((double)need).c_str(), human((double)have).c_str())) + (room ? "" : "\n" + std::string(T("NÃO CABE: libere espaço e tente de novo."))));
        if (confl()) y = para(y, 26, WARN, tr("%d arquivo(s) já existem no SD. Vou perguntar antes de trocar.", confl()));
        if (!msg.empty()) para(y, 24, BAD, msg);
        break; }
    case Conflict: {
        frame(c, "Já existe no SD", {{"A", "Escolher"}, {"B", "Voltar"}}); int y = para(96, 32, TXT, tr("%d arquivo(s) já existem no cartão SD:", confl())); int n = 0;
        for (auto& j : jobs) for (auto& e : j.e) if ((e.flags & F_CONFLICT) && !(e.flags & (F_DONE | F_REPLACE | F_SKIP)) && n < 5) { c.text(70, y + 4, 24, DIM, e.dest, 1140); y += 34; n++; }
        if (confl() > 5) c.text(70, y + 4, 24, DIM, "...");
        choice(410, {"Voltar sem copiar", "Manter os do SD e copiar só o que falta", "Trocar pelos do PC"}); break; }
    case AskStop: frame(c, "Parar?", {{"A", "Escolher"}, {"B", "Voltar"}}); para(130, 34, TXT, "Se parar, o que já foi copiado fica guardado. Depois é só continuar de onde parou."); choice(330, {"Não, continuar copiando", "Sim, parar agora"}); break;
    case Copy: {
        frame(c, tr("Copiando %d de %d", std::max(1, (int)eng->pr.job), std::max(1, (int)eng->pr.jobs)), {{"B", "Parar"}});
        uint64_t d = eng->pr.done, t = eng->pr.total; double p = t ? std::min(1.0, (double)d / t) : 0; std::string ph, f; eng->pr.get(ph, f);
        c.text(50, 110, 34, TXT, eng->pr.job ? jobs[std::min<int>(eng->pr.job, (int)jobs.size()) - 1].src.name : "", 1180);
        c.text(50, 160, 24, DIM, T(ph) + (f.empty() ? "" : ": " + f), 1180);
        c.text(50, 215, 90, TXT, fmt("%d%%", (int)(p * 100))); c.rect(50, 325, 1180, 44, CARD, 22); if (p > 0) c.rect(50, 325, std::max(44, (int)(1180 * p)), 44, eng->sh.retry ? WARN : OKC, 22);
        c.text(50, 390, 30, TXT, tr("%s de %s", human((double)d).c_str(), human((double)t).c_str()));
        if (eng->sh.cancel) para(450, 32, WARN, "Parando e guardando o ponto...");
        else if (eng->sh.retry) { int y = para(450, 34, WARN, tr("A conexão caiu. Tentando de novo (%d)...", (int)eng->sh.retry)); y = para(y, 26, DIM, tr("Motivo: %s", mask(eng->sh.getNet()).c_str())); para(y + 6, 26, DIM, "Não precisa fazer nada: quando a rede voltar, continua do mesmo ponto."); }
        else { c.text(50, 450, 34, TXT, speed > 0 ? tr("Velocidade: %s/s", human(speed).c_str()) : T(std::string("Velocidade: medindo..."))); if (speed > 1024) c.text(560, 450, 34, TXT, tr("Falta: %s", dur((int64_t)((t - std::min(d, t)) / speed)).c_str())); if (speed > 0 && netPct >= 40) { c.text(50, 548, 26, wifi == 0 || wifi == 1 ? WARN : DIM, wifi >= 0 ? tr("Quem segura agora: o Wi-Fi do Switch (sinal %d de 3).", wifi) : T(std::string("Quem segura agora: a rede."))); if (wifi >= 0) c.text(50, 580, 22, DIM, T("Para ir mais rápido: Wi-Fi de 5 GHz perto do roteador, ou cabo de rede na base."), 1180); }
            else if (speed > 0 && cardPct >= 30) c.text(50, 548, 26, DIM, T("Quem segura agora: o cartão SD, gravando."));
            if (eng->sh.drops) c.text(50, 505, 26, DIM, tr("Quedas de conexão já resolvidas: %d", (int)eng->sh.drops)); }
        c.text(50, 610, 24, DIM, T("Não aperte HOME nem coloque o Switch para dormir.")); break; }
    case Result: {
        bool all = true, paused = false; for (auto& j : jobs) { if (j.state != Job::Ok) all = false; if (j.state == Job::Paused) paused = true; }
        frame(c, "Resultado", {{"A", "Voltar para os arquivos"}}); c.text(50, 96, 48, all ? OKC : paused ? WARN : BAD, T(all ? "Tudo pronto!" : paused ? "Parado. Dá para continuar depois." : "Teve problema."));
        int shown = std::min(3, (int)jobs.size()), t = std::max(0, std::min(sel - 1, (int)jobs.size() - shown));
        for (int i = 0; i < shown; i++) { auto& j = jobs[t + i]; int y = 170 + i * 150; bool ok = j.state == Job::Ok; c.rect(40, y, 1200, 140, CARD, 8); c.rect(40, y, 10, 140, ok ? OKC : j.state == Job::Paused ? WARN : BAD, 4);
            c.text(66, y + 10, 30, TXT, j.src.name, 1150);
            std::string s = ok ? tr("Pronto. Foi para: %s. %d gravado(s), %d mantido(s).", T(j.dest.label.c_str()), j.written, j.skipped) + " " + T(j.unverified ? "Só o tamanho foi conferido." : "Conferido com o original.") : j.state == Job::Failed ? tr("Erro: %s", mask(j.error).c_str()) : T(std::string("Parado. O ponto ficou guardado."));
            int yy = y + 52, n = 0; for (auto& l : c.wrap(24, s, 1150)) { if (n++ == 3) break; c.text(66, yy, 24, ok ? DIM : TXT, l); yy += 28; } }
        if (jobs.size() > 3) c.text(1000, 112, 24, DIM, tr("%d de %d", sel + 1, (int)jobs.size()));
        break; }
    }
}
