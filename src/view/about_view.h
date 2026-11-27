#pragma once
#include <windows.h>
#include <windowsx.h>
#include "../core/str.h"
#include "../core/win_dpi.h"
#include "../core/gfx.h"
#include "../model/settings_model.h"
#include "theme.h"
#include "actions.h"

namespace view {

class AboutDialogView {
public:
    static constexpr const wchar_t* kClassName = L"VN_LunarCalendarAbout";
    static constexpr int kAppIconResId = 1;
    static constexpr double kW = 468.0, kH = 492.0, kPad = 16.0, kHdrH = 44.0;

    static constexpr int HIT_NONE = -1;
    static constexpr int HIT_CLOSE = 1;
    static constexpr int HIT_COPY = 2;
    static constexpr int HIT_UPDATE = 3;
    static constexpr int HIT_OK = 4;
    static constexpr int HIT_BRAND_LINK = 5;

    ~AboutDialogView() { Destroy(); }

    void Bind(HINSTANCE inst, HWND owner, const Theme* theme, const core::FontPrefs* fonts, IAppActions* actions) {
        inst_ = inst;
        owner_ = owner;
        theme_ = theme;
        fonts_ = fonts;
        actions_ = actions;
    }

    static bool RegisterWindowClass(HINSTANCE inst, HICON icon, HCURSOR arrow) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = StaticProc;
        wc.hInstance = inst;
        wc.hIcon = icon;
        wc.hCursor = arrow;
        wc.lpszClassName = kClassName;
        return RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }

    HWND Hwnd() const { return hwnd_; }

    void Show() {
        if (hwnd_ && IsWindow(hwnd_)) {
            SetForegroundWindow(hwnd_);
            return;
        }
        hover_ = HIT_NONE;
        tracking_ = false;
        copied_ = false;

        int x = 0, y = 0, w = 0, h = 0;
        core::CenterRectOnCursorMonitor(kW, kH, x, y, w, h, scale_);

        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName,
                                L"Giới thiệu - VN Lunar Calendar", WS_POPUP, x, y, w, h,
                                owner_, nullptr, inst_, this);
        if (hwnd_) {
            ShowWindow(hwnd_, SW_SHOW);
            SetForegroundWindow(hwnd_);
        }
    }

    void RefreshTheme() {
        if (!hwnd_ || !IsWindow(hwnd_) || !theme_) return;
        core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void Destroy() {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        ReleaseRes();
    }

private:
    static constexpr const wchar_t* kAuthorPrefix = L"Tác giả: Phước Tiến   \u2022   Phát hành bởi ";
    static constexpr const wchar_t* kBrandLabel = L"MuaSimSoDep.Com";

    int D(double v) const { return static_cast<int>(v * scale_ + 0.5); }
    RECT R(double x, double y, double w, double h) const { return {D(x), D(y), D(x + w), D(y + h)}; }

    RECT CloseRc() const { return R(kW - 38.0, 8.0, 30.0, 28.0); }
    RECT CopyBtnRc() const { return R(kPad, kH - 50.0, 146.0, 34.0); }
    RECT UpdateBtnRc() const { return R(kPad + 154.0, kH - 50.0, 144.0, 34.0); }
    RECT OkBtnRc() const { return R(kW - kPad - 96.0, kH - 50.0, 96.0, 34.0); }

    void ReleaseRes() {
        HFONT* fs[] = {&fHdr_, &fAppTitle_, &fSemi_, &fSemiUnderline_, &fText_, &fSub_, &fBtn_};
        for (HFONT* f : fs) { if (*f) { DeleteObject(*f); *f = nullptr; } }
        if (heroIcon_) { DestroyIcon(heroIcon_); heroIcon_ = nullptr; }
    }

    void MeasureBrandLinkRect() {
        brandLinkRc_ = R(kPad + 220.0, 377.0, 130.0, 20.0);
        if (!fSemi_) return;
        HDC dc = GetDC(nullptr);
        if (!dc) return;
        HGDIOBJ oldF = SelectObject(dc, fSemi_);
        SIZE pfxSz{}, brandSz{};
        GetTextExtentPoint32W(dc, kAuthorPrefix, static_cast<int>(wcslen(kAuthorPrefix)), &pfxSz);
        GetTextExtentPoint32W(dc, kBrandLabel, static_cast<int>(wcslen(kBrandLabel)), &brandSz);
        SelectObject(dc, oldF);
        ReleaseDC(nullptr, dc);

        int x0 = D(kPad + 14.0);
        int maxR = D(kW - kPad - 14.0);
        int left = x0 + pfxSz.cx;
        int right = left + brandSz.cx;
        if (right > maxR) right = maxR;
        if (left < right) {
            brandLinkRc_ = {left, D(377.0), right, D(397.0)};
        }
    }

    void CreateRes() {
        ReleaseRes();
        if (!fonts_) return;
        auto mk = [&](double dip, int wt, BOOL underline = FALSE) {
            return CreateFontW(-D(dip), 0, 0, 0, wt, FALSE, underline, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, fonts_->ui);
        };
        fHdr_ = mk(14.5, FW_SEMIBOLD);
        fAppTitle_ = mk(18.0, FW_BOLD);
        fSemi_ = mk(12.5, FW_SEMIBOLD);
        fSemiUnderline_ = mk(12.5, FW_SEMIBOLD, TRUE);
        fText_ = mk(12.5, FW_NORMAL);
        fSub_ = mk(11.5, FW_NORMAL);
        fBtn_ = mk(12.5, FW_SEMIBOLD);
        int icoSz = core::MaxI(32, D(40.0));
        heroIcon_ = static_cast<HICON>(
            LoadImageW(inst_, MAKEINTRESOURCEW(kAppIconResId), IMAGE_ICON, icoSz, icoSz, LR_DEFAULTCOLOR));
        MeasureBrandLinkRect();
    }

    int HitTest(int x, int y) const {
        POINT p{x, y};
        RECT r = CloseRc(); if (PtInRect(&r, p)) return HIT_CLOSE;
        if (PtInRect(&brandLinkRc_, p)) return HIT_BRAND_LINK;
        r = CopyBtnRc(); if (PtInRect(&r, p)) return HIT_COPY;
        r = UpdateBtnRc(); if (PtInRect(&r, p)) return HIT_UPDATE;
        r = OkBtnRc(); if (PtInRect(&r, p)) return HIT_OK;
        return HIT_NONE;
    }

    void Paint(HWND hwnd, HDC targetDC) {
        if (!theme_) return;
        RECT client{};
        GetClientRect(hwnd, &client);
        gfx::DoubleBuffer db(targetDC, client.right - client.left, client.bottom - client.top);
        if (!db.Valid()) return;
        HDC dc = db.Dc();

        const Theme& t = *theme_;
        float sc = static_cast<float>(scale_);
        gfx::FillRectSolid(dc, client, t.bg);
        SetBkMode(dc, TRANSPARENT);

        {
            gfx::Canvas cv(dc);

            gfx::FillRectSolid(dc, R(0, 0, kW, kHdrH), t.headerBg);
            gfx::FillRectSolid(dc, R(0, kHdrH, kW, 1.0), t.divider);
            gfx::DrawStr(dc, fHdr_, t.text, L"Giới thiệu", R(kPad, 0, kW - 64.0, kHdrH), DT_LEFT | DT_VCENTER);

            RECT xRc = CloseRc();
            bool xHov = (hover_ == HIT_CLOSE);
            if (xHov) cv.FillRoundRect(xRc, 6.0f * sc, t.exitHoverBg);
            cv.DrawCloseGlyph(xRc, xHov ? RGB(255, 255, 255) : t.subtext, 4.3f * sc, 1.5f * sc);

            RECT emblem = R(kPad, 58.0, 58.0, 58.0);
            cv.FillRoundRect(emblem, 14.0f * sc, t.cardBg);
            cv.DrawRoundRect(emblem, 14.0f * sc, t.cardBorder, 1.0f * sc);
            if (heroIcon_) {
                int isz = D(38.0);
                int ix = emblem.left + ((emblem.right - emblem.left) - isz) / 2;
                int iy = emblem.top + ((emblem.bottom - emblem.top) - isz) / 2;
                DrawIconEx(dc, ix, iy, heroIcon_, isz, isz, 0, nullptr, DI_NORMAL);
            }

            const wchar_t* titleText = L"VN Lunar Calendar";
            SIZE tsz{};
            {
                HGDIOBJ oldF = SelectObject(dc, fAppTitle_);
                GetTextExtentPoint32W(dc, titleText, static_cast<int>(wcslen(titleText)), &tsz);
                SelectObject(dc, oldF);
            }
            RECT titleRc = R(kPad + 70.0, 57.0, 210.0, 24.0);
            gfx::DrawStr(dc, fAppTitle_, t.text, titleText, titleRc, DT_LEFT | DT_VCENTER);

            RECT verRc{titleRc.left + tsz.cx + D(8.0), D(60.0), titleRc.left + tsz.cx + D(66.0), D(80.0)};
            cv.FillRoundRect(verRc, 10.0f * sc, t.accent, 38);
            gfx::DrawStr(dc, fSub_, t.link, model::kAppVersion, verRc, DT_CENTER | DT_VCENTER);

            gfx::DrawStr(dc, fText_, t.subtext, L"Lịch Âm Việt Nam cho đồng hồ Taskbar (Windows 10/11)",
                         R(kPad + 70.0, 82.0, kW - 2.0 * kPad - 70.0, 18.0), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            gfx::DrawStr(dc, fSub_, t.link, L"Thuần C++17 / Win32  \u2022  Siêu nhẹ  \u2022  Không cần mạng",
                         R(kPad + 70.0, 101.0, kW - 2.0 * kPad - 70.0, 17.0), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

            RECT card1 = R(kPad, 128.0, kW - 2.0 * kPad, 230.0);
            cv.FillRoundRect(card1, 10.0f * sc, t.cardBg);
            cv.DrawRoundRect(card1, 10.0f * sc, t.cardBorder, 1.0f * sc);

            gfx::DrawWrapStr(dc, fText_, t.text,
                             L"VN Lunar Calendar thay thế khay lịch mặc định khi bấm đồng hồ taskbar, "
                             L"tự đồng bộ giao diện Sáng/Tối và màu nhấn Windows giúp bạn tra cứu âm lịch "
                             L"nhanh chóng, chuẩn xác và hoàn toàn miễn phí.",
                             R(kPad + 14.0, 138.0, kW - 2.0 * kPad - 28.0, 56.0), DT_LEFT);

            gfx::FillRectSolid(dc, R(kPad + 14.0, 198.0, kW - 2.0 * kPad - 28.0, 1.0), t.divider);

            struct FeatureRow { COLORREF dot; const wchar_t* head; const wchar_t* desc; };
            const FeatureRow kFeats[4] = {
                {t.link, L"Âm lịch Việt Nam (1950\u20132150)",
                         L"Thuật toán Hồ Ngọc Đức (UTC+7), đầy đủ Can Chi và tháng nhuận."},
                {t.red,  L"Ngày lễ, Đêm Giao thừa & 24 Tiết khí",
                         L"Đếm ngược Tết, tính 24 Tiết khí, Ngày & Giờ Hoàng Đạo."},
                {t.gold, L"Đổi ngày Âm \u2194 Dương & Quản lý sự kiện",
                         L"Thêm/sửa/xóa, sao lưu ngày giỗ/sinh nhật; nhắc trước 1/3/7 ngày."},
                {t.teal, L"Chuẩn Windows 11, Phím tắt & Icon khay động",
                         L"Dò đồng hồ UI Automation, điều hướng bàn phím & số ngày âm."},
            };

            for (int i = 0; i < 4; ++i) {
                double ry = 207.0 + i * 36.0;
                cv.FillCircle(static_cast<float>(D(kPad + 20.0)), static_cast<float>(D(ry + 10.0)), 3.2f * sc, kFeats[i].dot);
                gfx::DrawStr(dc, fSemi_, t.text, kFeats[i].head,
                             R(kPad + 32.0, ry, kW - 2.0 * kPad - 46.0, 18.0), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
                gfx::DrawStr(dc, fSub_, t.subtext, kFeats[i].desc,
                             R(kPad + 32.0, ry + 17.0, kW - 2.0 * kPad - 46.0, 16.0), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            }

            RECT card2 = R(kPad, 368.0, kW - 2.0 * kPad, 60.0);
            cv.FillRoundRect(card2, 10.0f * sc, t.cardBg);
            cv.DrawRoundRect(card2, 10.0f * sc, t.cardBorder, 1.0f * sc);

            RECT prefixRc{D(kPad + 14.0), D(377.0), brandLinkRc_.left, D(397.0)};
            gfx::DrawStr(dc, fSemi_, t.text, kAuthorPrefix, prefixRc, DT_LEFT | DT_VCENTER);

            bool brandHov = (hover_ == HIT_BRAND_LINK);
            COLORREF brandCol = brandHov ? gfx::Blend(t.link, t.text, 55) : t.link;
            gfx::DrawStr(dc, brandHov ? fSemiUnderline_ : fSemi_, brandCol, kBrandLabel,
                         brandLinkRc_, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

            core::Str copyLine;
            copyLine.A(L"\u00A9 2026 MuaSimSoDep.Com. All rights reserved.  \u2022  Phiên bản ").A(model::kAppVersion);
            gfx::DrawStr(dc, fSub_, t.subtext, copyLine.s,
                         R(kPad + 14.0, 399.0, kW - 2.0 * kPad - 28.0, 18.0), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

            RECT bCopy = CopyBtnRc(), bUpd = UpdateBtnRc(), bOk = OkBtnRc();
            cv.FillRoundRect(bCopy, 8.0f * sc, copied_ ? t.accent : (hover_ == HIT_COPY ? t.hover : t.cardBg));
            if (!copied_) cv.DrawRoundRect(bCopy, 8.0f * sc, hover_ == HIT_COPY ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fBtn_, copied_ ? gfx::ContrastText(t.accent) : t.text,
                         copied_ ? L"Đã sao chép!" : L"Sao chép thông tin", bCopy, DT_CENTER | DT_VCENTER);

            bool updHov = (hover_ == HIT_UPDATE);
            cv.FillRoundRect(bUpd, 8.0f * sc, updHov ? t.hover : t.cardBg);
            cv.DrawRoundRect(bUpd, 8.0f * sc, updHov ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fBtn_, t.link, L"Kiểm tra bản mới", bUpd, DT_CENTER | DT_VCENTER);

            COLORREF okBg = (hover_ == HIT_OK) ? gfx::Blend(t.accent, RGB(255, 255, 255), 26) : t.accent;
            cv.FillRoundRect(bOk, 8.0f * sc, okBg);
            gfx::DrawStr(dc, fBtn_, gfx::ContrastText(okBg), L"Đóng", bOk, DT_CENTER | DT_VCENTER);
        }

        gfx::FrameRect1px(dc, client, t.border);
    }

    LRESULT HandleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CREATE:
                CreateRes();
                if (theme_) core::ApplyDwmStyle(hwnd, theme_->dark, theme_->border);
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(hwnd, &ps);
                Paint(hwnd, dc);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_MOUSEMOVE: {
                if (!tracking_) {
                    TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                    TrackMouseEvent(&tme);
                    tracking_ = true;
                }
                int h = HitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (h != hover_) { hover_ = h; InvalidateRect(hwnd, nullptr, FALSE); }
                return 0;
            }
            case WM_MOUSELEAVE:
                tracking_ = false;
                if (hover_ != HIT_NONE) { hover_ = HIT_NONE; InvalidateRect(hwnd, nullptr, FALSE); }
                return 0;
            case WM_SETCURSOR:
                if (LOWORD(lp) == HTCLIENT && hover_ != HIT_NONE) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
                break;
            case WM_LBUTTONUP: {
                int h = HitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (h == HIT_CLOSE || h == HIT_OK) { DestroyWindow(hwnd); return 0; }
                if (h == HIT_BRAND_LINK) {
                    if (actions_) actions_->OnOpenUrl(model::kHomepageUrl);
                    return 0;
                }
                if (h == HIT_UPDATE) {
                    if (actions_) actions_->OnOpenUrl(model::kReleasesUrl);
                    return 0;
                }
                if (h == HIT_COPY) {
                    core::LongStr info;
                    info.A(L"VN Lunar Calendar ").A(model::kAppVersion)
                        .A(L" - Lịch Âm Việt Nam cho đồng hồ Taskbar (Windows 10/11)\r\n")
                        .A(L"Tính năng: Âm lịch 1950-2150 (Hồ Ngọc Đức), Can Chi, Đêm Giao thừa, 24 Tiết khí, ")
                        .A(L"Ngày & Giờ Hoàng Đạo, Đổi ngày Âm <-> Dương, Quản lý sự kiện cá nhân (events.txt), ")
                        .A(L"nhắc trước 1/3/7 ngày, điều hướng phím mũi tên, UI Automation Win11 và icon khay số ngày âm.\r\n")
                        .A(L"Tác giả: Phước Tiến - \u00A9 2026 MuaSimSoDep.Com. All rights reserved. (")
                        .A(model::kHomepageUrl).C(L')');
                    core::CopyTextToClipboard(hwnd, info.s);
                    copied_ = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_NCHITTEST: {
                LRESULT hit = DefWindowProcW(hwnd, msg, wp, lp);
                if (hit == HTCLIENT) {
                    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                    ScreenToClient(hwnd, &pt);
                    if (pt.y < D(kHdrH) && pt.x < D(kW - 44.0)) return HTCAPTION;
                }
                return hit;
            }
            case WM_DPICHANGED: {
                UINT dpi = HIWORD(wp);
                scale_ = (dpi ? dpi : 96) / 96.0;
                CreateRes();
                const RECT* sug = reinterpret_cast<const RECT*>(lp);
                SetWindowPos(hwnd, nullptr, sug->left, sug->top, D(kW), D(kH), SWP_NOZORDER | SWP_NOACTIVATE);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE || wp == VK_RETURN) DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                hwnd_ = nullptr;
                ReleaseRes();
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK StaticProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        auto* self = reinterpret_cast<AboutDialogView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->HandleMsg(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE inst_ = nullptr;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    const Theme* theme_ = nullptr;
    const core::FontPrefs* fonts_ = nullptr;
    IAppActions* actions_ = nullptr;

    double scale_ = 1.0;
    int hover_ = HIT_NONE;
    bool tracking_ = false;
    bool copied_ = false;
    RECT brandLinkRc_{};
    HICON heroIcon_ = nullptr;
    HFONT fHdr_ = nullptr, fAppTitle_ = nullptr, fSemi_ = nullptr, fSemiUnderline_ = nullptr;
    HFONT fText_ = nullptr, fSub_ = nullptr, fBtn_ = nullptr;
};

}
