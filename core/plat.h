// O que muda entre o Switch e o PC (testes): arquivos do SD, relógio, hash, log.
// Os caminhos são sempre do SD, começando com "/" (ex.: /switch/ponte/ponte.log).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace plat {
struct Info { bool exists = false, dir = false; int64_t size = 0; };
Info stat(const std::string& path);
bool mkdirs(const std::string& path);
std::vector<std::string> list(const std::string& dir);   // só nomes de arquivos

struct File;
// create=true: cria (apagando o que houver em path) já com o tamanho final.
// Em cartão FAT32, arquivo de 4 GB ou mais vira "arquivo grande" do próprio Horizon.
File* open(const std::string& path, int64_t size, bool create, std::string& err);
bool write(File*, int64_t off, const void* p, size_t n, std::string& err);
int64_t read(File*, int64_t off, void* p, size_t n);
bool flush(File*);
void close(File*);
bool remove(const std::string& path);
bool rename(const std::string& from, const std::string& to);
int64_t freeSpace();

int64_t nowMs();
void sleepMs(int ms);
void threadRole(int role);        // 0 = rede, 1 = gravação
std::string hardwareError();      // texto do último erro do sistema

// SHA-256 com estado que pode ser salvo e continuado
struct Sha { alignas(16) uint8_t state[512]; };
size_t shaSize();                 // quantos bytes de state valem
void shaInit(Sha&);
void shaUpdate(Sha&, const void*, size_t);
void shaFinal(Sha&, uint8_t out[32]);
}  // namespace plat

void logf(const char* fmt, ...);  // escreve em /switch/ponte/ponte.log
