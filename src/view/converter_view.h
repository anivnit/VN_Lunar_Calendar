#pragma once
#include <windows.h>
#include <windowsx.h>
#include "../core/str.h"
#include "../core/win_dpi.h"
#include "../core/gfx.h"
#include "../model/calendar_model.h"
#include "theme.h"
#include "actions.h"

namespace view {

class ConverterDialogView {
public:
    static constexpr const wchar_t* kClassName = L"VN_LunarCalendarConverter";
    static constexpr double kW = 396.0, kH = 374.0, kPad = 16.0, kHdrH = 44.0;
    static constexpr int ID_ED_DAY = 4001, ID_ED_MONTH = 4002, ID_ED_YEAR = 4003;

    static constexpr int HIT_NONE = -1;
    static constexpr int HIT_CLOSE = 1;
    static constexpr int HIT_MODE_L2S = 2;
    static constexpr int HIT_MODE_S2L = 3;
    static constexpr int HIT_LEAP = 4;
    static constexpr int HIT_BTN_VIEW = 5;
    static constexpr int HIT_BTN_COPY = 6;
    static constexpr int HIT_BTN_CLOSE = 7;

    ~ConverterDialogView() { Destroy(); }

    void Bind(HINSTANCE inst, HWND owner, const model::CalendarModel* cal, const model::AppSettings* cfg,
              const model::EventStore* events, const Theme* theme, const core::FontPrefs* fonts, IAppActions* actions) {
        inst_ = inst;
        owner_ = owner;
        cal_ = cal;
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

    void Show(const model::DayCell& initCell) {
        if (hwnd_ && IsWindow(hwnd_)) {
            ApplyInitialCell(initCell);
            InvalidateRect(hwnd_, nullptr, FALSE);
            SetForegroundWindow(hwnd_);
            if (edits_[0]) SetFocus(edits_[0]);
            return;
        }
        lunarToSolar_ = true;
        leap_ = initCell.lunar.leap;
        hover_ = HIT_NONE;
        tracking_ = false;
        copied_ = false;

        int x = 0, y = 0, w = 0, h = 0;
        core::CenterRectOnCursorMonitor(kW, kH, x, y, w, h, scale_);

        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName,
                                L"Đổi ngày Âm - Dương", WS_POPUP, x, y, w, h,
                                owner_, nullptr, inst_, this);
        if (hwnd_) {
            ApplyInitialCell(initCell);
            ShowWindow(hwnd_, SW_SHOW);
            SetForegroundWindow(hwnd_);
            if (edits_[0]) SetFocus(edits_[0]);
        }
    }

    void RefreshTheme() {
        if (!hwnd_ || !IsWindow(hwnd_) || !theme_) return;
        RecreateEditBrush();
        core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
        InvalidateRect(hwnd_, nullptr, FALSE);
        for (HWND e : edits_) { if (e) InvalidateRect(e, nullptr, TRUE); }
    }

    void Destroy() {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        ReleaseRes();
    }

private:
    int D(double v) const { return static_cast<int>(v * scale_ + 0.5); }
    RECT R(double x, double y, double w, double h) const { return {D(x), D(y), D(x + w), D(y + h)}; }

    RECT CloseRc() const { return R(kW - 38.0, 8.0, 30.0, 28.0); }
    RECT ModeL2SRc() const { return R(kPad, 54.0, (kW - 2.0 * kPad - 8.0) * 0.5, 32.0); }
    RECT ModeS2LRc() const {
        double sw = (kW - 2.0 * kPad - 8.0) * 0.5;
        return R(kPad + sw + 8.0, 54.0, sw, 32.0);
    }
    RECT DayBoxRc() const { return R(kPad, 114.0, 74.0, 34.0); }
    RECT MonthBoxRc() const { return R(kPad + 84.0, 114.0, 74.0, 34.0); }
    RECT YearBoxRc() const { return R(kPad + 168.0, 114.0, 96.0, 34.0); }
    RECT LeapRc() const { return R(kPad + 272.0, 114.0, kW - 2.0 * kPad - 272.0, 34.0); }
    RECT ResultCardRc() const { return R(kPad, 162.0, kW - 2.0 * kPad, 148.0); }
    RECT BtnViewRc() const { return R(kPad, kH - 48.0, 146.0, 34.0); }
    RECT BtnCopyRc() const { return R(kPad + 154.0, kH - 48.0, 108.0, 34.0); }
    RECT BtnCloseRc() const { return R(kW - kPad - 94.0, kH - 48.0, 94.0, 34.0); }

    void ApplyInitialCell(const model::DayCell& cell) {
        suppressChange_ = true;
        if (lunarToSolar_) {
            SetEditInt(edits_[0], cell.lunar.day);
            SetEditInt(edits_[1], cell.lunar.month);
            SetEditInt(edits_[2], cell.lunar.year);
            leap_ = cell.lunar.leap;
        } else {
            SetEditInt(edits_[0], cell.d);
            SetEditInt(edits_[1], cell.m);
            SetEditInt(edits_[2], cell.y);
            leap_ = false;
        }
        suppressChange_ = false;
        Recompute();
    }

    void RecreateEditBrush() {
        if (editBrush_) { DeleteObject(editBrush_); editBrush_ = nullptr; }
        if (theme_) editBrush_ = CreateSolidBrush(theme_->inputBg);
    }

    void ReleaseRes() {
        HFONT* fs[] = {&fTitle_, &fText_, &fSemi_, &fSub_, &fBtn_};
        for (HFONT* f : fs) { if (*f) { DeleteObject(*f); *f = nullptr; } }
        if (editBrush_) { DeleteObject(editBrush_); editBrush_ = nullptr; }
    }

    void CreateRes() {
        ReleaseRes();
        if (!fonts_) return;
        auto mk = [&](double dip, int wt) {
            return CreateFontW(-D(dip), 0, 0, 0, wt, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, fonts_->ui);
        };
        fTitle_ = mk(14.5, FW_SEMIBOLD);
        fText_ = mk(13.0, FW_NORMAL);
        fSemi_ = mk(13.5, FW_SEMIBOLD);
        fSub_ = mk(11.5, FW_NORMAL);
        fBtn_ = mk(12.5, FW_SEMIBOLD);
        RecreateEditBrush();
    }

    void LayoutEdits() {
        RECT boxes[3] = {DayBoxRc(), MonthBoxRc(), YearBoxRc()};
        for (int i = 0; i < 3; ++i) {
            if (!edits_[i]) continue;
            SetWindowPos(edits_[i], nullptr, boxes[i].left + D(6.0), boxes[i].top + D(7.0),
                         (boxes[i].right - boxes[i].left) - D(12.0), (boxes[i].bottom - boxes[i].top) - D(14.0),
                         SWP_NOZORDER | SWP_NOACTIVATE);
            SendMessageW(edits_[i], WM_SETFONT, reinterpret_cast<WPARAM>(fText_), TRUE);
        }
    }

    void RestoreEditSubclasses() {
        for (int i = 0; i < 3; ++i) {
            if (edits_[i] && origEditProcs_[i] && IsWindow(edits_[i])) {
                SetWindowLongPtrW(edits_[i], GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origEditProcs_[i]));
            }
            origEditProcs_[i] = nullptr;
        }
    }

    static int ReadEditInt(HWND ed) {
        wchar_t buf[16]{};
        if (!ed) return -1;
        GetWindowTextW(ed, buf, 16);
        int v = 0;
        bool any = false;
        for (const wchar_t* p = buf; *p; ++p) {
            if (*p >= L'0' && *p <= L'9') { v = v * 10 + (*p - L'0'); any = true; }
            else if (*p != L' ') return -1;
        }
        return any ? v : -1;
    }

    static void SetEditInt(HWND ed, int v) {
        if (!ed) return;
        core::Str s; s.N(v);
        SetWindowTextW(ed, s.s);
    }

    void Recompute() {
        valid_ = false;
        err_.Clear();
        copied_ = false;
        int d = ReadEditInt(edits_[0]);
        int m = ReadEditInt(edits_[1]);
        int y = ReadEditInt(edits_[2]);
        if (y < model::CalendarModel::kMinYear || y > model::CalendarModel::kMaxYear) {
            err_.A(L"Nhập năm trong khoảng 1950 \u2013 2150.");
            return;
        }
        if (m < 1 || m > 12 || d < 1 || d > 31) {
            err_.A(L"Ngày hoặc tháng không hợp lệ.");
            return;
        }
        int jdn = 0;
        if (lunarToSolar_) {
            if (d > 30) { err_.A(L"Ngày âm lịch phải từ 1 đến 30."); return; }
            jdn = model::lunar::FromLunarToJdn(d, m, y, leap_);
            if (jdn <= 0) {
                err_.A(leap_ ? L"Năm này không có tháng nhuận đó (hoặc tháng thiếu)."
                             : L"Ngày âm lịch này không tồn tại (tháng chỉ có 29 ngày).");
                return;
            }
        } else {
            if (!model::lunar::IsValidSolarDate(y, m, d)) {
                err_.A(L"Ngày dương lịch không tồn tại.");
                return;
            }
            jdn = model::lunar::Jdn(d, m, y);
        }
        if (cal_ && events_) {
            res_ = cal_->ComputeCell(jdn, 0, 0, *events_);
            valid_ = true;
        }
    }

    void JumpToResult() {
        if (!valid_ || !actions_ || !hwnd_) return;
        int targetJdn = res_.jdn;
        DestroyWindow(hwnd_);
        actions_->OnOpenCalendar(targetJdn);
    }

    static LRESULT CALLBACK EditSubProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        HWND parent = GetParent(hwnd);
        auto* self = reinterpret_cast<ConverterDialogView*>(GetWindowLongPtrW(parent, GWLP_USERDATA));
        int idx = -1;
        WNDPROC orig = nullptr;
        if (self) {
            for (int i = 0; i < 3; ++i) {
                if (self->edits_[i] == hwnd) { idx = i; orig = self->origEditProcs_[i]; break; }
            }
        }
        if (msg == WM_NCDESTROY && orig) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(orig));
            if (self && idx >= 0) self->origEditProcs_[idx] = nullptr;
            return CallWindowProcW(orig, hwnd, msg, wp, lp);
        }
        if (self && msg == WM_KEYDOWN) {
            if (wp == VK_ESCAPE) { DestroyWindow(parent); return 0; }
            if (wp == VK_RETURN) { self->JumpToResult(); return 0; }
            if (wp == VK_TAB && idx >= 0) {
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                int next = (idx + (shift ? 2 : 1)) % 3;
                if (self->edits_[next]) {
                    SetFocus(self->edits_[next]);
                    SendMessageW(self->edits_[next], EM_SETSEL, 0, -1);
                }
                return 0;
            }
        }
        return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    int HitTest(int x, int y) const {
        POINT p{x, y};
        RECT r = CloseRc(); if (PtInRect(&r, p)) return HIT_CLOSE;
        r = ModeL2SRc(); if (PtInRect(&r, p)) return HIT_MODE_L2S;
        r = ModeS2LRc(); if (PtInRect(&r, p)) return HIT_MODE_S2L;
        if (lunarToSolar_) { r = LeapRc(); if (PtInRect(&r, p)) return HIT_LEAP; }
        r = BtnViewRc(); if (PtInRect(&r, p)) return HIT_BTN_VIEW;
        r = BtnCopyRc(); if (PtInRect(&r, p)) return HIT_BTN_COPY;
        r = BtnCloseRc(); if (PtInRect(&r, p)) return HIT_BTN_CLOSE;
        return HIT_NONE;
    }

    void Paint(HWND hwnd, HDC targetDC) {
        if (!theme_ || !cal_ || !cfg_ || !events_) return;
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
            gfx::DrawStr(dc, fTitle_, t.text, L"Đổi ngày Âm \u2194 Dương lịch", R(kPad, 0, kW - 64.0, kHdrH), DT_LEFT | DT_VCENTER);

            RECT xRc = CloseRc();
            bool xHov = (hover_ == HIT_CLOSE);
            if (xHov) cv.FillRoundRect(xRc, 6.0f * sc, t.exitHoverBg);
            cv.DrawCloseGlyph(xRc, xHov ? RGB(255, 255, 255) : t.subtext, 4.3f * sc, 1.5f * sc);

            RECT mL = ModeL2SRc(), mS = ModeS2LRc();
            if (lunarToSolar_) {
                cv.FillRoundRect(mL, 8.0f * sc, t.accent);
                gfx::DrawStr(dc, fBtn_, gfx::ContrastText(t.accent), L"Âm lịch \u2192 Dương lịch", mL, DT_CENTER | DT_VCENTER);
                cv.FillRoundRect(mS, 8.0f * sc, hover_ == HIT_MODE_S2L ? t.hover : t.cardBg);
                cv.DrawRoundRect(mS, 8.0f * sc, t.cardBorder, 1.0f * sc);
                gfx::DrawStr(dc, fText_, t.text, L"Dương lịch \u2192 Âm lịch", mS, DT_CENTER | DT_VCENTER);
            } else {
                cv.FillRoundRect(mL, 8.0f * sc, hover_ == HIT_MODE_L2S ? t.hover : t.cardBg);
                cv.DrawRoundRect(mL, 8.0f * sc, t.cardBorder, 1.0f * sc);
                gfx::DrawStr(dc, fText_, t.text, L"Âm lịch \u2192 Dương lịch", mL, DT_CENTER | DT_VCENTER);
                cv.FillRoundRect(mS, 8.0f * sc, t.accent);
                gfx::DrawStr(dc, fBtn_, gfx::ContrastText(t.accent), L"Dương lịch \u2192 Âm lịch", mS, DT_CENTER | DT_VCENTER);
            }

            gfx::DrawStr(dc, fSub_, t.subtext, L"Ngày", R(kPad + 2.0, 95.0, 72.0, 16.0), DT_LEFT | DT_VCENTER);
            gfx::DrawStr(dc, fSub_, t.subtext, L"Tháng", R(kPad + 86.0, 95.0, 72.0, 16.0), DT_LEFT | DT_VCENTER);
            gfx::DrawStr(dc, fSub_, t.subtext, L"Năm (1950-2150)", R(kPad + 170.0, 95.0, 110.0, 16.0), DT_LEFT | DT_VCENTER);

            RECT boxes[3] = {DayBoxRc(), MonthBoxRc(), YearBoxRc()};
            for (const RECT& b : boxes) {
                cv.FillRoundRect(b, 8.0f * sc, t.inputBg);
                cv.DrawRoundRect(b, 8.0f * sc, t.inputBorder, 1.1f * sc);
            }

            RECT lpRc = LeapRc();
            if (lunarToSolar_) {
                if (leap_) {
                    cv.FillRoundRect(lpRc, 8.0f * sc, t.accent, t.dark ? 54 : 34);
                    cv.DrawRoundRect(lpRc, 8.0f * sc, t.link, 1.3f * sc);
                    gfx::DrawStr(dc, fBtn_, t.link, L"Nhuận \u2713", lpRc, DT_CENTER | DT_VCENTER);
                } else {
                    cv.FillRoundRect(lpRc, 8.0f * sc, hover_ == HIT_LEAP ? t.hover : t.cardBg);
                    cv.DrawRoundRect(lpRc, 8.0f * sc, t.cardBorder, 1.0f * sc);
                    gfx::DrawStr(dc, fSub_, t.subtext, L"Nhuận", lpRc, DT_CENTER | DT_VCENTER);
                }
            } else {
                cv.FillRoundRect(lpRc, 8.0f * sc, t.pillBg);
                gfx::DrawStr(dc, fSub_, t.dim, L"Nhuận", lpRc, DT_CENTER | DT_VCENTER);
            }

            RECT card = ResultCardRc();
            cv.FillRoundRect(card, 10.0f * sc, t.cardBg);
            cv.DrawRoundRect(card, 10.0f * sc, t.cardBorder, 1.0f * sc);

            int ix = card.left + D(14.0), ir = card.right - D(14.0);
            if (!valid_) {
                gfx::DrawStr(dc, fText_, t.red, err_.s, card, DT_CENTER | DT_VCENTER);
            } else {
                wchar_t sDate[128]{};
                cal_->FormatLongDate(res_.y, res_.m, res_.d, cfg_->vnDates, sDate, 128);
                core::Str line1, line2, line3, line4, line5;
                if (lunarToSolar_) {
                    line1.A(L"Dương lịch: ").A(sDate);
                    line2.A(L"Âm lịch: ");
                    model::CalendarModel::FormatLunarFull(res_.lunar, line2);
                    line2.C(L' ');
                    model::CalendarModel::FormatCanChiYear(res_.lunar.year, line2);
                } else {
                    line1.A(L"Âm lịch: ");
                    model::CalendarModel::FormatLunarFull(res_.lunar, line1);
                    line1.A(L" năm ");
                    model::CalendarModel::FormatCanChiYear(res_.lunar.year, line1);
                    line2.A(L"Dương lịch: ").A(sDate);
                }
                model::CalendarModel::FormatCanChiLine(res_.jdn, res_.lunar, line3);

                int star = model::lunar::HoangDaoDayStar(res_.lunar.month, model::lunar::DayChi(res_.jdn));
                line4.A(res_.hoangDao ? L"Ngày Hoàng Đạo (" : L"Ngày Hắc Đạo (")
                     .A(model::lunar::HoangDaoStarName(star)).A(L")  \u2022  Tiết: ")
                     .A(res_.solarTerm ? res_.solarTerm : model::lunar::ActiveSolarTerm(res_.jdn, res_.y));

                wchar_t evBuf[128]{};
                bool hasEv = events_->FindMatches(res_.d, res_.m, res_.y,
                                                  res_.lunar.day, res_.lunar.month, res_.lunar.year, res_.lunar.leap,
                                                  evBuf, 128) > 0;
                COLORREF c5 = t.subtext;
                if (hasEv) { line5.A(L"\u2605 ").A(evBuf); c5 = t.gold; }
                else if (res_.fest) { line5.A(res_.fest->name); c5 = t.red; }
                else if (res_.solarName) { line5.A(res_.solarName); c5 = t.link; }
                else { line5.A(L"Giờ Hoàng Đạo: ").A(model::lunar::AuspiciousHoursShort(model::lunar::DayChi(res_.jdn))); }

                UINT f = DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS;
                gfx::DrawStr(dc, fSemi_, t.link, line1.s, {ix, card.top + D(10.0), ir, card.top + D(34.0)}, f);
                gfx::DrawStr(dc, fText_, t.text, line2.s, {ix, card.top + D(36.0), ir, card.top + D(58.0)}, f);
                gfx::DrawStr(dc, fSub_, t.subtext, line3.s, {ix, card.top + D(62.0), ir, card.top + D(84.0)}, f);
                gfx::DrawStr(dc, fSub_, res_.hoangDao ? t.emerald : t.subtext, line4.s,
                             {ix, card.top + D(88.0), ir, card.top + D(110.0)}, f);
                gfx::DrawStr(dc, fSub_, c5, line5.s, {ix, card.top + D(114.0), ir, card.bottom - D(10.0)}, f);
            }

            RECT bView = BtnViewRc(), bCopy = BtnCopyRc(), bClose = BtnCloseRc();
            COLORREF viewBg = valid_ ? ((hover_ == HIT_BTN_VIEW) ? gfx::Blend(t.accent, RGB(255, 255, 255), 26) : t.accent) : t.pillBg;
            cv.FillRoundRect(bView, 8.0f * sc, viewBg);
            gfx::DrawStr(dc, fBtn_, valid_ ? gfx::ContrastText(viewBg) : t.dim, L"Xem trên lịch", bView, DT_CENTER | DT_VCENTER);

            cv.FillRoundRect(bCopy, 8.0f * sc, copied_ ? t.accent : (hover_ == HIT_BTN_COPY ? t.hover : t.cardBg));
            if (!copied_) cv.DrawRoundRect(bCopy, 8.0f * sc, hover_ == HIT_BTN_COPY ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fBtn_, copied_ ? gfx::ContrastText(t.accent) : (valid_ ? t.text : t.dim),
                         copied_ ? L"Đã chép!" : L"Sao chép", bCopy, DT_CENTER | DT_VCENTER);

            cv.FillRoundRect(bClose, 8.0f * sc, hover_ == HIT_BTN_CLOSE ? t.hover : t.cardBg);
            cv.DrawRoundRect(bClose, 8.0f * sc, hover_ == HIT_BTN_CLOSE ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fBtn_, t.text, L"Đóng", bClose, DT_CENTER | DT_VCENTER);
        }

        gfx::FrameRect1px(dc, client, t.border);
    }

    LRESULT HandleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CREATE: {
                CreateRes();
                if (theme_) core::ApplyDwmStyle(hwnd, theme_->dark, theme_->border);
                const int ids[3] = {ID_ED_DAY, ID_ED_MONTH, ID_ED_YEAR};
                const int maxCh[3] = {2, 2, 4};
                for (int i = 0; i < 3; ++i) {
                    edits_[i] = CreateWindowExW(0, L"EDIT", L"",
                                                WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER | WS_TABSTOP,
                                                0, 0, 10, 10, hwnd,
                                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ids[i])), inst_, nullptr);
                    if (edits_[i]) {
                        SendMessageW(edits_[i], EM_SETLIMITTEXT, maxCh[i], 0);
                        origEditProcs_[i] = reinterpret_cast<WNDPROC>(
                            SetWindowLongPtrW(edits_[i], GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubProc)));
                    }
                }
                LayoutEdits();
                return 0;
            }
            case WM_COMMAND:
                if (!suppressChange_ && HIWORD(wp) == EN_CHANGE) {
                    Recompute();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            case WM_CTLCOLOREDIT:
                if (theme_) {
                    HDC hdc = reinterpret_cast<HDC>(wp);
                    SetTextColor(hdc, theme_->text);
                    SetBkColor(hdc, theme_->inputBg);
                    return reinterpret_cast<LRESULT>(editBrush_);
                }
                break;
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
                if (h == HIT_CLOSE || h == HIT_BTN_CLOSE) { DestroyWindow(hwnd); return 0; }
                if (h == HIT_MODE_L2S && !lunarToSolar_) {
                    lunarToSolar_ = true;
                    if (valid_) {
                        suppressChange_ = true;
                        SetEditInt(edits_[0], res_.lunar.day);
                        SetEditInt(edits_[1], res_.lunar.month);
                        SetEditInt(edits_[2], res_.lunar.year);
                        leap_ = res_.lunar.leap;
                        suppressChange_ = false;
                    }
                    Recompute();
                } else if (h == HIT_MODE_S2L && lunarToSolar_) {
                    lunarToSolar_ = false;
                    leap_ = false;
                    if (valid_) {
                        suppressChange_ = true;
                        SetEditInt(edits_[0], res_.d);
                        SetEditInt(edits_[1], res_.m);
                        SetEditInt(edits_[2], res_.y);
                        suppressChange_ = false;
                    }
                    Recompute();
                } else if (h == HIT_LEAP && lunarToSolar_) {
                    leap_ = !leap_;
                    Recompute();
                } else if (h == HIT_BTN_COPY && valid_ && cal_ && cfg_ && events_) {
                    core::LongStr out;
                    cal_->FormatFullCopyText(res_, *cfg_, *events_, out);
                    core::CopyTextToClipboard(hwnd, out.s);
                    copied_ = true;
                } else if (h == HIT_BTN_VIEW && valid_) {
                    JumpToResult();
                    return 0;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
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
                LayoutEdits();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) DestroyWindow(hwnd);
                else if (wp == VK_RETURN) JumpToResult();
                return 0;
            case WM_DESTROY:
                RestoreEditSubclasses();
                hwnd_ = nullptr;
                for (int i = 0; i < 3; ++i) edits_[i] = nullptr;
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
        auto* self = reinterpret_cast<ConverterDialogView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->HandleMsg(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE inst_ = nullptr;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND edits_[3]{};
    WNDPROC origEditProcs_[3]{};
    const model::CalendarModel* cal_ = nullptr;
    const model::AppSettings* cfg_ = nullptr;
    const model::EventStore* events_ = nullptr;
    const Theme* theme_ = nullptr;
    const core::FontPrefs* fonts_ = nullptr;
    IAppActions* actions_ = nullptr;

    double scale_ = 1.0;
    bool lunarToSolar_ = true;
    bool leap_ = false;
    bool suppressChange_ = false;
    int hover_ = HIT_NONE;
    bool tracking_ = false;
    bool valid_ = false;
    bool copied_ = false;
    model::DayCell res_{};
    core::Str err_{};
    HFONT fTitle_ = nullptr, fText_ = nullptr, fSemi_ = nullptr, fSub_ = nullptr, fBtn_ = nullptr;
    HBRUSH editBrush_ = nullptr;
};

}
