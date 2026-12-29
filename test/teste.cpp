// teste.exe <porta> <pasta-sd> <item> [opções]   -> 0 pronto, 3 parado, 4 erro, 5 conflito, 6 sem espaço
#include "../core/engine.h"
#include <cstring>
#include <winsock2.h>
extern std::string g_sd; extern int64_t g_free;
int main(int n, char** a) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); srand((unsigned)time(nullptr)); setvbuf(stdout, nullptr, _IONBF, 0);
    Host h{"127.0.0.1", atoi(a[1])}; g_sd = a[2]; std::string item = a[3];
    bool replace = false, skip = false, forget = false; long long kill = -1, pause = -1; int opt = 0;
    for (int i = 4; i < n; i++) { std::string s = a[i]; auto v = [&] { return atoll(a[++i]); };
        if (s == "--trocar") replace = true; else if (s == "--pular") skip = true; else if (s == "--esquecer") forget = true;
        else if (s == "--matar") kill = v(); else if (s == "--parar") pause = v(); else if (s == "--opcao") opt = (int)v();
        else if (s == "--ponto") Engine::checkpointEvery = v(); else if (s == "--livre") g_free = v(); }
    if (forget) { for (auto& j : Engine::pending()) Engine::forget(j); return 0; }
    Engine e(h);
    try {
        auto slash = item.rfind('/'); std::string dir = slash ? item.substr(0, slash) : "/"; Remote r;
        for (auto& x : e.list(dir)) if (x.path == item) r = x;
        if (r.path.empty()) { printf("não achei %s\n", item.c_str()); return 4; }
        std::vector<Job> v; v.push_back(e.plan(r)); Job& j = v[0];
        if (opt) e.choose(j, opt);
        printf("plano: %s [%s] %d itens, %d conflitos, continuando=%d %s\n", j.dest.label.c_str(), j.dest.strip.c_str(), (int)j.e.size(), j.conflicts(), j.resumed, j.note.c_str());
        if (j.conflicts()) { if (!replace && !skip) return 5; for (auto& x : j.e) if ((x.flags & F_CONFLICT) && !(x.flags & F_DONE)) x.flags |= replace ? F_REPLACE : F_SKIP; }
        int64_t need, have; Engine::checkSpace(v, need, have); if (j.kind != Kind::Nsp && need > have) { printf("sem espaço: %lld > %lld\n", (long long)need, (long long)have); return 6; }
        std::atomic<bool> stop{false};
        std::thread t([&] { while (!stop) { long long g = (long long)e.sh.received; if (kill >= 0 && g >= kill) { printf("MORRI em %lld\n", g); TerminateProcess(GetCurrentProcess(), 99); } if (pause >= 0 && g >= pause) e.sh.cancel = true; Sleep(1); } });
        auto t0 = plat::nowMs(); e.run(v); stop = true; t.join();
        printf("estado=%d recebidos=%llu quedas=%d feito=%llu/%llu gravados=%d sem_crc=%d ms=%lld %s\n", j.state, (unsigned long long)e.sh.received, (int)e.sh.drops, (unsigned long long)e.pr.done, (unsigned long long)e.pr.total, j.written, j.unverified, (long long)(plat::nowMs() - t0), j.error.c_str());
        return j.state == Job::Ok ? 0 : j.state == Job::Paused ? 3 : 4;
    } catch (std::exception& x) { printf("ERRO: %s\n", x.what()); return 4; }
}
