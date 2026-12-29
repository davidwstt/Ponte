// Atualização do próprio Ponte pelo site oficial.
// versao.txt no site: linha 1 = versão, linha 2 = SHA-256 do ponte.nro, linha 3 = tamanho.
#pragma once
#include "net.h"
#include <functional>
#ifndef PONTE_VERSION
#define PONTE_VERSION "0"
#endif
struct Update {
    std::string version, sha; uint64_t size = 0;
    // https(caminho, saída, máximo de bytes): baixa do site; false se não deu
    using Get = std::function<bool(const std::string& url, std::string& out, size_t max)>;
    static bool parse(const std::string& txt, Update& u);          // false se o texto não tem cara de versao.txt
    static bool newer(const std::string& a, const std::string& b); // a é mais nova que b?
    bool check(const Get& get);                                    // true = tem versão mais nova
    void install(const Get& get, const std::string& self) const;   // baixa, confere e troca; erro = Fatal
    static void recover(const std::string& self);                  // desfaz uma troca que parou no meio
};
