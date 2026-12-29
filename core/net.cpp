#include "net.h"
#include "plat.h"
#include "i18n.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define poll WSAPoll
#define CLOSE closesocket
static int lastErr() { return WSAGetLastError(); }
static bool wouldBlock(int e) { return e == WSAEWOULDBLOCK; }
static void nonBlock(intptr_t s) { u_long y = 1; ioctlsocket(s, FIONBIO, &y); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#define CLOSE ::close
static int lastErr() { return errno; }
static bool wouldBlock(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINPROGRESS; }
static void nonBlock(intptr_t s) { fcntl((int)s, F_SETFL, fcntl((int)s, F_GETFL, 0) | O_NONBLOCK); }
#endif

static bool waitFor(intptr_t s, short ev, int timeoutMs, Shared& sh) {
    int64_t t0 = plat::nowMs();
    while (true) {
        if (sh.cancel) throw Cancelled();
        pollfd p{}; p.fd = (decltype(p.fd))s; p.events = ev;
        int r = poll(&p, 1, 200);
        if (r > 0) return true;
        if (r < 0) throw NetError(tr("erro de rede %d", lastErr()));
        if (plat::nowMs() - t0 >= timeoutMs) return false;
    }
}

intptr_t Ftp::dial(const std::string& a, int port) {
    sockaddr_in sa{}; sa.sin_family = AF_INET; sa.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, a.c_str(), &sa.sin_addr) != 1) {
        addrinfo hints{}, *res = nullptr; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(a.c_str(), nullptr, &hints, &res) || !res) throw NetError(tr("não achei o PC \"%s\"", a.c_str()));
        sa.sin_addr = ((sockaddr_in*)res->ai_addr)->sin_addr; freeaddrinfo(res);
    }
    intptr_t s = (intptr_t)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0) throw NetError(T("o Switch está sem rede"));
    int one = 1;
    setsockopt((int)s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
    setsockopt((int)s, SOL_SOCKET, SO_KEEPALIVE, (const char*)&one, sizeof one);
    nonBlock(s);
    try {
        if (::connect((int)s, (sockaddr*)&sa, sizeof sa) != 0) {
            if (!wouldBlock(lastErr())) throw NetError(T("o PC não respondeu"));
            if (!waitFor(s, POLLOUT, 8000, sh)) throw NetError(T("o PC não respondeu"));
            int e = 0; socklen_t l = sizeof e;
            getsockopt((int)s, SOL_SOCKET, SO_ERROR, (char*)&e, &l);
            if (e) throw NetError(T("o PC não respondeu"));
        }
    } catch (...) { CLOSE((int)s); throw; }
    return s;
}

size_t Ftp::recvOn(intptr_t s, void* p, size_t n, int timeoutMs) {
    if (s < 0) throw NetError(T("sem conexão"));
    while (true) {
        if (sh.cancel) throw Cancelled();
        auto r = ::recv((int)s, (char*)p, (int)std::min<size_t>(n, 1u << 20), 0);
        if (r >= 0) return (size_t)r;
        if (!wouldBlock(lastErr())) throw NetError(T("a conexão caiu"));
        if (!waitFor(s, POLLIN, timeoutMs, sh)) throw NetError(T("o PC parou de responder"));
    }
}

void Ftp::send(const std::string& line) {
    for (char c : line) if (c == '\r' || c == '\n') throw Fatal(T("nome de arquivo inválido"));
    std::string s = line + "\r\n"; size_t o = 0;
    while (o < s.size()) {
        if (ctl < 0) throw NetError(T("sem conexão"));
#ifdef MSG_NOSIGNAL
        auto r = ::send((int)ctl, s.data() + o, (int)(s.size() - o), MSG_NOSIGNAL);
#else
        auto r = ::send((int)ctl, s.data() + o, (int)(s.size() - o), 0);
#endif
        if (r > 0) { o += r; continue; }
        if (r < 0 && !wouldBlock(lastErr())) throw NetError(T("a conexão caiu"));
        if (!waitFor(ctl, POLLOUT, 10000, sh)) throw NetError(T("o PC parou de responder"));
    }
}

std::string Ftp::reply(int timeoutMs, bool* rang) {
    std::string code;
    while (true) {
        size_t e;
        while ((e = buf.find('\n')) == std::string::npos) {
            char t[2048]; size_t n = recvOn(ctl, t, sizeof t, timeoutMs);
            if (!n) throw NetError(T("o PC fechou a conexão"));
            buf.append(t, n);
            if (buf.size() > 65536) throw NetError(T("resposta estranha do PC"));
        }
        std::string l = buf.substr(0, e); buf.erase(0, e + 1);
        while (!l.empty() && l.back() == '\r') l.pop_back();
        if (rang && startsWith(l, " RANG STREAM")) *rang = true;
        if (code.empty() && l.size() > 3 && l[3] == '-') { code = l.substr(0, 3); continue; }
        if (!code.empty() && !(startsWith(l, code) && l.size() > 3 && l[3] == ' ')) continue;
        if (l.size() < 3) throw NetError(T("resposta estranha do PC"));
        return l;
    }
}

std::string Ftp::cmd(const std::string& line, int t) { send(line); return reply(t); }

void Ftp::connect() {
    drop();
    ctl = dial(host.addr, host.port);
    if (reply(10000)[0] != '2') throw NetError(T("o PC recusou a conexão"));
    std::string r = cmd("USER ponte");
    if (r[0] == '3') r = cmd("PASS ponte");
    if (r[0] != '2') throw Fatal(T("o PC pediu usuário e senha"));
    cmd("TYPE I");
}

void Ftp::drop() {
    if (data >= 0) CLOSE((int)data);
    if (ctl >= 0) CLOSE((int)ctl);
    ctl = data = -1; buf.clear();
}

void Ftp::pasv() {
    std::string r = cmd("PASV"); int v[6]; auto i = r.find('(');
    if (r[0] != '2' || i == std::string::npos || sscanf(r.c_str() + i, "(%d,%d,%d,%d,%d,%d", v, v + 1, v + 2, v + 3, v + 4, v + 5) != 6)
        throw NetError(T("o PC não abriu a conexão de dados"));
    data = dial(host.addr, v[4] * 256 + v[5]);         // sempre o mesmo PC, nunca outro endereço
}

std::vector<Remote> Ftp::list(const std::string& path) {
    pasv();
    std::string r = cmd("MLSD " + path);
    if (r[0] != '1') throw Refused(tr("a pasta \"%s\" não existe no PC", path.c_str()));
    std::string t; char b[16384];
    while (size_t n = recvOn(data, b, sizeof b, 20000)) { t.append(b, n); if (t.size() > (64u << 20)) throw Fatal(T("pasta com arquivos demais")); }
    finish();
    std::vector<Remote> out;
    for (size_t i = 0; i < t.size();) {
        size_t e = t.find('\n', i); if (e == std::string::npos) e = t.size();
        std::string l = t.substr(i, e - i); i = e + 1;
        while (!l.empty() && l.back() == '\r') l.pop_back();
        size_t sp = l.find("; "); if (sp == std::string::npos) continue;
        Remote x; x.name = l.substr(sp + 2);
        if (x.name.empty() || x.name == "." || x.name == ".." || x.name.find('/') != std::string::npos) continue;
        std::string f = l.substr(0, sp + 1); bool known = false;
        for (size_t k = 0; k < f.size();) {
            size_t q = f.find(';', k); if (q == std::string::npos) break;
            std::string kv = f.substr(k, q - k); k = q + 1; auto eq = kv.find('='); if (eq == std::string::npos) continue;
            std::string key = lower(kv.substr(0, eq)), v = kv.substr(eq + 1);
            if (key == "type") { x.dir = lower(v) == "dir"; known = x.dir || lower(v) == "file"; }
            else if (key == "size") x.size = strtoull(v.c_str(), nullptr, 10);
            else if (key == "modify") x.mdtm = v;
        }
        if (!known) continue;
        x.path = (path == "/" ? "" : path) + "/" + x.name;
        out.push_back(x);
    }
    std::sort(out.begin(), out.end(), [](const Remote& a, const Remote& b) { return a.dir != b.dir ? a.dir : lower(a.name) < lower(b.name); });
    return out;
}

void Ftp::check(const std::string& path, uint64_t size, const std::string& mdtm) {
    std::string r = cmd("SIZE " + path);
    if (startsWith(r, "550")) throw Refused(tr("o arquivo \"%s\" não está mais na pasta do PC", baseName(path).c_str()));
    if (r[0] != '2') throw NetError(T("resposta estranha do PC"));
    if (strtoull(r.c_str() + 4, nullptr, 10) != size) throw Fatal(tr("o arquivo \"%s\" mudou no PC", baseName(path).c_str()));
    r = cmd("MDTM " + path);
    if (r[0] == '2' && !mdtm.empty() && r.substr(4) != mdtm) throw Fatal(tr("o arquivo \"%s\" mudou no PC", baseName(path).c_str()));
}

bool Ftp::ranges() {
    send("FEAT"); bool yes = false; std::string l = reply(20000, &yes);
    return yes;
}

void Ftp::retr(const std::string& path, uint64_t off, uint64_t end) {
    pasv();
    if (end) { if (cmd(fmt("RANG %llu %llu", (unsigned long long)off, (unsigned long long)end - 1))[0] != '3') throw NetError(T("resposta estranha do PC")); }
    else if (off) { if (cmd(fmt("REST %llu", (unsigned long long)off))[0] != '3') throw Fatal(T("o programa do PC não sabe continuar de onde parou")); }
    std::string r = cmd("RETR " + path);
    if (r[0] != '1') throw Refused(tr("o PC não conseguiu abrir \"%s\"", baseName(path).c_str()));
}

size_t Ftp::recv(void* p, size_t n) { return recvOn(data, p, n, 20000); }

void Ftp::finish() {
    if (data >= 0) CLOSE((int)data);
    data = -1;
    if (reply()[0] != '2') throw NetError(T("o envio do PC falhou"));
}

bool Ftp::crc(const std::string& path, uint32_t& out) {
    std::string r = cmd("XCRC " + path, 15 * 60 * 1000);   // o PC pode ter que reler o arquivo todo
    if (startsWith(r, "50")) return false;
    if (r[0] != '2') throw Refused(tr("o PC não conseguiu conferir \"%s\"", baseName(path).c_str()));
    out = (uint32_t)strtoul(r.c_str() + 4, nullptr, 16);
    return true;
}

void Ftp::site(const std::string& a) { cmd("SITE " + a); }

void backoff(Shared& sh, int attempt) {
    static const int s[] = {200, 1000, 2000, 3000, 5000};
    int64_t until = plat::nowMs() + s[std::min(attempt, 4)];
    while (plat::nowMs() < until) { if (sh.cancel) throw Cancelled(); plat::sleepMs(50); }
}

// ------------------------------------------------------------------ Stream
Stream::Stream(Host h, Shared& s) : sh(s), host(h), ring(Cap) { for (int i = 0; i < Lanes; i++) th.emplace_back([this, i] { run(i); }); }

Stream::~Stream() {
    { std::lock_guard<std::mutex> l(m); quit = true; active = false; gen++; }
    cv.notify_all(); for (auto& t : th) t.join();
}

void Stream::open(const Remote& r, uint64_t pos, uint64_t end) {
    { std::lock_guard<std::mutex> l(m); src = r; rpos = wpos = next = pos; parts.clear(); to = end; gen++; error.clear(); active = true; }
    cv.notify_all();
}

size_t Stream::read(void* p, size_t n) {
    std::unique_lock<std::mutex> l(m);
    if (rpos >= to) return 0;
    while (wpos == rpos) {
        if (sh.cancel) throw Cancelled();
        if (!error.empty()) { if (gave) throw GaveUp(error); throw Fatal(error); }
        int64_t t0 = plat::nowMs(); cv.wait_for(l, std::chrono::milliseconds(200)); sh.waitNet += plat::nowMs() - t0;
    }
    size_t at = rpos % Cap, k = std::min<size_t>({n, (size_t)(wpos - rpos), Cap - at});
    l.unlock();
    memcpy(p, &ring[at], k);
    l.lock();
    rpos += k;
    l.unlock(); cv.notify_all();
    return k;
}

void Stream::readAll(void* p, size_t n) {
    auto b = (uint8_t*)p;
    while (n) { size_t k = read(b, n); if (!k) throw Fatal(T("o arquivo terminou antes da hora")); b += k; n -= k; }
}

void Stream::skip(uint64_t n) {
    std::vector<uint8_t> t(65536);
    while (n) { size_t k = read(t.data(), (size_t)std::min<uint64_t>(n, t.size())); if (!k) throw Fatal(T("o arquivo terminou antes da hora")); n -= k; }
}

void Stream::run(int lane) {
    plat::threadRole(0);
    Ftp ftp(host, sh);
    unsigned mine = 0; bool open = false, checked = false; int tries = 0, refused = 0;
    std::list<Part>::iterator p; bool have = false;
    std::unique_lock<std::mutex> l(m);
    while (!quit) {
        if (gen != mine) {
            if (open) ftp.drop();                      // largou um envio no meio
            mine = gen; open = checked = have = false; tries = refused = 0;
        }
        auto idle = [&] { cv.wait_for(l, std::chrono::milliseconds(200)); };
        if (!active || !error.empty()) { idle(); continue; }
        if (!have) {
            // pega o próximo pedaço livre. Sem RANG (ou sem saber ainda), a primeira conexão pega tudo.
            if (next >= to || next - rpos >= Cap || (ranged != 1 && lane)) {
                if (next < to && ranged == 1 && wpos - rpos >= Cap - Piece) { int64_t t0 = plat::nowMs(); idle(); if (!lane) sh.waitCard += plat::nowMs() - t0; } else idle();
                continue;
            }
            uint64_t end = ranged == 1 ? std::min<uint64_t>(to, next + Piece) : to;
            p = parts.insert(parts.end(), Part{next, end, true}); next = end; have = true;
        }
        if (p->at - rpos >= Cap) { int64_t t0 = plat::nowMs(); idle(); if (!lane) sh.waitCard += plat::nowMs() - t0; continue; }
        Remote r = src; uint64_t at = p->at, last = p->end; int know = ranged;
        size_t o = at % Cap, room = std::min<size_t>({Cap - (size_t)(at - rpos), Cap - o, (size_t)std::min<uint64_t>(last - at, 1u << 20)});
        l.unlock();
        size_t got = 0; std::string bad; bool refusedBad = false; int wait = -1;
        try {
            if (!ftp.connected()) { ftp.connect(); checked = false; open = false; }
            if (know < 0) {
                know = ftp.ranges(); l.lock(); ranged = know; sh.lanes = know ? Lanes : 1;
                if (gen == mine && know) { p->end = last = std::min(last, at + Piece); next = last; }
                l.unlock(); cv.notify_all(); logf("O PC manda pedaços: %s.", know ? "sim, várias conexões" : "não, uma conexão");
                room = (size_t)std::min<uint64_t>(room, last - at);
            }
            if (!checked) { ftp.check(r.path, r.size, r.mdtm); checked = true; }
            if (!open) { ftp.retr(r.path, at, know ? last : 0); open = true; }
            got = ftp.recv(&ring[o], room);
            if (!got) throw NetError(T("o PC fechou a conexão"));
            if (sh.retry.exchange(0)) logf("Conexão voltou. Continuando %s em %s.", r.name.c_str(), human((double)at).c_str());
            tries = refused = 0;
            sh.received += got;
        } catch (NetError& e) {
            ftp.drop(); open = checked = false; got = 0; wait = tries++;
            l.lock(); int64_t now = plat::nowMs();
            if (!wait && (dropLane == lane || now - lastDrop > 1000)) {   // a mesma queda derruba todas: conta uma vez
                sh.drops++; logf("A conexão caiu (%s) em %s, %s. Tentando de novo.", e.what(), r.name.c_str(), human((double)at).c_str()); }
            if (!wait) { lastDrop = now; dropLane = lane; }
            bool all = ranged != 1 || now - lastGot > 2000;   // as outras conexões ainda recebem? então não assusta
            l.unlock();
            sh.setNet(e.what()); if (all) sh.retry = tries;
        } catch (Refused& e) {
            ftp.drop(); open = checked = false; got = 0;
            if (++refused >= 4) { bad = e.what(); refusedBad = true; } else wait = refused;
        } catch (Fatal& e) { bad = e.what(); got = 0; }
        catch (Cancelled&) { ftp.drop(); open = checked = false; got = 0; wait = 0; }
        if (wait >= 0) try { backoff(sh, wait); } catch (Cancelled&) { plat::sleepMs(50); }
        bool full = got && at + got == last;
        if (full) {
            // pedaço inteiro: se o PC também parou aqui, a conexão pode ser aproveitada
            try {
                char x;
                if ((know == 1 || last == r.size) && ftp.recv(&x, 1) == 0) ftp.finish(); else ftp.drop();
            } catch (...) { ftp.drop(); }
            open = false; if (!ftp.connected()) checked = false;
        }
        l.lock();
        if (gen == mine) {
            if (got) {
                p->at += got; lastGot = plat::nowMs(); if (full) { p->taken = false; have = false; }
                while (!parts.empty() && parts.front().at == parts.front().end && !parts.front().taken) parts.pop_front();
                wpos = parts.empty() ? next : parts.front().at;
            }
            if (!bad.empty()) { error = bad; gave = refusedBad; }
            cv.notify_all();
        }
    }
    l.unlock();
    ftp.drop();
}
