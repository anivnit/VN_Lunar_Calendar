#pragma once
#include <windows.h>
#include <shellapi.h>
#include <cmath>
#include "../core/str.h"
#include "../core/win_dpi.h"
#include "../core/gfx.h"
#include "../model/calendar_model.h"
#include "theme.h"

namespace view {

class TrayIconView {
public:
    static constexpr int kAppIconResId = 1;

    ~TrayIconView() { Destroy(); }

    void Init(HINSTANCE inst, HWND ownerHwnd, UINT callbackMsg) {
        inst_ = inst;
        owner_ = ownerHwnd;
        callbackMsg_ = callbackMsg;
    }

    void Update(const model::CalendarModel& cal, const model::AppSettings& cfg,
                const Theme& theme, const core::FontPrefs& fonts, bool add) {
        if (!cfg.trayEnabled || !owner_) return;
        const auto& l = cal.TodayLunar();

        core::Str tip;
        tip.A(L"Âm lịch ");
        model::CalendarModel::FormatLunarFull(l, tip);
        tip.C(L' ');
        model::CalendarModel::FormatCanChiYear(l.year, tip);
        const auto* fest = model::lunar::FindLunarFestival(l.day, l.month, l.leap, cal.TodayIsEve());
        if (fest) tip.A(L" \u2022 ").A(fest->name);

        HICON newIcon = nullptr;
        if (cfg.dynamicTrayIcon) {
            bool hl = (l.day == 1 || l.day == 15 || (fest && fest->redSolar));
            newIcon = CreateDynamicLunarIcon(l.day, hl, theme.dark, fonts.ui);
        }
        if (!newIcon) {
            int sz = core::SmallIconSizeForDpi(PrimaryTaskbarDpi());
            newIcon = static_cast<HICON>(
                LoadImageW(inst_, MAKEINTRESOURCEW(kAppIconResId), IMAGE_ICON, sz, sz, LR_DEFAULTCOLOR));
        }

        if (icon_) DestroyIcon(icon_);
        icon_ = newIcon;

        nid_.cbSize = sizeof(nid_);
        nid_.hWnd = owner_;
        nid_.uID = 1;
        nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid_.uCallbackMessage = callbackMsg_;
        nid_.hIcon = icon_;
        core::CopyWStr(nid_.szTip, 128, tip.s);
        if (!Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &nid_) && !add) {
            Shell_NotifyIconW(NIM_ADD, &nid_);
        }
        added_ = true;
    }

    void Remove() {
        if (added_ && owner_) {
            Shell_NotifyIconW(NIM_DELETE, &nid_);
            added_ = false;
        }
    }

    void ShowBalloon(const wchar_t* title, const wchar_t* body) {
        if (!added_ || !owner_) return;
        NOTIFYICONDATAW info = nid_;
        info.uFlags = NIF_INFO;
        info.dwInfoFlags = NIIF_INFO;
        core::CopyWStr(info.szInfoTitle, 64, title);
        core::CopyWStr(info.szInfo, 256, body);
        Shell_NotifyIconW(NIM_MODIFY, &info);
    }

    void Destroy() {
        Remove();
        if (icon_) { DestroyIcon(icon_); icon_ = nullptr; }
    }

private:
    static UINT PrimaryTaskbarDpi() {
        HWND tb = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (tb) {
            RECT r{};
            if (GetWindowRect(tb, &r)) return core::DpiOfRect(&r);
        }
        return 96;
    }

    static HICON CreateDynamicLunarIcon(int lunarDay, bool highlight, bool dark, const wchar_t* uiFontFace) {
        int sz = core::SmallIconSizeForDpi(PrimaryTaskbarDpi());

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = sz;
        bmi.bmiHeader.biHeight = -sz;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP colorBmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HBITMAP maskBmp = CreateBitmap(sz, sz, 1, 1, nullptr);
        ReleaseDC(nullptr, screen);

        if (!dc || !colorBmp || !maskBmp || !bits) {
            if (dc) DeleteDC(dc);
            if (colorBmp) DeleteObject(colorBmp);
            if (maskBmp) DeleteObject(maskBmp);
            return nullptr;
        }

        HGDIOBJ oldBmp = SelectObject(dc, colorBmp);
        memset(bits, 0, static_cast<size_t>(sz) * sz * 4);

        COLORREF tileBg = highlight ? RGB(212, 42, 42) : (dark ? RGB(40, 42, 48) : RGB(252, 252, 254));
        COLORREF tileBorder = highlight ? RGB(238, 86, 86) : (dark ? RGB(150, 154, 166) : RGB(68, 72, 82));
        COLORREF numCol = highlight ? RGB(255, 255, 255) : (dark ? RGB(250, 250, 252) : RGB(20, 22, 28));

        RECT rc{0, 0, sz, sz};
        float rad = sz * 0.22f;
        gfx::FillRectSolid(dc, rc, tileBg);
        {
            gfx::Canvas cv(dc);
            cv.DrawRoundRect(rc, rad, tileBorder, sz >= 24 ? 1.5f : 1.0f);
        }

        int fontH = (lunarDay >= 10) ? static_cast<int>(sz * 0.68f + 0.5f) : static_cast<int>(sz * 0.74f + 0.5f);
        HFONT f = CreateFontW(-fontH, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                              DEFAULT_PITCH | FF_DONTCARE, uiFontFace);
        if (f) {
            HGDIOBJ oldF = SelectObject(dc, f);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, numCol);
            core::Str num;
            num.N(lunarDay);
            RECT tr{0, 0, sz, sz};
            DrawTextW(dc, num.s, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, oldF);
            DeleteObject(f);
        }

        auto* px = static_cast<DWORD*>(bits);
        float half = sz * 0.5f;
        float boxHalf = half - rad;
        for (int y = 0; y < sz; ++y) {
            float dy = std::fabs((y + 0.5f) - half) - boxHalf;
            if (dy < 0.0f) dy = 0.0f;
            for (int x = 0; x < sz; ++x) {
                float dx = std::fabs((x + 0.5f) - half) - boxHalf;
                if (dx < 0.0f) dx = 0.0f;
                float dist = std::sqrt(dx * dx + dy * dy) - rad;
                BYTE alpha = 0;
                if (dist <= -0.5f) alpha = 255;
                else if (dist < 0.5f) alpha = static_cast<BYTE>((0.5f - dist) * 255.0f);
                DWORD& p = px[y * sz + x];
                if (alpha == 0) {
                    p = 0;
                } else {
                    BYTE b = static_cast<BYTE>(p & 0xFF);
                    BYTE g = static_cast<BYTE>((p >> 8) & 0xFF);
                    BYTE r = static_cast<BYTE>((p >> 16) & 0xFF);
                    if (alpha < 255) {
                        b = static_cast<BYTE>((b * alpha) / 255);
                        g = static_cast<BYTE>((g * alpha) / 255);
                        r = static_cast<BYTE>((r * alpha) / 255);
                    }
                    p = (static_cast<DWORD>(alpha) << 24) | (static_cast<DWORD>(r) << 16) |
                        (static_cast<DWORD>(g) << 8) | b;
                }
            }
        }

        SelectObject(dc, oldBmp);
        DeleteDC(dc);

        ICONINFO ii{};
        ii.fIcon = TRUE;
        ii.hbmMask = maskBmp;
        ii.hbmColor = colorBmp;
        HICON icon = CreateIconIndirect(&ii);
        DeleteObject(colorBmp);
        DeleteObject(maskBmp);
        return icon;
    }

    HINSTANCE inst_ = nullptr;
    HWND owner_ = nullptr;
    UINT callbackMsg_ = 0;
    NOTIFYICONDATAW nid_{};
    HICON icon_ = nullptr;
    bool added_ = false;
};

}
