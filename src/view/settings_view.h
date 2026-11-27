#pragma once
#include <windows.h>
#include <windowsx.h>
#include "../core/str.h"
#include "../core/win_dpi.h"
#include "../core/gfx.h"
#include "../model/settings_model.h"
#include "../model/event_store.h"
#include "theme.h"
#include "actions.h"

namespace view {
class SettingsView {
public:
    static constexpr const wchar_t* kClassName = L"VN_LunarCalendarSettings";
    static constexpr int kAppIconResId = 1;
    static constexpr int kSec1Rows = 8;
    static constexpr int kSec2Rows = 3;
    static constexpr int kTotalRows = kSec1Rows + kSec2Rows;

    static constexpr double kW = 412.0, kPad = 14.0, kHdrH = 42.0;
    static constexpr double kSec1Y = 48.0, kCard1Y = 64.0, kRowH = 36.0;
    static constexpr double kCard1H = kRowH * kSec1Rows;
    static constexpr double kSec2Y = kCard1Y + kCard1H + 8.0;
    static constexpr double kCard2Y = kSec2Y + 16.0, kCard2H = kRowH * kSec2Rows;
    static constexpr double kHintY = kCard2Y + kCard2H + 5.0;
    static constexpr double kBtnY = kHintY + 25.0, kBtnH = 32.0;
    static constexpr double kH = kBtnY + kBtnH + 11.0;

    static constexpr int HIT_NONE = -1;
    static constexpr int HIT_HIDE = 1;
    static constexpr int HIT_EXIT = 2;
    static constexpr int HIT_ABOUT = 3;
    static constexpr int HIT_ROW_BASE = 10;
    static constexpr int HIT_BTN_OPEN = 30;
    static constexpr int HIT_BTN_EVENTS = 31;
    static constexpr int HIT_BTN_HIDE = 32;
    static constexpr int HIT_BTN_RESET = 33;

    ~SettingsView() { Destroy(); }

    void Bind(HINSTANCE inst, HWND ownerHwnd, const model::AppSettings* cfg,
              const model::EventStore* events, const Theme* theme,
              const core::FontPrefs* fonts, IAppActions* actions) {
        inst_ = inst;
        owner_ = ownerHwnd;
        cfg_ = cfg;
        events_ = events;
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
        int x = 0, y = 0, w = 0, h = 0;
        core::CenterRectOnCursorMonitor(kW, kH, x, y, w, h, scale_);

        if (hwnd_ && IsWindow(hwnd_)) {
            CreateFonts();
            LoadAppIcon();
            if (theme_) core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
            SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW);
            SetForegroundWindow(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }

        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName,
                                L"VN Lunar Calendar - Cấu hình", WS_POPUP, x, y, w, h,
                                owner_, nullptr, inst_, this);
        if (hwnd_) {
            ShowWindow(hwnd_, SW_SHOW);
            SetForegroundWindow(hwnd_);
        }
    }

    void Refresh() {
        if (hwnd_ && IsWindow(hwnd_)) {
            if (theme_) core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void Destroy() {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        ReleaseFonts();
        if (appIcon_) { DestroyIcon(appIcon_); appIcon_ = nullptr; }
    }

private:
    int D(double v) const { return static_cast<int>(v * scale_ + 0.5); }
    RECT R(double x, double y, double w, double h) const { return {D(x), D(y), D(x + w), D(y + h)}; }

    RECT AboutBtnRc() const { return R(kW - 154.0, 9.0, 74.0, 24.0); }
    RECT HideBtnRc() const { return R(kW - 74.0, 8.0, 30.0, 26.0); }
    RECT ExitBtnRc() const { return R(kW - 40.0, 8.0, 30.0, 26.0); }

    RECT RowRc(int idx) const {
        return idx < kSec1Rows ? R(kPad, kCard1Y + idx * kRowH, kW - 2.0 * kPad, kRowH)
                               : R(kPad, kCard2Y + (idx - kSec1Rows) * kRowH, kW - 2.0 * kPad, kRowH);
    }
    RECT ToggleRc(int idx) const {
        double baseY = (idx < kSec1Rows) ? (kCard1Y + idx * kRowH) : (kCard2Y + (idx - kSec1Rows) * kRowH);
        return R(kW - kPad - 52.0, baseY + (kRowH - 20.0) * 0.5, 40.0, 20.0);
    }
    RECT LeadPillRc() const {
        double baseY = kCard1Y + 6 * kRowH;
        return R(kW - kPad - 96.0, baseY + (kRowH - 23.0) * 0.5, 86.0, 23.0);
    }
    RECT HotkeyPillRc() const {
        double baseY = kCard1Y + 7 * kRowH;
        return R(kW - kPad - 108.0, baseY + (kRowH - 23.0) * 0.5, 98.0, 23.0);
    }
    RECT ResetBtnRc() const { return R(kW - kPad - 74.0, kHintY - 1.0, 74.0, 21.0); }
    RECT BtnRc(int idx) const {
        double total = kW - 2.0 * kPad, gap = 8.0;
        double w0 = 96.0, w1 = 144.0, w2 = total - w0 - w1 - 2.0 * gap;
        if (idx == 0) return R(kPad, kBtnY, w0, kBtnH);
        if (idx == 1) return R(kPad + w0 + gap, kBtnY, w1, kBtnH);
        return R(kPad + w0 + w1 + 2.0 * gap, kBtnY, w2, kBtnH);
    }

    bool IsRowDisabled(int idx) const {
        if (!cfg_) return false;
        if ((idx == 3 || idx == 4 || idx == 5) && !cfg_->trayEnabled) return true;
        if (idx == 6 && (!cfg_->trayEnabled || !cfg_->remindersEnabled)) return true;
        return false;
    }

    void ReleaseFonts() {
        HFONT* all[] = {&fTitle_, &fSec_, &fText_, &fSub_, &fBtn_};
        for (HFONT* f : all) { if (*f) { DeleteObject(*f); *f = nullptr; } }
    }

    void LoadAppIcon() {
        if (appIcon_) { DestroyIcon(appIcon_); appIcon_ = nullptr; }
        int icoSz = core::MaxI(16, D(18.0));
        appIcon_ = static_cast<HICON>(
            LoadImageW(inst_, MAKEINTRESOURCEW(kAppIconResId), IMAGE_ICON, icoSz, icoSz, LR_DEFAULTCOLOR));
    }

    void CreateFonts() {
        ReleaseFonts();
        if (!fonts_) return;
        auto mk = [&](double dip, int weight) {
            return CreateFontW(-D(dip), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, fonts_->ui);
        };
        fTitle_ = mk(15.0, FW_SEMIBOLD);
        fSec_ = mk(11.5, FW_SEMIBOLD);
        fText_ = mk(13.0, FW_NORMAL);
        fSub_ = mk(11.5, FW_NORMAL);
        fBtn_ = mk(12.5, FW_SEMIBOLD);
    }

    int HitTest(int x, int y) const {
        POINT p{x, y};
        RECT r = AboutBtnRc(); if (PtInRect(&r, p)) return HIT_ABOUT;
        r = HideBtnRc(); if (PtInRect(&r, p)) return HIT_HIDE;
        r = ExitBtnRc(); if (PtInRect(&r, p)) return HIT_EXIT;
        for (int i = 0; i < kTotalRows; ++i) {
            r = RowRc(i);
            if (PtInRect(&r, p)) return HIT_ROW_BASE + i;
        }
        r = ResetBtnRc(); if (PtInRect(&r, p)) return HIT_BTN_RESET;
        for (int i = 0; i < 3; ++i) {
            r = BtnRc(i);
            if (PtInRect(&r, p)) return HIT_BTN_OPEN + i;
        }
        return HIT_NONE;
    }

    void Paint(HWND hwnd, HDC targetDC) {
        if (!cfg_ || !theme_) return;
        RECT client{};
        GetClientRect(hwnd, &client);
        gfx::DoubleBuffer db(targetDC, client.right - client.left, client.bottom - client.top);
        if (!db.Valid()) return;
        HDC dc = db.Dc();

        const Theme& t = *theme_;
        const model::AppSettings& cfg = *cfg_;
        float sc = static_cast<float>(scale_);

        gfx::FillRectSolid(dc, client, t.bg);
        SetBkMode(dc, TRANSPARENT);

        {
            gfx::Canvas cv(dc);

            gfx::FillRectSolid(dc, R(0, 0, kW, kHdrH), t.headerBg);
            gfx::FillRectSolid(dc, R(0, kHdrH, kW, 1.0), t.divider);

            int icoSz = D(18.0);
            if (!appIcon_) LoadAppIcon();
            if (appIcon_) {
                DrawIconEx(dc, D(kPad), D((kHdrH - 18.0) * 0.5), appIcon_, icoSz, icoSz, 0, nullptr, DI_NORMAL);
            }
            gfx::DrawStr(dc, fTitle_, t.text, L"VN Lunar Calendar",
                         R(kPad + 26.0, 0, 178.0, kHdrH), DT_LEFT | DT_VCENTER);

            RECT verRc = R(kPad + 178.0, 12.0, 38.0, 18.0);
            cv.FillRoundRect(verRc, 9.0f * sc, t.accent, 34);
            gfx::DrawStr(dc, fSub_, t.link, model::kAppVersionShort, verRc, DT_CENTER | DT_VCENTER);

            RECT aBtn = AboutBtnRc();
            bool aHov = (hover_ == HIT_ABOUT);
            cv.FillRoundRect(aBtn, 12.0f * sc, aHov ? t.hover : t.pillBg);
            cv.DrawRoundRect(aBtn, 12.0f * sc, aHov ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fSub_, t.link, L"Giới thiệu", aBtn, DT_CENTER | DT_VCENTER);

            RECT hBtn = HideBtnRc();
            if (hover_ == HIT_HIDE) cv.FillRoundRect(hBtn, 6.0f * sc, t.hover);
            cv.DrawMinimizeGlyph(hBtn, t.subtext, 5.0f * sc, 1.5f * sc);

            RECT xBtn = ExitBtnRc();
            bool xHov = (hover_ == HIT_EXIT);
            if (xHov) cv.FillRoundRect(xBtn, 6.0f * sc, t.exitHoverBg);
            cv.DrawCloseGlyph(xBtn, xHov ? RGB(255, 255, 255) : t.subtext, 4.5f * sc, 1.5f * sc);

            gfx::DrawStr(dc, fSec_, t.subtext, L"HỆ THỐNG & THÔNG BÁO",
                         R(kPad + 4.0, kSec1Y, kW - 2.0 * kPad, 16.0), DT_LEFT | DT_VCENTER);
            RECT card1 = R(kPad, kCard1Y, kW - 2.0 * kPad, kCard1H);
            cv.FillRoundRect(card1, 10.0f * sc, t.cardBg);
            cv.DrawRoundRect(card1, 10.0f * sc, t.cardBorder, 1.0f * sc);

            gfx::DrawStr(dc, fSec_, t.subtext, L"HIỂN THỊ LỊCH",
                         R(kPad + 4.0, kSec2Y, kW - 2.0 * kPad, 16.0), DT_LEFT | DT_VCENTER);
            RECT card2 = R(kPad, kCard2Y, kW - 2.0 * kPad, kCard2H);
            cv.FillRoundRect(card2, 10.0f * sc, t.cardBg);
            cv.DrawRoundRect(card2, 10.0f * sc, t.cardBorder, 1.0f * sc);

            static const wchar_t* kLabels[kTotalRows] = {
                L"Thay lịch Windows khi bấm đồng hồ",
                L"Chạy cùng Windows",
                L"Hiện icon ở khay hệ thống",
                L"Hiện số ngày âm trên icon khay",
                L"Nhắc sự kiện cá nhân",
                L"Nhắc Mùng 1, ngày Rằm & Lễ lớn",
                L"Nhắc trước sự kiện",
                L"Phím tắt mở lịch",
                L"Luôn hiển thị Thứ / Tháng tiếng Việt",
                L"Hiển thị lịch âm tối giản",
                L"Hiện Ngày & Giờ Hoàng Đạo",
            };
            bool states[kTotalRows] = {
                cfg.replaceFlyout, cfg.autorun, cfg.trayEnabled, cfg.dynamicTrayIcon,
                cfg.remindersEnabled, cfg.remindLunarDays, false, false,
                cfg.vnDates, cfg.compactLunar, cfg.showHoangDao
            };

            for (int i = 0; i < kTotalRows; ++i) {
                RECT row = RowRc(i);
                bool hov = (hover_ == HIT_ROW_BASE + i);
                bool disabled = IsRowDisabled(i);
                if (hov && !disabled) {
                    RECT hr{row.left + D(4.0), row.top + D(2.5), row.right - D(4.0), row.bottom - D(2.5)};
                    cv.FillRoundRect(hr, 7.0f * sc, t.hover);
                }
                if (i != 0 && i != kSec1Rows) {
                    gfx::FillRectSolid(dc, {row.left + D(12.0), row.top, row.right - D(12.0), row.top + 1}, t.divider);
                }
                COLORREF labelCol = disabled ? t.dim : t.text;
                double rightReserve = (i == 7) ? 118.0 : (i == 6 ? 106.0 : 62.0);
                RECT txtRc{row.left + D(14.0), row.top, row.right - D(rightReserve), row.bottom};
                gfx::DrawStr(dc, fText_, labelCol, kLabels[i], txtRc, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

                if (i == 6) {
                    RECT pill = LeadPillRc();
                    core::Str leadLbl;
                    leadLbl.N(model::AppSettings::NormalizeLeadDays(cfg.reminderLeadDays)).A(L" ngày");
                    cv.FillRoundRect(pill, 7.0f * sc, t.pillBg);
                    cv.DrawRoundRect(pill, 7.0f * sc, disabled ? t.divider : (hov ? t.link : t.cardBorder), 1.0f * sc);
                    gfx::DrawStr(dc, fBtn_, disabled ? t.dim : t.link, leadLbl.s, pill, DT_CENTER | DT_VCENTER);
                } else if (i == 7) {
                    RECT pill = HotkeyPillRc();
                    const auto& hk = cfg.ActiveHotkey();
                    bool warn = !cfg.hotkeyRegistered && hk.vk != 0;
                    COLORREF pillBg = warn ? (t.dark ? RGB(74, 48, 30) : RGB(254, 240, 224)) : t.pillBg;
                    COLORREF pillBorder = warn ? t.gold : (hov ? t.link : t.cardBorder);
                    cv.FillRoundRect(pill, 7.0f * sc, pillBg);
                    cv.DrawRoundRect(pill, 7.0f * sc, pillBorder, 1.1f * sc);
                    gfx::DrawStr(dc, fBtn_, warn ? t.gold : t.link, hk.label, pill, DT_CENTER | DT_VCENTER);
                } else {
                    cv.DrawToggleSwitch(ToggleRc(i), states[i], disabled ? t.dim : t.accent,
                                        t.toggleOffBg, disabled ? t.dim : t.toggleOffBorder,
                                        disabled ? t.dim : t.toggleOffKnob, sc);
                }
            }

            core::Str hint;
            const auto& hk = cfg.ActiveHotkey();
            bool hkWarn = !cfg.hotkeyRegistered && hk.vk != 0;
            if (hkWarn) {
                hint.A(L"Phím ").A(hk.label).A(L" đang bị Windows chiếm \u2014 bấm để đổi.");
            } else {
                int evCount = events_ ? events_->Count() : 0;
                hint.A(L"Sự kiện cá nhân: ").N(evCount).A(L" mục  \u2022  Bấm \u00D7 để thoát hẳn.");
            }
            gfx::DrawStr(dc, fSub_, hkWarn ? t.gold : t.subtext, hint.s,
                         R(kPad + 2.0, kHintY + 1.0, kW - 2.0 * kPad - 84.0, 17.0),
                         DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

            RECT rstRc = ResetBtnRc();
            bool rstHov = (hover_ == HIT_BTN_RESET);
            cv.FillRoundRect(rstRc, 10.5f * sc, rstHov ? t.hover : t.pillBg);
            cv.DrawRoundRect(rstRc, 10.5f * sc, rstHov ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fSub_, rstHov ? t.link : t.subtext, L"Mặc định", rstRc, DT_CENTER | DT_VCENTER);

            static const wchar_t* kBtnLabels[3] = {L"Mở lịch", L"Sự kiện cá nhân", L"Ẩn xuống khay"};
            for (int i = 0; i < 3; ++i) {
                RECT br = BtnRc(i);
                bool hov = (hover_ == HIT_BTN_OPEN + i);
                if (i == 0) {
                    COLORREF bg = hov ? gfx::Blend(t.accent, RGB(255, 255, 255), 26) : t.accent;
                    cv.FillRoundRect(br, 8.0f * sc, bg);
                    gfx::DrawStr(dc, fBtn_, gfx::ContrastText(bg), kBtnLabels[i], br, DT_CENTER | DT_VCENTER);
                } else {
                    cv.FillRoundRect(br, 8.0f * sc, hov ? t.hover : t.cardBg);
                    cv.DrawRoundRect(br, 8.0f * sc, hov ? t.link : t.cardBorder, 1.0f * sc);
                    gfx::DrawStr(dc, fBtn_, t.text, kBtnLabels[i], br, DT_CENTER | DT_VCENTER);
                }
            }
        }

        gfx::FrameRect1px(dc, client, t.border);
    }

    LRESULT HandleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CREATE:
                hover_ = HIT_NONE;
                tracking_ = false;
                CreateFonts();
                LoadAppIcon();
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
                int hit = HitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (hit != hover_) { hover_ = hit; InvalidateRect(hwnd, nullptr, FALSE); }
                return 0;
            }
            case WM_MOUSELEAVE:
                tracking_ = false;
                if (hover_ != HIT_NONE) { hover_ = HIT_NONE; InvalidateRect(hwnd, nullptr, FALSE); }
                return 0;
            case WM_SETCURSOR:
                if (LOWORD(lp) == HTCLIENT && hover_ != HIT_NONE) {
                    bool disabled = (hover_ >= HIT_ROW_BASE && hover_ < HIT_ROW_BASE + kTotalRows) &&
                                    IsRowDisabled(hover_ - HIT_ROW_BASE);
                    if (!disabled) {
                        SetCursor(LoadCursorW(nullptr, IDC_HAND));
                        return TRUE;
                    }
                }
                break;
            case WM_LBUTTONUP: {
                if (!actions_) return 0;
                int hit = HitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (hit == HIT_ABOUT) { actions_->OnOpenAbout(); return 0; }
                if (hit == HIT_HIDE || hit == HIT_BTN_HIDE) { ShowWindow(hwnd, SW_HIDE); return 0; }
                if (hit == HIT_EXIT) { actions_->OnExitApp(); return 0; }
                if (hit == HIT_BTN_OPEN) { actions_->OnOpenCalendar(0); return 0; }
                if (hit == HIT_BTN_EVENTS) { actions_->OnOpenEventsManager(); return 0; }
                if (hit == HIT_BTN_RESET) { actions_->OnResetSettings(hwnd); return 0; }
                if (hit >= HIT_ROW_BASE && hit < HIT_ROW_BASE + kTotalRows) {
                    int idx = hit - HIT_ROW_BASE;
                    if (!IsRowDisabled(idx)) {
                        static const SettingToggle kMap[kTotalRows] = {
                            SettingToggle::ReplaceFlyout,
                            SettingToggle::Autorun,
                            SettingToggle::TrayEnabled,
                            SettingToggle::DynamicTrayIcon,
                            SettingToggle::RemindersEnabled,
                            SettingToggle::RemindLunarDays,
                            SettingToggle::ReminderLeadCycle,
                            SettingToggle::HotkeyCycle,
                            SettingToggle::VnDates,
                            SettingToggle::CompactLunar,
                            SettingToggle::ShowHoangDao,
                        };
                        actions_->OnToggleSetting(kMap[idx], hwnd);
                    }
                }
                return 0;
            }
            case WM_NCHITTEST: {
                LRESULT hit = DefWindowProcW(hwnd, msg, wp, lp);
                if (hit == HTCLIENT) {
                    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                    ScreenToClient(hwnd, &pt);
                    if (pt.y < D(kHdrH) && pt.x < D(kW - 162.0)) return HTCAPTION;
                }
                return hit;
            }
            case WM_DPICHANGED: {
                UINT dpi = HIWORD(wp);
                scale_ = (dpi ? dpi : 96) / 96.0;
                CreateFonts();
                LoadAppIcon();
                const RECT* sug = reinterpret_cast<const RECT*>(lp);
                SetWindowPos(hwnd, nullptr, sug->left, sug->top, D(kW), D(kH), SWP_NOZORDER | SWP_NOACTIVATE);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) ShowWindow(hwnd, SW_HIDE);
                return 0;
            case WM_CLOSE:
                if (actions_) actions_->OnExitApp();
                return 0;
            case WM_DESTROY:
                hwnd_ = nullptr;
                ReleaseFonts();
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK StaticProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        auto* self = reinterpret_cast<SettingsView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->HandleMsg(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE inst_ = nullptr;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    const model::AppSettings* cfg_ = nullptr;
    const model::EventStore* events_ = nullptr;
    const Theme* theme_ = nullptr;
    const core::FontPrefs* fonts_ = nullptr;
    IAppActions* actions_ = nullptr;

    double scale_ = 1.0;
    int hover_ = HIT_NONE;
    bool tracking_ = false;
    HICON appIcon_ = nullptr;
    HFONT fTitle_ = nullptr, fSec_ = nullptr, fText_ = nullptr, fSub_ = nullptr, fBtn_ = nullptr;
};

}
