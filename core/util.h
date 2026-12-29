#pragma once
#include <atomic>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <stdexcept>
#include <string>

struct Cancelled {};                                              // o usuário parou
struct NetError : std::runtime_error { using runtime_error::runtime_error; };   // tenta de novo
struct Refused : std::runtime_error { using runtime_error::runtime_error; };    // o PC respondeu "não"
struct Fatal : std::runtime_error { using runtime_error::runtime_error; };      // não adianta insistir
struct GaveUp : Fatal { using Fatal::Fatal; };                                  // o PC recusou várias vezes; dá para continuar depois

std::string fmt(const char* f, ...);
std::string human(double bytes);
std::string baseName(const std::string& p);
std::string lower(std::string s);
bool endsWith(const std::string& s, const std::string& e);
bool startsWith(const std::string& s, const std::string& e);
uint32_t crcUpdate(uint32_t crc, const void* p, size_t n);        // igual ao crc32() da zlib, mais rápido no Switch
