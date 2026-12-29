// Instala conteúdos pelos serviços do próprio console (ncm e ns), escrito a partir da
// documentação pública do switchbrew e dos cabeçalhos da libnx.
// Não mexe em assinaturas nem em tickets: se o console recusar o conteúdo, a instalação para.
#include "../core/engine.h"
#include "../core/i18n.h"
#include <cstring>
#include <switch.h>
static void must(Result r, const char* what) { if (R_FAILED(r)) throw Fatal(tr("o console recusou (%s): %s", what, fmt("%04d-%04d", 2000 + (int)R_MODULE(r), (int)R_DESCRIPTION(r)).c_str())); }
static NcmContentId cid(const std::string& s) { NcmContentId c{}; for (int i = 0; i < 16; i++) c.c[i] = (u8)strtoul(s.substr(i * 2, 2).c_str(), nullptr, 16); return c; }
static NcmPlaceHolderId phid(const std::vector<uint8_t>& v) { NcmPlaceHolderId p{}; memcpy(&p, v.data(), std::min(v.size(), sizeof p)); return p; }
struct ContentRecord { NcmContentMetaKey key; u64 storage; };

struct SwitchStore : ContentStore {
    NcmContentStorage cs{}; NcmContentMetaDatabase db{}; bool ncm = false, nsOn = false, csOn = false, dbOn = false;
    ~SwitchStore() override { if (dbOn) ncmContentMetaDatabaseClose(&db); if (csOn) ncmContentStorageClose(&cs); if (nsOn) nsExit(); if (ncm) ncmExit(); }
    void begin() override {
        must(ncmInitialize(), "ncm"); ncm = true; must(nsInitialize(), "ns"); nsOn = true;
        must(ncmOpenContentStorage(&cs, NcmStorageId_SdCard), "ncm storage"); csOn = true;
        must(ncmOpenContentMetaDatabase(&db, NcmStorageId_SdCard), "ncm database"); dbOn = true;
    }
    int64_t freeSpace() override { s64 n = 0; must(ncmContentStorageGetFreeSpaceSize(&cs, &n), "ncm free space"); return n; }
    bool has(const std::string& id) override { bool b = false; auto c = cid(id); must(ncmContentStorageHas(&cs, &b, &c), "ncm has"); return b; }
    std::vector<uint8_t> create(const std::string& id, uint64_t size) override {
        NcmPlaceHolderId p; auto c = cid(id); must(ncmContentStorageGeneratePlaceHolderId(&cs, &p), "ncm placeholder id"); must(ncmContentStorageCreatePlaceHolder(&cs, &c, &p, (s64)size), "ncm placeholder");
        return std::vector<uint8_t>((u8*)&p, (u8*)&p + sizeof p);
    }
    bool exists(const std::vector<uint8_t>& v) override { if (v.size() != sizeof(NcmPlaceHolderId)) return false; bool b = false; auto p = phid(v); return R_SUCCEEDED(ncmContentStorageHasPlaceHolder(&cs, &b, &p)) && b; }
    void write(const std::vector<uint8_t>& v, uint64_t o, const void* d, size_t n) override { auto p = phid(v); must(ncmContentStorageWritePlaceHolder(&cs, &p, o, d, n), "ncm write"); }
    void flush() override { if (hosversionAtLeast(3, 0, 0)) must(ncmContentStorageFlushPlaceHolder(&cs), "ncm write"); }
    void registerContent(const std::string& id, const std::vector<uint8_t>& v) override { 
        auto c = cid(id); auto p = phid(v); NcmRightsId r{};
        // conteúdo que depende de ticket não abriria depois: melhor avisar agora
        if (hosversionAtLeast(2, 0, 0) && R_SUCCEEDED(ncmContentStorageGetRightsIdFromPlaceHolderId(&cs, &r, &p, FsContentAttributes_All)))
            for (auto b : r.rights_id.c) if (b) throw Fatal(T("este NSP depende de ticket (rights ID) e esta versão não instala esse tipo"));
        must(ncmContentStorageRegister(&cs, &c, &p), "ncm register"); }
    void removePlaceholder(const std::vector<uint8_t>& v) override { auto p = phid(v); ncmContentStorageDeletePlaceHolder(&cs, &p); }
    void removeContent(const std::string& id) override { auto c = cid(id); ncmContentStorageDelete(&cs, &c); }

    std::vector<uint8_t> readMeta(const std::string& id) override {
        char path[FS_MAX_PATH] = {}; auto c = cid(id); must(ncmContentStorageGetPath(&cs, path, sizeof path, &c), "ncm path");
        FsFileSystem fs; must(fsOpenFileSystemWithId(&fs, 0, FsFileSystemType_ContentMeta, path, FsContentAttributes_All), "open cnmt");
        struct G { FsFileSystem* f; ~G() { fsFsClose(f); } } g{&fs};
        FsDir d; char root[FS_MAX_PATH] = "/"; must(fsFsOpenDirectory(&fs, root, FsDirOpenMode_ReadFiles, &d), "read cnmt");
        FsDirectoryEntry e; s64 n = 0; std::string name; while (R_SUCCEEDED(fsDirRead(&d, &n, 1, &e)) && n == 1) if (endsWith(e.name, ".cnmt")) name = e.name;
        fsDirClose(&d); if (name.empty()) throw Fatal(T("este NSP está estragado ou incompleto no PC"));
        char fp[FS_MAX_PATH] = {}; snprintf(fp, sizeof fp, "/%s", name.c_str()); FsFile f; must(fsFsOpenFile(&fs, fp, FsOpenMode_Read, &f), "read cnmt");
        s64 size = 0; fsFileGetSize(&f, &size); u64 got = 0; Result r = 0; std::vector<uint8_t> v;
        if (size > 0 && size < (8 << 20)) { v.resize((size_t)size); r = fsFileRead(&f, 0, v.data(), v.size(), FsReadOption_None, &got); }
        fsFileClose(&f); must(r, "read cnmt"); if (v.empty() || got != v.size()) throw Fatal(T("este NSP está estragado ou incompleto no PC"));
        return v;
    }
    static NcmContentMetaKey key(const std::vector<uint8_t>& m) { NcmContentMetaKey k{}; memcpy(&k.id, &m[0], 8); memcpy(&k.version, &m[8], 4); k.type = m[12]; k.install_type = NcmContentInstallType_Full; return k; }
    bool installed(const std::vector<uint8_t>& m) override { bool b = false; auto k = key(m); must(ncmContentMetaDatabaseHas(&db, &b, &k), "ncm database has"); return b; }

    // registros atuais do título (jogo + atualizações + DLC), para não perder nenhum
    static std::vector<ContentRecord> records(Service* s, u64 app) {
        std::vector<ContentRecord> v; s32 n = 0; if (R_FAILED(nsCountApplicationContentMeta(app, &n)) || n <= 0) return v;
        v.resize((size_t)n); s32 got = 0; struct { u64 off, id; } in{0, app};
        must(serviceDispatchInOut(s, 17, in, got, .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out}, .buffers = {{v.data(), v.size() * sizeof(ContentRecord)}}), "ns record list");
        v.resize((size_t)std::max(0, got)); return v;
    }
    static Result push(Service* s, u64 app, const std::vector<ContentRecord>& v) {
        struct { u8 event; u8 pad[7]; u64 id; } in{3, {}, app};
        return serviceDispatchIn(s, 16, in, .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_In}, .buffers = {{v.data(), v.size() * sizeof(ContentRecord)}});
    }

    void commit(const std::vector<uint8_t>& m, const std::string& metaId, uint64_t metaSize) override {
        auto k = key(m); u16 ext, count; memcpy(&ext, &m[0xE], 2); memcpy(&count, &m[0x10], 2);
        std::vector<NcmContentInfo> infos; NcmContentInfo mi{}; mi.content_id = cid(metaId); ncmU64ToContentInfoSize(metaSize, &mi); mi.content_type = NcmContentType_Meta; infos.push_back(mi);
        for (int i = 0; i < count; i++) { NcmPackagedContentInfo p; memcpy(&p, &m[0x20 + ext + i * sizeof p], sizeof p); if (p.info.content_type != NcmContentType_DeltaFragment) infos.push_back(p.info); }
        NcmContentMetaHeader h{}; h.extended_header_size = ext; h.content_count = (u16)infos.size(); h.attributes = m[0x14];
        std::vector<uint8_t> out((u8*)&h, (u8*)&h + sizeof h); out.insert(out.end(), &m[0x20], &m[0x20] + ext); out.insert(out.end(), (u8*)infos.data(), (u8*)(infos.data() + infos.size()));
        u64 app = k.id;
        if (k.type != NcmContentMetaType_Application) memcpy(&app, &m[0x20], 8);
        if (k.type == NcmContentMetaType_Patch) { u32 x = 0; if (ext >= 16) memcpy(&x, &m[0x20 + 12], 4); if (x > (4u << 20)) throw Fatal(T("este NSP está estragado ou incompleto no PC")); out.resize(out.size() + x); }

        Service man, *s = &man; bool own = hosversionAtLeast(3, 0, 0);
        if (own) must(nsGetApplicationManagerInterface(&man), "ns manager"); else s = nsGetServiceSession_ApplicationManagerInterface();
        struct G { Service* s; ~G() { if (s) serviceClose(s); } } g{own ? &man : nullptr};
        auto old = records(s, app), now = old; now.push_back({k, NcmStorageId_SdCard});

        must(ncmContentMetaDatabaseSet(&db, &k, out.data(), out.size()), "ncm database set");
        Result r = ncmContentMetaDatabaseCommit(&db);
        if (R_SUCCEEDED(r)) {
            if (!old.empty()) serviceDispatchIn(s, 27, app);        // troca o registro antigo pelo completo
            r = push(s, app, now);
            if (R_FAILED(r) && !old.empty()) push(s, app, old);
        }
        if (R_FAILED(r)) { ncmContentMetaDatabaseRemove(&db, &k); ncmContentMetaDatabaseCommit(&db); must(r, "ns record push"); }
    }
};
ContentStore* makeStore() { return new SwitchStore; }
