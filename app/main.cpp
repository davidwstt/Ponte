#include "ui.h"
#include "../core/i18n.h"
#include <cstring>
#include <switch.h>
#include <curl/curl.h>
bool httpsGet(const std::string&, std::string&, size_t, Shared&);
// o arquivo deste app no SD ("" se não der para saber)
static std::string selfPath(int n, char** a) {
    std::string s = n > 0 && a && a[0] ? a[0] : "";
    if (startsWith(s, "sdmc:")) s.erase(0, 5);
    for (const std::string& p : {s, std::string("/switch/ponte/ponte.nro"), std::string("/switch/ponte.nro")}) if (startsWith(p, "/") && endsWith(lower(p), ".nro") && plat::stat(p).exists) return p;
    return "";
}
int main(int argc, char** argv) {
    appletLockExit();                                        // fechar pelo HOME: dá tempo de guardar o ponto
    // {envio, recepção, máximo de envio, máximo de recepção, udp, udp, folga, sessões}: 4 conexões baixando juntas, cada uma com sua sessão
    static const SocketInitConfig net = {0x8000, 0x100000, 0x20000, 0x200000, 0x2400, 0xA500, 8, 8, BsdServiceType_User};
    static const SocketInitConfig less = {0x8000, 0x80000, 0x20000, 0x200000, 0x2400, 0xA500, 4, 6, BsdServiceType_User};
    bool netOk = R_SUCCEEDED(socketInitialize(&net)) || R_SUCCEEDED(socketInitialize(&less)) || R_SUCCEEDED(socketInitializeDefault());
    curl_global_init(CURL_GLOBAL_DEFAULT);
    nifmInitialize(NifmServiceType_User);
    plInitialize(PlServiceType_User);
    Canvas c;
    auto fonts = [&c] {
        auto get = [](PlSharedFontType t) -> const void* { PlFontData f{}; return R_SUCCEEDED(plGetSharedFontByType(&f, t)) ? f.address : nullptr; };
        const void *a = get(PlSharedFontType_Standard), *z = get(PlSharedFontType_ChineseSimplified), *x = get(PlSharedFontType_ExtChineseSimplified);
        if (g_lang == L_ZH) c.fonts({z, x, a}); else c.fonts({a, z, x});
    };
    if (R_SUCCEEDED(setInitialize())) {                      // começa no idioma do console
        u64 code = 0; SetLanguage l = SetLanguage_ENUS; int g = L_EN;
        if (R_SUCCEEDED(setGetSystemLanguage(&code)) && R_SUCCEEDED(setMakeLanguage(code, &l)))
            switch (l) {
            case SetLanguage_PT: case SetLanguage_PTBR: g = L_PT; break;
            case SetLanguage_ES: case SetLanguage_ES419: g = L_ES; break;
            case SetLanguage_JA: g = L_JA; break;
            case SetLanguage_ZHCN: case SetLanguage_ZHTW: case SetLanguage_ZHHANS: case SetLanguage_ZHHANT: g = L_ZH; break;
            default: break;
            }
        g_lang = g; setExit();
    }
    padConfigureInput(1, HidNpadStyleSet_NpadStandard); PadState pad; padInitializeDefault(&pad); PadRepeater rep; padRepeaterInitialize(&rep, 18, 4);
    Framebuffer fb; framebufferCreate(&fb, nwindowGetDefault(), Canvas::W, Canvas::H, PIXEL_FORMAT_RGBA_8888, 2); framebufferMakeLinear(&fb);
    logf("Ponte " PONTE_VERSION ", por Davidwstt (youtube.com/@Davidwstt), aberta. Sistema %u.%u.%u%s", HOSVER_MAJOR(hosversionGet()), HOSVER_MINOR(hosversionGet()), HOSVER_MICRO(hosversionGet()), netOk ? "" : ". REDE NÃO ABRIU");
    {
        App app; fonts(); app.langChanged = fonts; const std::string self = selfPath(argc, argv);
        app.signal = [] { NifmInternetConnectionType t; u32 s = 0; NifmInternetConnectionStatus st; if (R_FAILED(nifmGetInternetConnectionStatus(&t, &s, &st))) return -2; return t == NifmInternetConnectionType_WiFi ? (int)s : -1; };
        app.https = httpsGet; app.self = self; if (netOk) app.lookForUpdate();
        app.keyboard = [](const std::string& title, std::string& text) {
            SwkbdConfig k; char out[128] = {}; if (R_FAILED(swkbdCreate(&k, 0))) return false;
            swkbdConfigMakePresetDefault(&k); swkbdConfigSetHeaderText(&k, title.c_str()); swkbdConfigSetInitialText(&k, text.c_str()); swkbdConfigSetStringLenMax(&k, 100);
            bool ok = R_SUCCEEDED(swkbdShow(&k, out, sizeof out)); swkbdClose(&k); if (ok) text = out; return ok;
        };
        app.awake = [](bool on) {
            appletSetMediaPlaybackState(on); appletSetAutoSleepDisabled(on);
            appletSetCpuBoostMode(on ? ApmCpuBoostMode_FastLoad : ApmCpuBoostMode_Normal);
        };
        int frame = 0;
        while (appletMainLoop()) {
            padUpdate(&pad); u64 down = padGetButtonsDown(&pad), held = padGetButtons(&pad);
            const u64 Up = HidNpadButton_AnyUp, Dn = HidNpadButton_AnyDown; padRepeaterUpdate(&rep, held & (Up | Dn)); u64 r = padRepeaterGetButtons(&rep) | (down & (Up | Dn));
            u32 k = 0; auto m = [&](u64 b, u64 bit, u32 v) { if (b & bit) k |= v; };
            m(down, HidNpadButton_A, K_A); m(down, HidNpadButton_B, K_B); m(down, HidNpadButton_X, K_X); m(down, HidNpadButton_Y, K_Y); m(down, HidNpadButton_Plus, K_PLUS); m(down, HidNpadButton_Minus, K_MINUS);
            m(down, HidNpadButton_ZL, K_LANG); m(down, HidNpadButton_ZR, K_EYE); m(down, HidNpadButton_L, K_L); m(down, HidNpadButton_R, K_R); m(r, Up, K_UP); m(r, Dn, K_DOWN);
            if (!app.update(k)) break;
            if (k || frame++ % 12 == 0) {                    // redesenha quando muda, ou 5 vezes por segundo
                app.draw(c); u32 stride; auto p = (u8*)framebufferBegin(&fb, &stride);
                for (int y = 0; y < Canvas::H; y++) memcpy(p + y * stride, &c.px[y * Canvas::W], Canvas::W * 4);
                framebufferEnd(&fb);
            } else svcSleepThread(16666667);
        }
        if (app.relaunch && envHasNextLoad()) { std::string p = "sdmc:" + self, q = "\"" + p + "\""; envSetNextLoad(p.c_str(), q.c_str()); }
        app.requestStop(); appletSetMediaPlaybackState(false); appletSetAutoSleepDisabled(false); appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    }
    logf("Ponte fechada.");
    framebufferClose(&fb); plExit(); nifmExit(); curl_global_cleanup(); socketExit(); appletUnlockExit();
    return 0;
}
