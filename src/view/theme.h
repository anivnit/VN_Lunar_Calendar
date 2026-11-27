#pragma once
#include <windows.h>
#include "../core/gfx.h"

namespace view {

struct Theme {
    bool dark = true;
    COLORREF accent = RGB(0, 120, 215);

    COLORREF bg, headerBg, cardBg, cardBorder, divider, hover, pillBg, border;
    COLORREF inputBg, inputBorder;
    COLORREF text, subtext, dim, lunar, lunarDim;
    COLORREF weekend, red, gold, teal, emerald, link;
    COLORREF toggleOffBg, toggleOffBorder, toggleOffKnob;
    COLORREF exitHoverBg;

    void LoadFromSystem() {
        DWORD light = 0, size = sizeof(light);
        dark = true;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                         L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) == ERROR_SUCCESS) {
            dark = (light == 0);
        }
        DWORD acc = 0;
        size = sizeof(acc);
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD,
                         nullptr, &acc, &size) == ERROR_SUCCESS) {
            accent = RGB(acc & 0xFF, (acc >> 8) & 0xFF, (acc >> 16) & 0xFF);
        } else {
            accent = RGB(0, 120, 215);
        }
        RebuildPalette();
    }

    void RebuildPalette() {
        if (dark) {
            bg = RGB(30, 30, 33);
            headerBg = RGB(37, 37, 41);
            cardBg = RGB(40, 40, 45);
            cardBorder = RGB(60, 60, 66);
            divider = RGB(52, 52, 58);
            hover = RGB(52, 52, 58);
            pillBg = RGB(48, 48, 54);
            border = RGB(66, 66, 72);
            inputBg = RGB(48, 48, 54);
            inputBorder = RGB(82, 84, 92);
            text = RGB(246, 246, 248);
            subtext = RGB(178, 180, 188);
            dim = RGB(104, 106, 114);
            lunar = RGB(166, 168, 178);
            lunarDim = RGB(86, 88, 96);
            weekend = RGB(240, 146, 146);
            red = RGB(255, 110, 110);
            gold = RGB(245, 190, 66);
            teal = RGB(92, 208, 188);
            emerald = RGB(82, 206, 134);
            link = gfx::HarmonizeAccent(accent, true);
            toggleOffBg = RGB(46, 46, 52);
            toggleOffBorder = RGB(130, 132, 142);
            toggleOffKnob = RGB(196, 198, 206);
            exitHoverBg = RGB(196, 43, 28);
        } else {
            bg = RGB(245, 246, 248);
            headerBg = RGB(251, 252, 254);
            cardBg = RGB(255, 255, 255);
            cardBorder = RGB(222, 224, 230);
            divider = RGB(226, 228, 234);
            hover = RGB(232, 235, 240);
            pillBg = RGB(236, 238, 243);
            border = RGB(206, 208, 216);
            inputBg = RGB(255, 255, 255);
            inputBorder = RGB(192, 196, 206);
            text = RGB(24, 24, 28);
            subtext = RGB(94, 96, 106);
            dim = RGB(158, 160, 170);
            lunar = RGB(108, 110, 120);
            lunarDim = RGB(176, 178, 186);
            weekend = RGB(196, 58, 58);
            red = RGB(206, 36, 36);
            gold = RGB(206, 118, 8);
            teal = RGB(12, 138, 124);
            emerald = RGB(18, 138, 76);
            link = gfx::HarmonizeAccent(accent, false);
            toggleOffBg = RGB(238, 240, 244);
            toggleOffBorder = RGB(138, 142, 152);
            toggleOffKnob = RGB(96, 100, 110);
            exitHoverBg = RGB(196, 43, 28);
        }
    }
};

}
