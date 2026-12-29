#include "engine.h"
#include "zip.h"
#include "i18n.h"
#include <algorithm>
#include <cstring>
#include <set>
#include "../terceiros/miniz.h"

struct Mismatch {};                                    // chegou diferente do original
uint64_t Engine::checkpointEvery = 32u << 20;
static const char* StateDir = "/switch/ponte/estado";
static const char* Part = ".ponte";                    // arquivo ainda pela metade

// ------------------------------------------------------------------ contas do Job
static uint64_t weight(const Entry& e) { return e.csize; }
uint64_t Job::bytesTotal() const { uint64_t n = 0; for (auto& x : e) if (!(x.flags & F_SKIP)) n += weight(x); return n; }
uint64_t Job::bytesDone() const {
    uint64_t n = 0;
    for (size_t i = 0; i < e.size(); i++) { if (e[i].flags & F_SKIP) continue; if (e[i].flags & F_DONE) n += weight(e[i]); else if ((int)i == cur) n += cp.in; }
    return n;
}
int Job::conflicts() const { int n = 0; for (auto& x : e) if ((x.flags & F_CONFLICT) && !(x.flags & (F_DONE | F_REPLACE | F_SKIP))) n++; return n; }
std::string Job::stateFile() const {
    std::string k = src.path + "|" + dest.root + "|" + dest.strip;
    return fmt("%s/%08x%08x.job", StateDir, crcUpdate(0, k.data(), k.size()), crcUpdate(0x5a5a5a5a, k.data(), k.size()));
}

// ------------------------------------------------------------------ caminhos no SD
static std::string safe(const std::string& name) {
    std::string out;
    for (size_t i = 0; i <= name.size();) {
        size_t s = name.find('/', i); if (s == std::string::npos) s = name.size();
        std::string p = name.substr(i, s - i); i = s + 1;
        if (p.empty() || p == ".") continue;
        bool bad = p == ".." || p.back() == '.' || p.back() == ' ' || p.size() > 240;
        for (unsigned char c : p) if (c < 32 || strchr(":*?\"<>|\\", c)) bad = true;
        if (bad) throw Fatal(tr("nome de arquivo que o cartão SD não aceita: %s", name.c_str()));
        out += "/" + p;
    }
    return out;
}
static std::string join(const std::string& root, const std::string& rel) {
    std::string d = (root == "/" ? "" : root) + rel;
    if (d.size() > 700) throw Fatal(tr("caminho comprido demais: %s", d.c_str()));
    std::string l = lower(d);
    if (l == "/nintendo" || startsWith(l, "/nintendo/")) throw Fatal(T("não gravo na pasta Nintendo do cartão (é do console)"));
    if (startsWith(l, StateDir)) throw Fatal(tr("caminho reservado: %s", d.c_str()));
    return d;
}

// ------------------------------------------------------------------ olhar o PC
std::vector<Remote> Engine::list(const std::string& p) { return withRetry(ctl, sh, [&] { return ctl.list(p); }); }

std::vector<uint8_t> Engine::range(const Remote& r, uint64_t off, uint64_t len) {
    if (!st) st.reset(new Stream(host, sh));
    st->open(r, off, off + len);
    std::vector<uint8_t> v(len);
    st->readAll(v.data(), len);
    return v;
}

void Engine::readZip(Job& j) {
    auto z = zipList(j.src.size, [&](uint64_t o, uint64_t n) { return range(j.src, o, n); });
    for (auto& x : z) {
        Entry e; e.dest = x.name; e.src = j.src; e.off = x.off; e.csize = x.csize; e.usize = x.usize; e.crc = x.crc; e.method = x.method; e.dir = x.dir; e.hasCrc = true;
        j.e.push_back(e);
    }
}

void Engine::readFolder(Job& j) {
    std::vector<std::string> todo{j.src.path};
    while (!todo.empty()) {
        std::string d = todo.back(); todo.pop_back();
        for (auto& r : list(d)) {
            Entry e; e.dest = r.path.substr(j.src.path.size() + 1); e.src = r; e.dir = r.dir; e.csize = e.usize = r.size;
            j.e.push_back(e);
            if (r.dir) todo.push_back(r.path);
            if (j.e.size() > 200000) throw Fatal(T("pasta com arquivos demais"));
        }
    }
}

void Engine::readNsp(Job& j) {
    auto h = range(j.src, 0, std::min<uint64_t>(16, j.src.size));
    uint32_t n, str; if (h.size() < 16 || memcmp(h.data(), "PFS0", 4)) throw Fatal(T("este NSP está estragado ou incompleto no PC"));
    memcpy(&n, &h[4], 4); memcpy(&str, &h[8], 4);
    uint64_t base = 16 + (uint64_t)n * 24 + str;
    if (n > 4096 || str > (1u << 20) || base > j.src.size) throw Fatal(T("este NSP está estragado ou incompleto no PC"));
    auto t = range(j.src, 16, base - 16);
    for (uint32_t i = 0; i < n; i++) {
        uint64_t off, size; uint32_t so; memcpy(&off, &t[i * 24], 8); memcpy(&size, &t[i * 24 + 8], 8); memcpy(&so, &t[i * 24 + 16], 4);
        if (so >= str || off > j.src.size - base || size > j.src.size - base - off) throw Fatal(T("este NSP está estragado ou incompleto no PC"));
        const char* s = (const char*)&t[n * 24 + so]; std::string name(s, strnlen(s, str - so)), l = lower(name);
        if (endsWith(l, ".tik")) throw Fatal(T("este NSP depende de ticket (rights ID) e esta versão não instala esse tipo"));
        if (endsWith(l, ".ncz")) throw Fatal(T("NSZ/NCZ não é aceito; use o NSP normal"));
        if (!endsWith(l, ".nca")) continue;
        Entry e; e.dest = l; e.src = j.src; e.off = base + off; e.csize = e.usize = size; j.e.push_back(e);
    }
    int metas = 0;
    for (auto& e : j.e) {
        bool m = endsWith(e.dest, ".cnmt.nca"); metas += m;
        std::string id = e.dest.substr(0, 32);
        if (e.dest.size() != (m ? 41u : 36u) || id.find_first_not_of("0123456789abcdef") != std::string::npos) throw Fatal(T("este NSP está estragado ou incompleto no PC"));
    }
    if (metas != 1) throw Fatal(metas ? T("NSP com vários títulos juntos não é aceito") : T("este NSP está estragado ou incompleto no PC"));
    std::stable_sort(j.e.begin(), j.e.end(), [](const Entry& a, const Entry& b) { return endsWith(a.dest, ".cnmt.nca") > endsWith(b.dest, ".cnmt.nca"); });
}

void Engine::enumerate(Job& j) {
    j.e.clear();
    if (j.kind == Kind::Zip) readZip(j);
    else if (j.kind == Kind::Folder) readFolder(j);
    else if (j.kind == Kind::Nsp) readNsp(j);
    else { Entry e; e.dest = j.src.name; e.src = j.src; e.csize = e.usize = j.src.size; j.e.push_back(e); }
    j.hash = 0;
    for (auto& e : j.e) {
        std::string k = fmt("%s|%s|%s|%llu|%llu|%llu|%u", e.dest.c_str(), e.src.path.c_str(), e.src.mdtm.c_str(), (unsigned long long)e.off, (unsigned long long)e.csize, (unsigned long long)e.usize, e.crc);
        j.hash = crcUpdate(j.hash, k.data(), k.size());
    }
}

// lista crua + destino = caminhos finais e conflitos
void Engine::build(Job& j) {
    if (j.kind == Kind::Nsp) return;
    std::vector<Entry> out; std::set<std::string> seen; int outside = 0;
    for (auto& x : j.e) {
        Entry e = x;
        std::string rel = safe(x.dest);
        if (!j.dest.strip.empty()) {
            if (!startsWith(rel + "/", "/" + j.dest.strip)) { if (!e.dir) outside++; continue; }
            rel = rel.size() < j.dest.strip.size() + 1 ? "" : rel.substr(j.dest.strip.size());
        }
        if (rel.empty() || rel == "/") continue;
        e.dest = join(j.dest.root, rel); e.flags = 0;
        if (!seen.insert(lower(e.dest)).second) { if (e.dir) continue; throw Fatal(tr("o mesmo arquivo aparece duas vezes: %s", e.dest.c_str())); }
        auto i = plat::stat(e.dest);
        if (i.exists && i.dir != e.dir) throw Fatal(tr("já existe no SD uma pasta ou arquivo com esse nome, mas de outro tipo: %s", e.dest.c_str()));
        if (i.exists && !e.dir) e.flags |= F_CONFLICT;
        out.push_back(e);
    }
    if (out.empty()) throw Fatal(T("não tem nada para copiar aqui"));
    j.e = std::move(out);
    if (outside) j.note = tr("%d arquivo(s) fora de \"%s\" não vão para o SD (leia-me e afins).", outside, j.dest.strip.c_str());
}

static void options(Job& j) {
    std::string stem = j.src.name; if (j.kind != Kind::Folder) { auto p = stem.rfind('.'); if (p != std::string::npos && p > 0) stem.resize(p); }
    auto add = [&](const std::string& root, const std::string& strip = "") {
        for (auto& o : j.options) if (o.root == root && o.strip == strip) return;
        j.options.push_back({root == "/" ? "Raiz do cartão SD" : root, root, strip});
    };
    if (j.kind == Kind::Nsp) { j.options.push_back({"Instalar no console (cartão SD)", "nsp", ""}); return; }
    if (j.kind == Kind::File) {
        if (endsWith(lower(j.src.name), ".nro")) add("/switch");
        add("/Downloads"); add("/switch"); add("/"); return;
    }
    // procura a pasta que contém "switch" ou "atmosphere" (no começo ou até 2 pastas para dentro)
    static const char* roots[] = {"switch/", "atmosphere/"};
    std::string best; int depth = 99; bool nro = false;
    for (auto& e : j.e) {
        std::string l = lower(e.dest) + (e.dir && !endsWith(e.dest, "/") ? "/" : "");
        if (endsWith(l, ".nro") && std::count(l.begin(), l.end(), '/') == 0) nro = true;
        for (auto r : roots) for (size_t p = 0; (p = l.find(r, p)) != std::string::npos; p++) {
            if (p && l[p - 1] != '/') continue;
            int d = (int)std::count(l.begin(), l.begin() + p, '/');
            if (d <= 2 && d < depth) { depth = d; best = e.dest.substr(0, p); }
            break;
        }
    }
    std::string ln = lower(j.src.name);
    if (j.kind == Kind::Folder && (ln == "switch" || ln == "atmosphere")) add("/" + ln);
    else if (depth < 99) add("/", best);
    if (nro) add("/switch/" + stem);
    add("/Downloads/" + stem); add("/switch/" + stem); add("/");
}

Job Engine::plan(const Remote& r) {
    Job j; j.src = r;
    std::string l = lower(r.name);
    j.kind = r.dir ? Kind::Folder : endsWith(l, ".zip") ? Kind::Zip : endsWith(l, ".nsp") ? Kind::Nsp : Kind::File;
    pr.set("Olhando", r.name);
    enumerate(j);
    options(j);
    j.dest = j.options[0];
    // já existe uma cópia parada deste item para algum destino?
    for (auto& p : pending())
        if (p.src.path == r.path && p.src.size == r.size && p.src.mdtm == r.mdtm && p.hash == j.hash) { replan(p); return p; }
    build(j);
    return j;
}

void Engine::choose(Job& j, int o) {
    if (j.resumed || j.options.empty()) return;
    j.option = o % (int)j.options.size(); j.dest = j.options[j.option]; j.note.clear();
    enumerate(j); build(j);
}

bool Engine::sameOnSd(const Entry& e) {
    auto i = plat::stat(e.dest);
    if (!i.exists || i.dir || (uint64_t)i.size != e.usize) return false;
    std::string err; auto f = plat::open(e.dest, 0, false, err); if (!f) return false;
    std::vector<uint8_t> b(1 << 20); uint32_t c = 0; int64_t o = 0, n;
    while (o < i.size && (n = plat::read(f, o, b.data(), b.size())) > 0) { c = crcUpdate(c, b.data(), (size_t)n); o += n; }
    plat::close(f);
    return o == i.size && c == e.crc;
}

void Engine::replan(Job& j) {
    Job saved = j;
    withRetry(ctl, sh, [&] { if (j.kind != Kind::Folder) ctl.check(j.src.path, j.src.size, j.src.mdtm); return 0; });
    enumerate(j);
    if (j.hash != saved.hash) throw Fatal(tr("o arquivo \"%s\" mudou no PC", j.src.name.c_str()));
    build(j);
    if (j.e.size() != saved.e.size()) throw Fatal(T("o ponto guardado não serve mais. Escolha desistir e copie de novo"));
    for (size_t i = 0; i < j.e.size(); i++) {
        auto& e = j.e[i]; uint8_t f = saved.e[i].flags;
        if (f & F_DONE) {
            // o usuário apagou depois? então copia de novo
            bool there = j.kind == Kind::Nsp || (plat::stat(e.dest).exists && (e.dir || (uint64_t)plat::stat(e.dest).size == e.usize));
            if (there) { e.flags = f; continue; }
            f &= ~F_DONE;
        }
        bool conflict = e.flags & F_CONFLICT;
        e.flags |= f & (F_REPLACE | F_SKIP | F_OURS);
        // copiado, mas a energia caiu antes de anotar
        if (conflict && !(f & (F_REPLACE | F_SKIP)) && e.hasCrc && sameOnSd(e)) e.flags = F_DONE;
    }
    j.cur = saved.cur; j.cp = saved.cp; j.resumed = true;
    if (j.cur >= 0 && (j.cur >= (int)j.e.size() || (j.e[j.cur].flags & (F_DONE | F_SKIP)) || j.cp.in > j.e[j.cur].csize || j.cp.out > j.e[j.cur].usize)) { j.cur = -1; j.cp = Checkpoint(); }
    if (j.cur >= 0 && j.kind != Kind::Nsp) {
        auto i = plat::stat(j.e[j.cur].dest + Part);
        if (!i.exists || i.dir || (uint64_t)i.size != j.e[j.cur].usize) { j.cur = -1; j.cp = Checkpoint(); }
    }
}

void Engine::checkSpace(const std::vector<Job>& jobs, int64_t& need, int64_t& have) {
    int64_t used = 0, peak = 0;
    for (auto& j : jobs) for (size_t i = 0; i < j.e.size(); i++) {
        auto& e = j.e[i]; if (e.dir || (e.flags & (F_DONE | F_SKIP))) continue;
        int64_t now = (int)i == j.cur ? 0 : (int64_t)((e.usize + 0xFFFF) & ~0xFFFFull);   // o pedaço já reservou o espaço
        peak = std::max(peak, used + now);
        used += now;
        if (e.flags & F_REPLACE) used -= std::min<int64_t>(now, plat::stat(e.dest).size & ~0xFFFFll);
    }
    need = peak + (32 << 20); have = plat::freeSpace();
}

// ------------------------------------------------------------------ estado no SD
namespace {
struct Out { std::vector<uint8_t> b;
    void raw(const void* p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
    template <class T> void num(T v) { raw(&v, sizeof v); }
    void str(const std::string& s) { num((uint32_t)s.size()); raw(s.data(), s.size()); }
    void vec(const std::vector<uint8_t>& s) { num((uint32_t)s.size()); raw(s.data(), s.size()); } };
struct In { const std::vector<uint8_t>& b; size_t o = 0; bool ok = true;
    bool raw(void* p, size_t n) { if (!ok || n > b.size() - o) return ok = false; memcpy(p, &b[o], n); o += n; return true; }
    template <class T> T num() { T v{}; raw(&v, sizeof v); return v; }
    std::string str() { uint32_t n = num<uint32_t>(); if (!ok || n > b.size() - o) { ok = false; return ""; } std::string s((const char*)&b[o], n); o += n; return s; }
    std::vector<uint8_t> vec() { auto s = str(); return std::vector<uint8_t>(s.begin(), s.end()); } };
}

static bool writeWhole(const std::string& path, const std::vector<uint8_t>& b) {
    std::string err; auto f = plat::open(path, (int64_t)b.size(), true, err); if (!f) return false;
    bool ok = plat::write(f, 0, b.data(), b.size(), err) && plat::flush(f); plat::close(f); return ok;
}

void Engine::save(const Job& j) {
    Out o; o.num<uint32_t>(0x33544E50); o.num((uint8_t)j.kind);
    o.str(j.src.name); o.str(j.src.path); o.str(j.src.mdtm); o.num((uint8_t)j.src.dir); o.num(j.src.size);
    o.str(j.dest.label); o.str(j.dest.root); o.str(j.dest.strip); o.num(j.hash); o.num(j.bytesDone()); o.num(j.bytesTotal());
    o.num((int32_t)j.cur); o.num(j.cp.in); o.num(j.cp.out); o.num(j.cp.crc); o.num(j.cp.bits); o.num(j.cp.last); o.vec(j.cp.blob); o.vec(j.cp.aux);
    o.str(j.cur >= 0 ? j.e[j.cur].dest : "");
    std::vector<uint8_t> f; for (auto& e : j.e) f.push_back(e.flags); o.vec(f);
    if (j.kind == Kind::Nsp) { o.num((uint32_t)j.e.size()); for (auto& e : j.e) o.str(e.dest); }
    o.num(crcUpdate(0, o.b.data(), o.b.size()));
    std::string p = j.stateFile();
    plat::mkdirs(StateDir);
    if (!writeWhole(p + ".tmp", o.b)) { logf("Aviso: não consegui salvar o ponto da cópia."); return; }
    plat::remove(p); plat::rename(p + ".tmp", p);
}

bool Engine::load(const std::string& file, Job& j) {
    auto i = plat::stat(file); if (!i.exists || i.dir || i.size < 40 || i.size > (16 << 20)) return false;
    std::string err; auto f = plat::open(file, 0, false, err); if (!f) return false;
    std::vector<uint8_t> b((size_t)i.size); bool full = plat::read(f, 0, b.data(), b.size()) == i.size; plat::close(f);
    uint32_t c; memcpy(&c, &b[b.size() - 4], 4);
    if (!full || c != crcUpdate(0, b.data(), b.size() - 4)) return false;
    In r{b}; if (r.num<uint32_t>() != 0x33544E50) return false;
    j = Job(); j.kind = (Kind)r.num<uint8_t>();
    j.src.name = r.str(); j.src.path = r.str(); j.src.mdtm = r.str(); j.src.dir = r.num<uint8_t>(); j.src.size = r.num<uint64_t>();
    j.dest.label = r.str(); j.dest.root = r.str(); j.dest.strip = r.str(); j.hash = r.num<uint32_t>();
    uint64_t done = r.num<uint64_t>(), total = r.num<uint64_t>();
    j.cur = r.num<int32_t>(); j.cp.in = r.num<uint64_t>(); j.cp.out = r.num<uint64_t>(); j.cp.crc = r.num<uint32_t>(); j.cp.bits = r.num<uint8_t>(); j.cp.last = r.num<uint8_t>(); j.cp.blob = r.vec(); j.cp.aux = r.vec();
    std::string curDest = r.str();
    auto fl = r.vec(); if (!r.ok) return false;
    j.e.resize(fl.size()); for (size_t k = 0; k < fl.size(); k++) j.e[k].flags = fl[k];
    if (j.kind == Kind::Nsp) { uint32_t n = r.num<uint32_t>(); if (n != fl.size()) return false; for (auto& e : j.e) e.dest = r.str(); }
    if (j.cur >= (int)j.e.size()) return false;
    if (j.cur >= 0) j.e[j.cur].dest = curDest;
    j.resumed = true;
    j.note = tr("%.0f%% pronto (%s de %s)", total ? 100.0 * done / total : 0, human((double)done).c_str(), human((double)total).c_str());
    return r.ok;
}

std::vector<Job> Engine::pending() {
    std::vector<Job> v; std::set<std::string> names;
    for (auto n : plat::list(StateDir)) { if (endsWith(n, ".tmp")) n.resize(n.size() - 4); if (endsWith(n, ".job")) names.insert(n); }
    for (auto& n : names) { Job j; std::string p = std::string(StateDir) + "/" + n; if (load(p, j) || load(p + ".tmp", j)) v.push_back(j); }
    return v;
}

void Engine::forget(Job& j) {
    if (j.kind == Kind::Nsp) {
        try {
            std::unique_ptr<ContentStore> s(makeStore()); s->begin();
            if (!j.cp.aux.empty() && s->exists(j.cp.aux)) s->removePlaceholder(j.cp.aux);
            for (auto& e : j.e) if (e.flags & F_OURS) s->removeContent(e.dest.substr(0, 32));
        } catch (std::exception& x) { logf("Limpeza do NSP: %s", x.what()); }
    } else if (j.cur >= 0 && !j.e[j.cur].dest.empty()) plat::remove(j.e[j.cur].dest + Part);
    plat::remove(j.stateFile()); plat::remove(j.stateFile() + ".tmp");
    logf("Cópia parada esquecida: %s", j.src.name.c_str());
}

// ------------------------------------------------------------------ copiar
// deixa o fluxo no byte certo; pula um pedaço curto em vez de abrir outra conexão
void Engine::openAt(const Entry& e, uint64_t abs) {
    if (!st) st.reset(new Stream(host, sh));
    if (st->path() == e.src.path && st->end() == e.src.size && abs >= st->pos() && abs - st->pos() <= (2u << 20)) { st->skip(abs - st->pos()); return; }
    st->open(e.src, abs, e.src.size);
}

void Engine::copyEntry(Job& j, int i) {
    Entry& e = j.e[i];
    if (e.dir) { if (!plat::mkdirs(e.dest)) throw Fatal(tr("não consegui gravar %s: %s", e.dest.c_str(), plat::hardwareError().c_str())); e.flags |= F_DONE; return; }
    const std::string part = e.dest + Part;
    auto slash = e.dest.rfind('/');
    if (slash > 0 && !plat::mkdirs(e.dest.substr(0, slash))) throw Fatal(tr("não consegui gravar %s: %s", e.dest.c_str(), plat::hardwareError().c_str()));

    std::string err; bool cont = j.cur == i;
    if (!cont) j.cp = Checkpoint();
    j.cur = i;
    Checkpoint& cp = j.cp;
    struct Guard { plat::File* f = nullptr; ~Guard() { if (f) plat::close(f); } } g;
    g.f = plat::open(part, (int64_t)e.usize, !cont, err);
    if (!g.f) throw Fatal(tr("não consegui gravar %s: %s", e.dest.c_str(), err.c_str()));
    if (cont && cp.out) logf("Continuando %s de %s.", e.dest.c_str(), human((double)cp.out).c_str());
    const uint64_t base = pr.done - (cont ? cp.in : 0);

    uint64_t data = e.off;
    if (j.kind == Kind::Zip) {
        uint8_t h[30]; openAt(e, e.off); st->readAll(h, 30);
        if (memcmp(h, "PK\3\4", 4)) throw Fatal(tr("o zip está estragado perto de %s", e.dest.c_str()));
        data += 30 + (h[26] | h[27] << 8) + (h[28] | h[29] << 8);
        if (data > e.src.size || e.csize > e.src.size - data) throw Fatal(tr("o zip está estragado perto de %s", e.dest.c_str()));
    }
    if (e.csize > cp.in) openAt(e, data + cp.in);

    std::vector<uint8_t> in(256 << 10), out(1 << 20); size_t have = 0;
    uint64_t inPos = cp.in, outPos = cp.out, mark = cp.out; uint32_t crc = cp.crc;
    auto flushOut = [&] {
        if (!have) return;
        crc = crcUpdate(crc, out.data(), have);
        if (!plat::write(g.f, (int64_t)outPos, out.data(), have, err)) throw Fatal(tr("não consegui gravar %s: %s", e.dest.c_str(), err.c_str()));
        outPos += have; have = 0;
    };
    auto checkpoint = [&](uint64_t ip, uint8_t bits, uint8_t last, std::vector<uint8_t> win) {
        plat::flush(g.f);
        cp.in = ip; cp.out = outPos; cp.crc = crc; cp.bits = bits; cp.last = last; cp.blob = std::move(win);
        mark = outPos; save(j); lastSave = plat::nowMs();
    };

    if (e.method == 0) {
        while (inPos < e.csize) {
            have = 0;
            while (have < out.size() && inPos < e.csize) { size_t n = st->read(&out[have], (size_t)std::min<uint64_t>(out.size() - have, e.csize - inPos)); if (!n) throw Fatal(T("o arquivo terminou antes da hora")); have += n; inPos += n; pr.done = base + inPos; }
            flushOut();
            if (outPos - mark >= checkpointEvery && inPos < e.csize) checkpoint(inPos, 0, 0, {});
        }
    } else {
        // tinfl (miniz): o estado inteiro é um bloco de memória sem ponteiros, então dá para
        // salvar e continuar em qualquer byte. "out" é um anel: os últimos 32 KB são o dicionário.
        std::unique_ptr<tinfl_decompressor> z(new tinfl_decompressor); tinfl_init(z.get());
        const size_t Win = TINFL_LZ_DICT_SIZE, St = sizeof(tinfl_decompressor), Mask = out.size() - 1;
        size_t avail = 0, ip = 0, from = (size_t)(outPos & Mask);      // from = início do que falta gravar
        if (cp.out || cp.in) {
            if (cp.blob.size() != St + Win) throw Fatal(T("o ponto guardado não serve mais. Escolha desistir e copie de novo"));
            memcpy(z.get(), cp.blob.data(), St);
            for (size_t k = 0; k < Win; k++) out[(from - Win + k) & Mask] = cp.blob[St + k];
        }
        size_t to = from;                                              // to = fim do que já saiu (sem dar a volta)
        auto drain = [&] {
            size_t n = to - from; if (!n) return;
            crc = crcUpdate(crc, &out[from], n);
            if (!plat::write(g.f, (int64_t)outPos, &out[from], n, err)) throw Fatal(tr("não consegui gravar %s: %s", e.dest.c_str(), err.c_str()));
            outPos += n; from = to = to & Mask;
        };
        while (true) {
            if (!avail && inPos < e.csize) {
                avail = st->read(in.data(), (size_t)std::min<uint64_t>(in.size(), e.csize - inPos)); if (!avail) throw Fatal(T("o arquivo terminou antes da hora"));
                ip = 0; inPos += avail;
            }
            size_t il = avail, ol = out.size() - to;
            tinfl_status r = tinfl_decompress(z.get(), &in[ip], &il, out.data(), &out[to], &ol, inPos < e.csize ? TINFL_FLAG_HAS_MORE_INPUT : 0);
            ip += il; avail -= il; to += ol;
            if (outPos + (to - from) > e.usize) throw Fatal(tr("o zip está estragado perto de %s", e.dest.c_str()));
            if (r < 0) throw Fatal(tr("o zip está estragado perto de %s", e.dest.c_str()));
            pr.done = base + inPos - avail;
            if (to == out.size() || r == TINFL_STATUS_DONE) drain();
            if (r == TINFL_STATUS_DONE) break;
            if (outPos + (to - from) - mark >= checkpointEvery) {
                drain();
                std::vector<uint8_t> b(St + Win); memcpy(b.data(), z.get(), St);
                for (size_t k = 0; k < Win; k++) b[St + k] = out[(from - Win + k) & Mask];
                checkpoint(inPos - avail, 0, 0, std::move(b));
            }
            if (sh.cancel) throw Cancelled();
        }
        if (inPos < e.csize) st->skip(e.csize - inPos);
    }

    bool good = outPos == e.usize;
    if (good && !e.hasCrc) {
        // arquivo comum: pergunta ao PC o CRC do original
        pr.set("Conferindo", e.dest);
        uint32_t want = 0; bool knows = withRetry(ctl, sh, [&] { return ctl.crc(e.src.path, want); });
        if (knows) good = want == crc; else j.unverified++;
    } else if (good) good = crc == e.crc;
    plat::flush(g.f); plat::close(g.f); g.f = nullptr;
    if (!good) { plat::remove(part); j.cur = -1; cp = Checkpoint(); pr.done = base; throw Mismatch(); }

    auto old = plat::stat(e.dest);
    if (old.exists) {
        if (old.dir || !(e.flags & F_REPLACE)) throw Fatal(tr("apareceu um arquivo com esse nome no SD, e não vou apagar sem perguntar: %s", e.dest.c_str()));
        if (!plat::remove(e.dest)) throw Fatal(tr("não consegui gravar %s: %s", e.dest.c_str(), plat::hardwareError().c_str()));
    }
    if (!plat::rename(part, e.dest)) throw Fatal(tr("não consegui gravar %s: %s", e.dest.c_str(), plat::hardwareError().c_str()));
    e.flags |= F_DONE; j.cur = -1; cp = Checkpoint(); j.written++;
    pr.done = base + e.csize;
    if (plat::nowMs() - lastSave > 2000) { save(j); lastSave = plat::nowMs(); }
}

void Engine::runJob(Job& j) {
    if (j.kind == Kind::Nsp) { runNsp(j); return; }
    save(j); lastSave = plat::nowMs();
    for (size_t i = 0; i < j.e.size(); i++) if (j.e[i].flags & F_SKIP) j.skipped++;
    // primeiro o que estava pela metade
    std::vector<int> order; if (j.cur >= 0) order.push_back(j.cur);
    for (int i = 0; i < (int)j.e.size(); i++) if (i != j.cur) order.push_back(i);
    for (int i : order) {
        if (j.e[i].flags & (F_DONE | F_SKIP)) continue;
        if (sh.cancel) throw Cancelled();
        for (int t = 0;; t++) {
            pr.set("Copiando", j.e[i].dest);
            try { copyEntry(j, i); break; }
            catch (Mismatch&) {
                logf("CRC diferente em %s (tentativa %d).", j.e[i].dest.c_str(), t + 1);
                if (t) throw Fatal(tr("o arquivo chegou diferente do original duas vezes: %s", j.e[i].dest.c_str()));
            }
        }
    }
}

void Engine::run(std::vector<Job>& jobs) {
    plat::threadRole(1);
    uint64_t tot = 0, done = 0; for (auto& j : jobs) { tot += j.bytesTotal(); done += j.bytesDone(); }
    pr.total = tot; pr.done = done; pr.jobs = (int)jobs.size();
    for (size_t k = 0; k < jobs.size(); k++) {
        Job& j = jobs[k]; pr.job = (int)k + 1;
        uint64_t before = pr.done, rest = j.bytesTotal() - j.bytesDone();
        if (sh.cancel) { save(j); j.state = Job::Paused; continue; }
        j.state = Job::Running; int64_t t0 = plat::nowMs(), n0 = sh.waitNet, c0 = sh.waitCard; uint64_t r0 = sh.received;
        auto stats = [&] { double ms = (double)std::max<int64_t>(1, plat::nowMs() - t0); logf("Média: %s/s com %d conexão(ões). Esperando a rede %d%% do tempo, esperando o cartão %d%%.", human((sh.received - r0) * 1000.0 / ms).c_str(), (int)sh.lanes, (int)((sh.waitNet - n0) * 100 / ms), (int)((sh.waitCard - c0) * 100 / ms)); };
        logf("Começou: %s -> %s (%s)%s", j.src.path.c_str(), j.dest.label.c_str(), human((double)j.bytesTotal()).c_str(), j.resumed ? ", continuando" : "");
        try {
            runJob(j);
            j.state = Job::Ok;
            plat::remove(j.stateFile()); plat::remove(j.stateFile() + ".tmp");
            logf("PRONTO: %s em %lld s (%d gravados, %d pulados)", j.src.name.c_str(), (long long)(plat::nowMs() - t0) / 1000, j.written, j.skipped); stats();
        } catch (Cancelled&) {
            j.state = Job::Paused; save(j); logf("Parado pelo usuário: %s", j.src.name.c_str()); stats();
        } catch (std::exception& x) {
            j.state = Job::Failed; j.error = x.what();
            if (j.cur < 0 && !j.bytesDone()) { plat::remove(j.stateFile()); plat::remove(j.stateFile() + ".tmp"); } else save(j);
            logf("ERRO em %s: %s", j.src.name.c_str(), x.what());
            pr.done = before + rest;
        }
        // avisa o PC (se não der, não faz falta)
        if (j.kind != Kind::Folder && j.state != Job::Failed) try {
            Shared quiet; Ftp f(host, quiet); f.connect(); f.site((j.state == Job::Ok ? "FIM " : "PAROU ") + j.src.path);
        } catch (...) {}
    }
    pr.set("Fim", "");
    st.reset();
}

// ------------------------------------------------------------------ NSP
static uint16_t rd16(const uint8_t* p) { return p[0] | p[1] << 8; }

static std::vector<NspContent> parseMeta(const std::vector<uint8_t>& m) {
    const Fatal bad(T("este NSP está estragado ou incompleto no PC"));
    if (m.size() < 0x20) throw bad;
    uint8_t type = m[0xC]; size_t ext = rd16(&m[0xE]), n = rd16(&m[0x10]);
    if (type != 0x80 && type != 0x81 && type != 0x82) throw Fatal(T("este tipo de NSP não é aceito (só jogo/homebrew, atualização e DLC)"));
    if (0x20 + ext + n * 0x38 > m.size() || (type == 0x80 && ext < 16) || (type != 0x80 && ext < 8)) throw bad;
    std::vector<NspContent> v;
    for (size_t i = 0; i < n; i++) {
        const uint8_t* p = &m[0x20 + ext + i * 0x38]; NspContent c; memcpy(c.hash, p, 32);
        for (int k = 0; k < 16; k++) c.id += fmt("%02x", p[32 + k]);
        c.size = rd16(p + 48) | (uint64_t)rd16(p + 50) << 16 | (uint64_t)p[52] << 32; c.type = p[54];
        v.push_back(c);
    }
    return v;
}

void Engine::copyNca(Job& j, int i, const uint8_t want[32]) {
    Entry& e = j.e[i]; const std::string id = e.dest.substr(0, 32);
    if (store->has(id)) { if (!(e.flags & F_DONE)) pr.done += e.csize - (j.cur == i ? j.cp.in : 0); if (j.cur == i) { if (store->exists(j.cp.aux)) store->removePlaceholder(j.cp.aux); j.cur = -1; j.cp = Checkpoint(); } e.flags |= F_DONE; return; }
    if (e.flags & F_DONE) { e.flags &= ~(F_DONE | F_OURS); pr.done -= e.csize; }
    pr.set("Instalando", e.dest);
    bool cont = j.cur == i && !j.cp.aux.empty() && store->exists(j.cp.aux) && (!j.cp.in || j.cp.blob.size() == plat::shaSize());
    if (!cont) { if (j.cur == i) pr.done -= j.cp.in; j.cp = Checkpoint(); j.cp.aux = store->create(id, e.csize); }
    j.cur = i; Checkpoint& cp = j.cp; save(j);
    plat::Sha sha; plat::shaInit(sha); if (cp.in) { memcpy(sha.state, cp.blob.data(), cp.blob.size()); logf("Continuando %s de %s.", e.dest.c_str(), human((double)cp.in).c_str()); }
    uint64_t pos = cp.in, mark = pos; const uint64_t base = pr.done - pos;
    std::vector<uint8_t> b(1 << 20);
    if (pos < e.csize) openAt(e, e.off + pos);
    while (pos < e.csize) {
        size_t n = 0, w = (size_t)std::min<uint64_t>(b.size(), e.csize - pos);
        st->readAll(b.data(), n = w);
        store->write(cp.aux, pos, b.data(), n); plat::shaUpdate(sha, b.data(), n); pos += n; pr.done = base + pos;
        if (pos - mark >= checkpointEvery && pos < e.csize) { store->flush(); cp.in = cp.out = pos; cp.blob.assign(sha.state, sha.state + plat::shaSize()); mark = pos; save(j); }
        if (sh.cancel) throw Cancelled();
    }
    uint8_t got[32]; plat::shaFinal(sha, got);
    // o do .cnmt.nca é conferido pelo próprio nome (começo do SHA-256)
    std::string hex; for (int k = 0; k < 16; k++) hex += fmt("%02x", got[k]);
    if (want ? memcmp(got, want, 32) != 0 : hex != id) {
        store->removePlaceholder(cp.aux); j.cur = -1; cp = Checkpoint(); pr.done = base; throw Mismatch();
    }
    store->flush(); store->registerContent(id, cp.aux);
    e.flags |= F_DONE | F_OURS; j.cur = -1; cp = Checkpoint(); j.written++; save(j);
}

void Engine::runNsp(Job& j) {
    store.reset(makeStore()); store->begin();
    auto copy = [&](int i, const uint8_t* hash) {
        for (int t = 0;; t++) try { copyNca(j, i, hash); return; }
            catch (Mismatch&) { if (t) throw Fatal(T("este NSP está estragado ou incompleto no PC")); }
    };
    auto undo = [&] {
        // nada de meia instalação: tira só o que este job colocou
        if (!j.cp.aux.empty() && store->exists(j.cp.aux)) store->removePlaceholder(j.cp.aux);
        for (auto& e : j.e) { if (e.flags & F_OURS) store->removeContent(e.dest.substr(0, 32)); e.flags = 0; }
        j.cur = -1; j.cp = Checkpoint();
    };
    try {
        int64_t need = 32 << 20; for (size_t i = 0; i < j.e.size(); i++) if (!(j.e[i].flags & F_DONE) && (int)i != j.cur) need += j.e[i].csize;
        if (store->freeSpace() < need) throw Fatal(tr("falta espaço para instalar: precisa de %s", human((double)need).c_str()));
        // o primeiro é sempre o .cnmt.nca; o nome dele é o começo do próprio SHA-256
        const std::string metaId = j.e[0].dest.substr(0, 32);
        if (j.cur > 0 && !store->has(metaId)) {
            if (!j.cp.aux.empty() && store->exists(j.cp.aux)) store->removePlaceholder(j.cp.aux);
            pr.done -= j.cp.in; j.cur = -1; j.cp = Checkpoint();
        }
        copy(0, nullptr);
        auto meta = store->readMeta(metaId);
        auto parts = parseMeta(meta);
        if (store->installed(meta)) throw Fatal(T("este título já está instalado no console; não mexi em nada"));
        for (auto& c : parts) {
            if (c.type == 6) continue;                 // pedaço de atualização parcial: o console não precisa
            int i = -1; for (size_t k = 1; k < j.e.size(); k++) if (j.e[k].dest == c.id + ".nca") i = (int)k;
            if (i < 0) { if (store->has(c.id)) continue; throw Fatal(T("este NSP está estragado ou incompleto no PC")); }
            if (j.e[i].csize != c.size) throw Fatal(T("este NSP está estragado ou incompleto no PC"));
            copy(i, c.hash);
        }
        pr.set("Registrando", j.src.name);
        store->commit(meta, metaId, j.e[0].csize);
    } catch (GaveUp&) { throw; }                        // o PC sumiu: guarda tudo para continuar depois
    catch (Fatal&) { try { undo(); } catch (std::exception& x) { logf("Limpeza: %s", x.what()); } throw; }
}
