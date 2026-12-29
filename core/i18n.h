// Idiomas. A chave é o próprio texto em português; sem tradução, sai em português.
#pragma once
#include "util.h"
enum Lang { L_PT, L_EN, L_ES, L_JA, L_ZH, L_COUNT };
extern std::atomic<int> g_lang;
const char* T(const char* pt);
inline std::string T(const std::string& pt) { return T(pt.c_str()); }
template <class... A> std::string tr(const char* pt, A... a) { return fmt(T(pt), a...); }
extern const char* const LangName[L_COUNT];
extern const char* const LangCode[L_COUNT];
