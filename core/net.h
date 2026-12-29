// Cliente FTP (só leitura) e o fluxo que se reconecta sozinho.
#pragma once
#include "util.h"
#include <condition_variable>
#include <list>
#include <mutex>
#include <thread>
#include <vector>

struct Remote { std::string name, path, mdtm; bool dir = false; uint64_t size = 0; };

// estado que a tela mostra; também leva o pedido de parar
struct Shared {
    std::atomic<bool> cancel{false};
    std::atomic<int> retry{0};            // 0 = conectado; N = tentativa N de reconectar
    std::atomic<int> drops{0};            // quantas quedas houve
    std::atomic<uint64_t> received{0};    // bytes que chegaram da rede
    std::atomic<int64_t> waitNet{0}, waitCard{0};   // ms esperando a rede / esperando o cartão gravar
    std::atomic<int> lanes{0};            // conexões baixando ao mesmo tempo
    std::mutex m;
    std::string netMsg;
    void setNet(const std::string& s) { std::lock_guard<std::mutex> l(m); netMsg = s; }
    std::string getNet() { std::lock_guard<std::mutex> l(m); return netMsg; }
};

struct Host { std::string addr; int port = 2121; };

class Ftp {
public:
    Ftp(Host h, Shared& s) : host(h), sh(s) {}
    ~Ftp() { drop(); }
    bool connected() const { return ctl >= 0; }
    void connect();
    void drop();                                       // fecha tudo
    std::vector<Remote> list(const std::string& path);
    void check(const std::string& path, uint64_t size, const std::string& mdtm);  // Fatal se mudou no PC
    bool ranges();                                     // este servidor manda só um pedaço (RANG)?
    void retr(const std::string& path, uint64_t off, uint64_t end = 0);   // end = 0: até o fim
    size_t recv(void* p, size_t n);                    // 0 = fim
    void finish();                                     // depois do fim: lê o "226" e mantém a conexão
    bool crc(const std::string& path, uint32_t& out);  // false = este servidor não sabe
    void site(const std::string& arg);
private:
    Host host; Shared& sh;
    intptr_t ctl = -1, data = -1;
    std::string buf;
    intptr_t dial(const std::string& a, int port);
    size_t recvOn(intptr_t s, void* p, size_t n, int timeoutMs);
    void send(const std::string& line);
    std::string reply(int timeoutMs = 20000, bool* rang = nullptr);
    std::string cmd(const std::string& line, int timeoutMs = 20000);
    void pasv();
};

// espera entre tentativas; lança Cancelled se o usuário parar
void backoff(Shared& sh, int attempt);

// repete f até dar certo (rede), ou Fatal se o PC recusar várias vezes
template <class F> auto withRetry(Ftp& ftp, Shared& sh, F f) -> decltype(f()) {
    int refused = 0;
    for (int n = 0;; n++) {
        try {
            if (sh.cancel) throw Cancelled();
            if (!ftp.connected()) ftp.connect();
            struct Ok { Shared& s; bool on; ~Ok() { if (on) s.retry = 0; } } ok{sh, n > 0};
            return f();
        } catch (NetError& e) { ftp.drop(); sh.setNet(e.what()); sh.retry = n + 1; }
        catch (Refused& e) { ftp.drop(); if (++refused >= 4) { sh.retry = 0; throw GaveUp(e.what()); } }
        backoff(sh, n);
    }
}

// Lê um pedaço [pos, end) de um arquivo do PC, baixando adiantado.
// Se o PC sabe mandar pedaços, várias conexões baixam pedaços vizinhos ao mesmo tempo:
// em Wi-Fi com atraso ou perda, uma conexão só não enche a rede.
// Se a rede cair, ela reconecta e continua do mesmo byte; quem lê só percebe uma espera.
class Stream {
public:
    Stream(Host h, Shared& s);
    ~Stream();
    void open(const Remote& r, uint64_t pos, uint64_t end);
    size_t read(void* p, size_t n);                    // 0 = fim do pedaço
    void readAll(void* p, size_t n);
    void skip(uint64_t n);
    uint64_t pos() const { return rpos; }
    uint64_t end() const { return to; }
    const std::string& path() const { return src.path; }
private:
    static constexpr size_t Cap = 32u << 20, Piece = 4u << 20;
    static constexpr int Lanes = 4;
    struct Part { uint64_t at, end; bool taken; };     // pedaço: falta [at, end)
    Shared& sh; Host host;
    std::vector<uint8_t> ring;
    std::mutex m; std::condition_variable cv;
    Remote src; uint64_t rpos = 0, wpos = 0, next = 0, to = 0; unsigned gen = 0;   // wpos: tudo antes dele já chegou; next: primeiro byte sem dono
    std::list<Part> parts;                             // em ordem, do wpos ao next
    int ranged = -1;                                   // -1 = ainda não sei
    bool active = false, quit = false; std::string error; bool gave = false;
    int64_t lastGot = 0, lastDrop = -100000; int dropLane = -1;
    std::vector<std::thread> th;
    void run(int lane);
};
