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

class AddEventDialogView {
public:
    static constexpr const wchar_t* kClassName = L"VN_LunarCalendarAddEvent";
    static constexpr double kW = 408.0, kH = 344.0, kPad = 16.0, kHdrH = 44.0;
    static constexpr int ID_EDIT_NAME = 3001;
    static constexpr int ID_EDIT_DAY = 3002;
    static constexpr int ID_EDIT_MONTH = 3003;
    static constexpr int ID_EDIT_YEAR = 3004;

    static constexpr int HIT_NONE = -1;
    static constexpr int HIT_CLOSE = 1;
    static constexpr int HIT_SEG_LUNAR = 2;
    static constexpr int HIT_SEG_SOLAR = 3;
    static constexpr int HIT_LEAP = 4;
    static constexpr int HIT_REPEAT = 5;
    static constexpr int HIT_SAVE = 6;
    static constexpr int HIT_CANCEL = 7;

    ~AddEventDialogView() { Destroy(); }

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
    bool IsEditing() const { return hwnd_ && IsWindow(hwnd_) && editIndex_ >= 0; }

    void ShowAdd(const model::DayCell& target) {
        editIndex_ = -1;
        initTarget_ = target;
        hasTarget_ = true;
        dateTouched_ = false;
        isLunar_ = true;
        leap_ = target.lunar.leap;
        repeat_ = true;
        defaultYear_ = (target.lunar.year >= model::CalendarModel::kMinYear) ? target.lunar.year : target.y;
        initName_.Clear();
        initDay_ = target.lunar.day;
        initMonth_ = target.lunar.month;
        initYear_ = defaultYear_;
        ShowCommon(L"Thêm sự kiện cá nhân");
    }

    void ShowEdit(int index, const model::UserEvent& ev, int fallbackYear) {
        editIndex_ = index;
        hasTarget_ = false;
        dateTouched_ = true;
        isLunar_ = ev.isLunar;
        leap_ = ev.isLunar && ev.leap;
        repeat_ = (ev.year == 0);
        defaultYear_ = (fallbackYear >= model::CalendarModel::kMinYear && fallbackYear <= model::CalendarModel::kMaxYear)
                           ? fallbackYear
                           : 2026;
        initName_.Clear();
        initName_.A(ev.name);
        initDay_ = ev.day;
        initMonth_ = ev.month;
        initYear_ = (ev.year > 0) ? ev.year : defaultYear_;
        ShowCommon(L"Chỉnh sửa sự kiện");
    }

    void RefreshTheme() {
        if (!hwnd_ || !IsWindow(hwnd_) || !theme_) return;
        RecreateEditBrushes();
        core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
        InvalidateRect(hwnd_, nullptr, FALSE);
        for (HWND e : edits_) {
            if (e) InvalidateRect(e, nullptr, TRUE);
        }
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
    RECT NameBoxRc() const { return R(kPad, 73.0, kW - 2.0 * kPad, 34.0); }
    RECT SegLunarRc() const { return R(kPad, 117.0, (kW - 2.0 * kPad - 8.0) * 0.5, 32.0); }
    RECT SegSolarRc() const {
        double sw = (kW - 2.0 * kPad - 8.0) * 0.5;
        return R(kPad + sw + 8.0, 117.0, sw, 32.0);
    }
    RECT DayBoxRc() const { return R(kPad, 177.0, 70.0, 34.0); }
    RECT MonthBoxRc() const { return R(kPad + 80.0, 177.0, 70.0, 34.0); }
    RECT YearBoxRc() const { return R(kPad + 160.0, 177.0, 114.0, 34.0); }
    RECT LeapRc() const { return R(kPad + 284.0, 177.0, kW - 2.0 * kPad - 284.0, 34.0); }
    RECT RepeatRowRc() const { return R(kPad, 221.0, kW - 2.0 * kPad, 32.0); }
    RECT SaveBtnRc() const { return R(kW - kPad - 222.0, kH - 50.0, 124.0, 34.0); }
    RECT CancelBtnRc() const { return R(kW - kPad - 90.0, kH - 50.0, 90.0, 34.0); }

    void ShowCommon(const wchar_t* windowTitle) {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        hover_ = HIT_NONE;
        tracking_ = false;
        errMsg_.Clear();

        int x = 0, y = 0, w = 0, h = 0;
        core::CenterRectOnCursorMonitor(kW, kH, x, y, w, h, scale_);

        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName,
                                windowTitle, WS_POPUP, x, y, w, h,
                                owner_, nullptr, inst_, this);
        if (hwnd_) {
            PopulateFields();
            ShowWindow(hwnd_, SW_SHOW);
            SetForegroundWindow(hwnd_);
            if (edits_[0]) {
                SetFocus(edits_[0]);
                SendMessageW(edits_[0], EM_SETSEL, 0, -1);
            }
        }
    }

    static void SetEditInt(HWND ed, int v) {
        if (!ed) return;
        if (v <= 0) {
            SetWindowTextW(ed, L"");
            return;
        }
        core::Str s;
        s.N(v);
        SetWindowTextW(ed, s.s);
    }

    static int ReadEditInt(HWND ed) {
        if (!ed) return -1;
        wchar_t buf[16]{};
        GetWindowTextW(ed, buf, 16);
        int v = 0;
        bool any = false;
        for (const wchar_t* p = buf; *p; ++p) {
            if (*p >= L'0' && *p <= L'9') {
                v = v * 10 + (*p - L'0');
                any = true;
            } else if (*p != L' ') {
                return -1;
            }
        }
        return any ? v : -1;
    }

    void PopulateFields() {
        suppressChange_ = true;
        if (edits_[0]) SetWindowTextW(edits_[0], initName_.s);
        SetEditInt(edits_[1], initDay_);
        SetEditInt(edits_[2], initMonth_);
        SetEditInt(edits_[3], initYear_);
        SyncYearEnabled();
        suppressChange_ = false;
    }

    void SyncYearEnabled() {
        if (!edits_[3]) return;
        EnableWindow(edits_[3], repeat_ ? FALSE : TRUE);
        if (!repeat_ && ReadEditInt(edits_[3]) <= 0) {
            suppressChange_ = true;
            SetEditInt(edits_[3], defaultYear_);
            suppressChange_ = false;
        }
        InvalidateRect(edits_[3], nullptr, TRUE);
    }

    void RecreateEditBrushes() {
        if (editBrush_) { DeleteObject(editBrush_); editBrush_ = nullptr; }
        if (disabledEditBrush_) { DeleteObject(disabledEditBrush_); disabledEditBrush_ = nullptr; }
        if (theme_) {
            editBrush_ = CreateSolidBrush(theme_->inputBg);
            disabledEditBrush_ = CreateSolidBrush(theme_->pillBg);
        }
    }

    void ReleaseRes() {
        HFONT* fs[] = {&fTitle_, &fText_, &fSub_, &fBtn_};
        for (HFONT* f : fs) { if (*f) { DeleteObject(*f); *f = nullptr; } }
        if (editBrush_) { DeleteObject(editBrush_); editBrush_ = nullptr; }
        if (disabledEditBrush_) { DeleteObject(disabledEditBrush_); disabledEditBrush_ = nullptr; }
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
        fSub_ = mk(11.5, FW_NORMAL);
        fBtn_ = mk(12.5, FW_SEMIBOLD);
        RecreateEditBrushes();
    }

    void LayoutEditControls() {
        RECT boxes[4] = {NameBoxRc(), DayBoxRc(), MonthBoxRc(), YearBoxRc()};
        const double hPads[4] = {10.0, 6.0, 6.0, 6.0};
        for (int i = 0; i < 4; ++i) {
            if (!edits_[i]) continue;
            int hp = D(hPads[i]);
            SetWindowPos(edits_[i], nullptr, boxes[i].left + hp, boxes[i].top + D(7.0),
                         (boxes[i].right - boxes[i].left) - 2 * hp, (boxes[i].bottom - boxes[i].top) - D(14.0),
                         SWP_NOZORDER | SWP_NOACTIVATE);
            SendMessageW(edits_[i], WM_SETFONT, reinterpret_cast<WPARAM>(fText_), TRUE);
        }
    }

    void RestoreEditSubclasses() {
        for (int i = 0; i < 4; ++i) {
            if (edits_[i] && origEditProcs_[i] && IsWindow(edits_[i])) {
                SetWindowLongPtrW(edits_[i], GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origEditProcs_[i]));
            }
            origEditProcs_[i] = nullptr;
        }
    }

    int HitTest(int x, int y) const {
        POINT p{x, y};
        RECT r = CloseRc(); if (PtInRect(&r, p)) return HIT_CLOSE;
        r = SegLunarRc(); if (PtInRect(&r, p)) return HIT_SEG_LUNAR;
        r = SegSolarRc(); if (PtInRect(&r, p)) return HIT_SEG_SOLAR;
        if (isLunar_) { r = LeapRc(); if (PtInRect(&r, p)) return HIT_LEAP; }
        r = RepeatRowRc(); if (PtInRect(&r, p)) return HIT_REPEAT;
        r = SaveBtnRc(); if (PtInRect(&r, p)) return HIT_SAVE;
        r = CancelBtnRc(); if (PtInRect(&r, p)) return HIT_CANCEL;
        return HIT_NONE;
    }

    void BuildPreviewHint(core::Str& out) const {
        out.Clear();
        int d = ReadEditInt(edits_[1]);
        int m = ReadEditInt(edits_[2]);
        int y = repeat_ ? 0 : ReadEditInt(edits_[3]);
        if (repeat_) {
            if (m >= 1 && m <= 12 && d >= 1 && d <= (isLunar_ ? 30 : 31)) {
                out.A(L"Lặp lại hằng năm vào ngày ").N(d).C(L'/').N(m);
                if (isLunar_ && leap_) out.A(L" (nhuận)");
                out.A(isLunar_ ? L" Âm lịch." : L" Dương lịch.");
            } else {
                out.A(L"Nhập ngày, tháng để tạo sự kiện lặp hằng năm.");
            }
            return;
        }
        if (y >= model::CalendarModel::kMinYear && y <= model::CalendarModel::kMaxYear &&
            m >= 1 && m <= 12 && d >= 1 && d <= 31) {
            if (isLunar_) {
                int jdn = model::lunar::FromLunarToJdn(d, m, y, leap_);
                if (jdn > 0) {
                    int sy = 0, sm = 0, sd = 0;
                    model::lunar::JdnToDate(jdn, sy, sm, sd);
                    out.A(L"Quy đổi Dương lịch: ").N2(sd).C(L'/').N2(sm).C(L'/').N(sy);
                    return;
                }
            } else if (model::lunar::IsValidSolarDate(y, m, d)) {
                model::lunar::LunarDate l = model::lunar::ToLunar(y, m, d);
                out.A(L"Quy đổi Âm lịch: ");
                model::CalendarModel::FormatLunarFull(l, out);
                out.C(L' ');
                model::CalendarModel::FormatCanChiYear(l.year, out);
                return;
            }
        }
        out.A(L"Sự kiện 1 lần theo năm cụ thể (1950 \u2013 2150).");
    }

    void Submit() {
        if (!actions_ || !hwnd_) return;
        wchar_t name[96]{};
        if (edits_[0]) GetWindowTextW(edits_[0], name, 96);
        core::TrimWStr(name);
        if (!name[0]) {
            errMsg_.Clear();
            errMsg_.A(L"Vui lòng nhập tên sự kiện.");
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (edits_[0]) SetFocus(edits_[0]);
            return;
        }

        int d = ReadEditInt(edits_[1]);
        int m = ReadEditInt(edits_[2]);
        int y = repeat_ ? 0 : ReadEditInt(edits_[3]);

        if (m < 1 || m > 12) {
            errMsg_.Clear();
            errMsg_.A(L"Tháng phải nằm trong khoảng 1 \u2013 12.");
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (edits_[2]) SetFocus(edits_[2]);
            return;
        }
        if (isLunar_ && (d < 1 || d > 30)) {
            errMsg_.Clear();
            errMsg_.A(L"Ngày âm lịch phải từ 1 đến 30.");
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (edits_[1]) SetFocus(edits_[1]);
            return;
        }
        if (!isLunar_ && (d < 1 || d > 31)) {
            errMsg_.Clear();
            errMsg_.A(L"Ngày dương lịch phải từ 1 đến 31.");
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (edits_[1]) SetFocus(edits_[1]);
            return;
        }

        bool leap = isLunar_ && leap_;
        if (!repeat_) {
            if (y < model::CalendarModel::kMinYear || y > model::CalendarModel::kMaxYear) {
                errMsg_.Clear();
                errMsg_.A(L"Nhập năm trong khoảng 1950 \u2013 2150.");
                InvalidateRect(hwnd_, nullptr, FALSE);
                if (edits_[3]) SetFocus(edits_[3]);
                return;
            }
            if (isLunar_) {
                if (model::lunar::FromLunarToJdn(d, m, y, leap) <= 0) {
                    errMsg_.Clear();
                    errMsg_.A(leap ? L"Năm này không có tháng nhuận đó (hoặc tháng thiếu)."
                                   : L"Ngày âm lịch này không tồn tại (tháng chỉ có 29 ngày).");
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    if (edits_[1]) SetFocus(edits_[1]);
                    return;
                }
            } else if (!model::lunar::IsValidSolarDate(y, m, d)) {
                errMsg_.Clear();
                errMsg_.A(L"Ngày dương lịch không tồn tại.");
                InvalidateRect(hwnd_, nullptr, FALSE);
                if (edits_[1]) SetFocus(edits_[1]);
                return;
            }
        } else if (!isLunar_ && !model::lunar::IsValidSolarDate(2024, m, d)) {
            errMsg_.Clear();
            errMsg_.A(L"Ngày dương lịch không tồn tại.");
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (edits_[1]) SetFocus(edits_[1]);
            return;
        }

        wchar_t err[128]{};
        bool ok = (editIndex_ >= 0)
            ? actions_->OnUpdateEvent(editIndex_, d, m, y, isLunar_, leap, name, err, 128)
            : actions_->OnSubmitNewEvent(d, m, y, isLunar_, leap, name, err, 128);
        if (!ok) {
            errMsg_.Clear();
            errMsg_.A(err[0] ? err : L"Không thể lưu sự kiện vào events.txt.");
            InvalidateRect(hwnd_, nullptr, FALSE);
            if (edits_[0]) SetFocus(edits_[0]);
            return;
        }
        DestroyWindow(hwnd_);
    }

    static LRESULT CALLBACK EditSubProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        HWND parent = GetParent(hwnd);
        auto* self = reinterpret_cast<AddEventDialogView*>(GetWindowLongPtrW(parent, GWLP_USERDATA));
        int idx = -1;
        WNDPROC orig = nullptr;
        if (self) {
            for (int i = 0; i < 4; ++i) {
                if (self->edits_[i] == hwnd) { idx = i; orig = self->origEditProcs_[i]; break; }
            }
        }
        if (msg == WM_NCDESTROY && orig) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(orig));
            if (self && idx >= 0) self->origEditProcs_[idx] = nullptr;
            return CallWindowProcW(orig, hwnd, msg, wp, lp);
        }
        if (self && msg == WM_KEYDOWN) {
            if (wp == VK_RETURN) { self->Submit(); return 0; }
            if (wp == VK_ESCAPE) { DestroyWindow(parent); return 0; }
            if (wp == VK_TAB && idx >= 0) {
                int activeCount = self->repeat_ ? 3 : 4;
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                int next = (idx + (shift ? activeCount - 1 : 1)) % activeCount;
                if (self->edits_[next]) {
                    SetFocus(self->edits_[next]);
                    SendMessageW(self->edits_[next], EM_SETSEL, 0, -1);
                }
                return 0;
            }
        }
        return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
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
            const wchar_t* title = (editIndex_ >= 0) ? L"Chỉnh sửa sự kiện" : L"Thêm sự kiện cá nhân";
            gfx::DrawStr(dc, fTitle_, t.text, title, R(kPad, 0, kW - 64.0, kHdrH), DT_LEFT | DT_VCENTER);

            RECT xRc = CloseRc();
            bool xHov = (hover_ == HIT_CLOSE);
            if (xHov) cv.FillRoundRect(xRc, 6.0f * sc, t.exitHoverBg);
            cv.DrawCloseGlyph(xRc, xHov ? RGB(255, 255, 255) : t.subtext, 4.3f * sc, 1.5f * sc);

            gfx::DrawStr(dc, fSub_, t.subtext, L"Tên sự kiện (VD: Giỗ ông nội, Sinh nhật mẹ):",
                         R(kPad + 2.0, 54.0, kW - 2.0 * kPad, 16.0), DT_LEFT | DT_VCENTER);
            RECT nameBox = NameBoxRc();
            cv.FillRoundRect(nameBox, 8.0f * sc, t.inputBg);
            cv.DrawRoundRect(nameBox, 8.0f * sc, t.link, 1.2f * sc);

            RECT sL = SegLunarRc(), sS = SegSolarRc();
            if (isLunar_) {
                cv.FillRoundRect(sL, 8.0f * sc, t.accent);
                gfx::DrawStr(dc, fBtn_, gfx::ContrastText(t.accent), L"Theo Âm lịch", sL, DT_CENTER | DT_VCENTER);
                cv.FillRoundRect(sS, 8.0f * sc, hover_ == HIT_SEG_SOLAR ? t.hover : t.cardBg);
                cv.DrawRoundRect(sS, 8.0f * sc, t.cardBorder, 1.0f * sc);
                gfx::DrawStr(dc, fText_, t.text, L"Theo Dương lịch", sS, DT_CENTER | DT_VCENTER);
            } else {
                cv.FillRoundRect(sL, 8.0f * sc, hover_ == HIT_SEG_LUNAR ? t.hover : t.cardBg);
                cv.DrawRoundRect(sL, 8.0f * sc, t.cardBorder, 1.0f * sc);
                gfx::DrawStr(dc, fText_, t.text, L"Theo Âm lịch", sL, DT_CENTER | DT_VCENTER);
                cv.FillRoundRect(sS, 8.0f * sc, t.accent);
                gfx::DrawStr(dc, fBtn_, gfx::ContrastText(t.accent), L"Theo Dương lịch", sS, DT_CENTER | DT_VCENTER);
            }

            gfx::DrawStr(dc, fSub_, t.subtext, L"Ngày", R(kPad + 2.0, 158.0, 68.0, 16.0), DT_LEFT | DT_VCENTER);
            gfx::DrawStr(dc, fSub_, t.subtext, L"Tháng", R(kPad + 82.0, 158.0, 68.0, 16.0), DT_LEFT | DT_VCENTER);
            gfx::DrawStr(dc, fSub_, repeat_ ? t.dim : t.subtext,
                         repeat_ ? L"Năm (tự lặp)" : L"Năm (1950-2150)",
                         R(kPad + 162.0, 158.0, 114.0, 16.0), DT_LEFT | DT_VCENTER);

            RECT dBox = DayBoxRc(), mBox = MonthBoxRc(), yBox = YearBoxRc();
            cv.FillRoundRect(dBox, 8.0f * sc, t.inputBg);
            cv.DrawRoundRect(dBox, 8.0f * sc, t.inputBorder, 1.1f * sc);
            cv.FillRoundRect(mBox, 8.0f * sc, t.inputBg);
            cv.DrawRoundRect(mBox, 8.0f * sc, t.inputBorder, 1.1f * sc);

            cv.FillRoundRect(yBox, 8.0f * sc, repeat_ ? t.pillBg : t.inputBg);
            cv.DrawRoundRect(yBox, 8.0f * sc, repeat_ ? t.divider : t.inputBorder, 1.1f * sc);

            RECT lpRc = LeapRc();
            if (isLunar_) {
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

            RECT rep = RepeatRowRc();
            if (hover_ == HIT_REPEAT) cv.FillRoundRect(rep, 7.0f * sc, t.hover);
            gfx::DrawStr(dc, fText_, t.text, L"Lặp lại hằng năm",
                         {rep.left + D(4.0), rep.top, rep.right - D(48.0), rep.bottom}, DT_LEFT | DT_VCENTER);
            RECT tog{rep.right - D(42.0), rep.top + D(6.0), rep.right - D(2.0), rep.top + D(26.0)};
            cv.DrawToggleSwitch(tog, repeat_, t.accent, t.toggleOffBg, t.toggleOffBorder, t.toggleOffKnob, sc);

            RECT hintRc = R(kPad + 2.0, 260.0, kW - 2.0 * kPad - 4.0, 20.0);
            if (errMsg_.n > 0) {
                gfx::DrawStr(dc, fSub_, t.red, errMsg_.s, hintRc, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            } else {
                core::Str hint;
                BuildPreviewHint(hint);
                gfx::DrawStr(dc, fSub_, t.link, hint.s, hintRc, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            }

            RECT bSave = SaveBtnRc(), bCan = CancelBtnRc();
            COLORREF saveBg = (hover_ == HIT_SAVE) ? gfx::Blend(t.accent, RGB(255, 255, 255), 26) : t.accent;
            cv.FillRoundRect(bSave, 8.0f * sc, saveBg);
            gfx::DrawStr(dc, fBtn_, gfx::ContrastText(saveBg),
                         (editIndex_ >= 0) ? L"Cập nhật" : L"Lưu sự kiện", bSave, DT_CENTER | DT_VCENTER);

            cv.FillRoundRect(bCan, 8.0f * sc, hover_ == HIT_CANCEL ? t.hover : t.cardBg);
            cv.DrawRoundRect(bCan, 8.0f * sc, hover_ == HIT_CANCEL ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fBtn_, t.text, L"Hủy", bCan, DT_CENTER | DT_VCENTER);
        }

        gfx::FrameRect1px(dc, client, t.border);
    }

    LRESULT HandleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CREATE: {
                CreateRes();
                if (theme_) core::ApplyDwmStyle(hwnd, theme_->dark, theme_->border);
                const int ids[4] = {ID_EDIT_NAME, ID_EDIT_DAY, ID_EDIT_MONTH, ID_EDIT_YEAR};
                const DWORD styles[4] = {
                    WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
                    WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER | WS_TABSTOP,
                    WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER | WS_TABSTOP,
                    WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER | WS_TABSTOP,
                };
                const int limits[4] = {90, 2, 2, 4};
                for (int i = 0; i < 4; ++i) {
                    edits_[i] = CreateWindowExW(0, L"EDIT", L"", styles[i], 0, 0, 10, 10, hwnd,
                                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ids[i])), inst_, nullptr);
                    if (edits_[i]) {
                        SendMessageW(edits_[i], EM_SETLIMITTEXT, limits[i], 0);
                        origEditProcs_[i] = reinterpret_cast<WNDPROC>(
                            SetWindowLongPtrW(edits_[i], GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubProc)));
                    }
                }
                LayoutEditControls();
                return 0;
            }
            case WM_COMMAND:
                if (!suppressChange_ && HIWORD(wp) == EN_CHANGE) {
                    int cid = LOWORD(wp);
                    if (cid == ID_EDIT_DAY || cid == ID_EDIT_MONTH || cid == ID_EDIT_YEAR) {
                        dateTouched_ = true;
                    }
                    errMsg_.Clear();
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
            case WM_CTLCOLORSTATIC:
                if (theme_ && reinterpret_cast<HWND>(lp) == edits_[3]) {
                    HDC hdc = reinterpret_cast<HDC>(wp);
                    SetTextColor(hdc, theme_->dim);
                    SetBkColor(hdc, theme_->pillBg);
                    return reinterpret_cast<LRESULT>(disabledEditBrush_);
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
                if (h == HIT_CLOSE || h == HIT_CANCEL) { DestroyWindow(hwnd); return 0; }
                if (h == HIT_SEG_LUNAR && !isLunar_) {
                    isLunar_ = true;
                    errMsg_.Clear();
                    if (hasTarget_ && !dateTouched_) {
                        suppressChange_ = true;
                        SetEditInt(edits_[1], initTarget_.lunar.day);
                        SetEditInt(edits_[2], initTarget_.lunar.month);
                        SetEditInt(edits_[3], initTarget_.lunar.year);
                        leap_ = initTarget_.lunar.leap;
                        suppressChange_ = false;
                    }
                } else if (h == HIT_SEG_SOLAR && isLunar_) {
                    isLunar_ = false;
                    leap_ = false;
                    errMsg_.Clear();
                    if (hasTarget_ && !dateTouched_) {
                        suppressChange_ = true;
                        SetEditInt(edits_[1], initTarget_.d);
                        SetEditInt(edits_[2], initTarget_.m);
                        SetEditInt(edits_[3], initTarget_.y);
                        suppressChange_ = false;
                    }
                } else if (h == HIT_LEAP && isLunar_) {
                    leap_ = !leap_;
                    errMsg_.Clear();
                } else if (h == HIT_REPEAT) {
                    repeat_ = !repeat_;
                    errMsg_.Clear();
                    SyncYearEnabled();
                } else if (h == HIT_SAVE) {
                    Submit();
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
                LayoutEditControls();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) DestroyWindow(hwnd);
                else if (wp == VK_RETURN) Submit();
                return 0;
            case WM_DESTROY:
                RestoreEditSubclasses();
                hwnd_ = nullptr;
                for (int i = 0; i < 4; ++i) edits_[i] = nullptr;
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
        auto* self = reinterpret_cast<AddEventDialogView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->HandleMsg(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE inst_ = nullptr;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND edits_[4]{};
    WNDPROC origEditProcs_[4]{};
    const Theme* theme_ = nullptr;
    const core::FontPrefs* fonts_ = nullptr;
    IAppActions* actions_ = nullptr;

    int editIndex_ = -1;
    model::DayCell initTarget_{};
    bool hasTarget_ = false;
    bool dateTouched_ = false;
    bool suppressChange_ = false;
    int defaultYear_ = 2026;
    core::Str initName_{};
    int initDay_ = 1, initMonth_ = 1, initYear_ = 2026;

    double scale_ = 1.0;
    bool isLunar_ = true;
    bool leap_ = false;
    bool repeat_ = true;
    int hover_ = HIT_NONE;
    bool tracking_ = false;
    core::Str errMsg_{};
    HFONT fTitle_ = nullptr, fText_ = nullptr, fSub_ = nullptr, fBtn_ = nullptr;
    HBRUSH editBrush_ = nullptr;
    HBRUSH disabledEditBrush_ = nullptr;
};

}
