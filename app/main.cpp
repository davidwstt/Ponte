#include "ui.h"
#include "../core/i18n.h"
#include <cstring>
#include <switch.h>
int main() {
    appletLockExit();                                        // fechar pelo HOME: dá tempo de guardar o ponto
    static const SocketInitConfig net = {0x8000, 0x80000, 0x20000, 0x200000, 0x2400, 0xA500, 4, 3, BsdServiceType_User};
    bool netOk = R_SUCCEEDED(socketInitialize(&net)) || R_SUCCEEDED(socketInitializeDefault());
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
    logf("Ponte 1.2, por Davidwstt (youtube.com/@Davidwstt), aberta. Sistema %u.%u.%u%s", HOSVER_MAJOR(hosversionGet()), HOSVER_MINOR(hosversionGet()), HOSVER_MICRO(hosversionGet()), netOk ? "" : ". REDE NÃO ABRIU");
    {
        App app; fonts(); app.langChanged = fonts;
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
            m(down, HidNpadButton_ZL, K_LANG); m(down, HidNpadButton_L, K_L); m(down, HidNpadButton_R, K_R); m(r, Up, K_UP); m(r, Dn, K_DOWN);
            if (!app.update(k)) break;
            if (k || frame++ % 12 == 0) {                    // redesenha quando muda, ou 5 vezes por segundo
                app.draw(c); u32 stride; auto p = (u8*)framebufferBegin(&fb, &stride);
                for (int y = 0; y < Canvas::H; y++) memcpy(p + y * stride, &c.px[y * Canvas::W], Canvas::W * 4);
                framebufferEnd(&fb);
            } else svcSleepThread(16666667);
        }
        app.requestStop(); appletSetMediaPlaybackState(false); appletSetAutoSleepDisabled(false); appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    }
    logf("Ponte fechada.");
    framebufferClose(&fb); plExit(); socketExit(); appletUnlockExit();
    return 0;
}
