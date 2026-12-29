// Planeja e faz as cópias: zip extraído direto no SD, arquivos, pastas e NSP.
#pragma once
#include "net.h"
#include "plat.h"
#include <memory>

enum class Kind : uint8_t { Zip = 1, File = 2, Folder = 3, Nsp = 4 };
enum : uint8_t { F_DONE = 1, F_REPLACE = 2, F_SKIP = 4, F_CONFLICT = 8, F_OURS = 16 };

struct Entry {
    std::string dest;                 // caminho no SD (NSP: nome do conteúdo)
    Remote src;
    uint64_t off = 0, csize = 0, usize = 0;
    uint32_t crc = 0;
    uint16_t method = 0;
    bool hasCrc = false, dir = false;
    uint8_t flags = 0;
};

struct Dest { std::string label, root, strip; };

// onde a cópia parou dentro de um arquivo (salvo no SD)
struct Checkpoint {
    uint64_t in = 0, out = 0;
    uint32_t crc = 0;
    uint8_t bits = 0, last = 0;
    std::vector<uint8_t> blob;        // estado do descompactador, ou o SHA-256 pela metade
    std::vector<uint8_t> aux;         // identificador do NSP no console
};

struct Job {
    Kind kind = Kind::File;
    Remote src;
    std::vector<Dest> options; int option = 0;
    Dest dest;
    std::vector<Entry> e;
    std::vector<Remote> folder;       // pasta: tudo que tem dentro
    uint32_t hash = 0;
    int cur = -1; Checkpoint cp;      // arquivo pela metade
    bool resumed = false;
    std::string note, error;
    enum { Waiting, Running, Ok, Paused, Failed } state = Waiting;
    int written = 0, skipped = 0, unverified = 0;
    std::string stateFile() const;
    uint64_t bytesTotal() const, bytesDone() const;
    int conflicts() const;
};

struct Progress {
    std::atomic<int> job{0}, jobs{0};
    std::atomic<uint64_t> done{0}, total{0};
    std::mutex m; std::string phase, file;
    void set(const std::string& p, const std::string& f) { std::lock_guard<std::mutex> l(m); phase = p; file = f; }
    void get(std::string& p, std::string& f) { std::lock_guard<std::mutex> l(m); p = phase; f = file; }
};

// serviços de conteúdo do console (no PC, um de mentira para os testes)
struct NspContent { std::string id; uint8_t hash[32]; uint64_t size; uint8_t type; };
struct ContentStore {
    virtual ~ContentStore() {}
    virtual void begin() = 0;
    virtual int64_t freeSpace() = 0;
    virtual bool has(const std::string& id) = 0;
    virtual std::vector<uint8_t> create(const std::string& id, uint64_t size) = 0;
    virtual bool exists(const std::vector<uint8_t>& ph) = 0;
    virtual void write(const std::vector<uint8_t>& ph, uint64_t off, const void* p, size_t n) = 0;
    virtual void flush() = 0;
    virtual void registerContent(const std::string& id, const std::vector<uint8_t>& ph) = 0;
    virtual void removePlaceholder(const std::vector<uint8_t>& ph) = 0;
    virtual void removeContent(const std::string& id) = 0;
    virtual std::vector<uint8_t> readMeta(const std::string& metaId) = 0;       // o .cnmt de dentro do NCA
    virtual bool installed(const std::vector<uint8_t>& cnmt) = 0;
    virtual void commit(const std::vector<uint8_t>& cnmt, const std::string& metaId, uint64_t metaSize) = 0;
};
ContentStore* makeStore();            // cada plataforma tem a sua

class Engine {
public:
    Engine(Host h) : host(h), ctl(h, sh) {}
    ~Engine() { ctl.drop(); }
    Shared sh; Progress pr;

    std::vector<Remote> list(const std::string& path);
    Job plan(const Remote& r);                         // olha o item no PC e no SD
    void choose(Job& j, int option);                   // outro destino
    static void checkSpace(const std::vector<Job>& jobs, int64_t& need, int64_t& have);
    void run(std::vector<Job>& jobs);                  // nunca lança; resultado em cada Job
    static std::vector<Job> pending();                 // cópias paradas (falta chamar replan)
    void replan(Job& j);                               // confere com o PC e prepara para continuar
    static void forget(Job& j);                        // apaga só os pedaços e o estado
    static uint64_t checkpointEvery;                   // bytes entre pontos salvos
private:
    Host host; Ftp ctl; std::unique_ptr<Stream> st; std::unique_ptr<ContentStore> store;
    int64_t lastSave = 0;
    std::vector<uint8_t> range(const Remote& r, uint64_t off, uint64_t len);
    void enumerate(Job& j);
    void readZip(Job& j); void readNsp(Job& j); void readFolder(Job& j);
    void build(Job& j);
    void runJob(Job& j);
    void copyEntry(Job& j, int i);
    void runNsp(Job& j); void copyNca(Job& j, int i, const uint8_t hash[32]);
    void openAt(const Entry& e, uint64_t rel);
    static void save(const Job& j);
    static bool load(const std::string& file, Job& j);
    static bool sameOnSd(const Entry& e);
};
