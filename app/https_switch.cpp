// Baixa por HTTPS com o certificado conferido pelo próprio console.
#include "../core/plat.h"
#include "../core/update.h"
#include <curl/curl.h>
struct Sink { std::string* out; size_t max; Shared* sh; };
static size_t put(char* p, size_t a, size_t n, void* u) { auto s = (Sink*)u; n *= a; if (s->out->size() + n > s->max) return 0; s->out->append(p, n); return n; }
static int tick(void* u, curl_off_t, curl_off_t, curl_off_t, curl_off_t) { return ((Sink*)u)->sh->cancel ? 1 : 0; }
bool httpsGet(const std::string& url, std::string& out, size_t max, Shared& sh) {
    CURL* c = curl_easy_init(); if (!c) return false;
    out.clear(); Sink s{&out, max, &sh}; long code = 0; char err[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Ponte/" PONTE_VERSION);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 500L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 12L);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, err);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, put); curl_easy_setopt(c, CURLOPT_WRITEDATA, &s);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, tick); curl_easy_setopt(c, CURLOPT_XFERINFODATA, &s);
    CURLcode r = curl_easy_perform(c); curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code); curl_easy_cleanup(c);
    if (r != CURLE_OK || code != 200) { if (!sh.cancel) logf("Atualização: %s (%d, resposta %ld).", err[0] ? err : curl_easy_strerror(r), (int)r, code); return false; }
    return true;
}
