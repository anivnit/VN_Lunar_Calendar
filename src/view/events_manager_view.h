#pragma once
#include <windows.h>
#include <windowsx.h>
#include "../core/str.h"
#include "../core/win_dpi.h"
#include "../core/gfx.h"
#include "../model/calendar_model.h"
#include "../model/event_store.h"
#include "theme.h"
#include "actions.h"

namespace view {

class EventsManagerView {
public:
    static constexpr const wchar_t* kClassName = L"VN_LunarCalendarEventsManager";
    static constexpr double kW = 492.0, kH = 500.0, kPad = 16.0, kHdrH = 46.0;
    static constexpr double kToolY = 54.0, kToolH = 32.0;
    static constexpr double kListY = 96.0, kListH = 340.0;
    static constexpr double kListPadV = 4.0, kRowH = 55.0;
    static constexpr UINT_PTR TIMER_STATUS = 101;

    static constexpr int HIT_NONE = -1;
    static constexpr int HIT_CLOSE = 1;
    static constexpr int HIT_BTN_ADD = 2;
    static constexpr int HIT_BTN_IMPORT = 3;
    static constexpr int HIT_BTN_EXPORT = 4;
    static constexpr int HIT_BTN_OPEN_FILE = 5;
    static constexpr int HIT_BTN_CLOSE = 6;
    static constexpr int HIT_ROW_BASE = 1000;
    static constexpr int HIT_EDIT_OFFSET = 1;
    static constexpr int HIT_DEL_OFFSET = 2;

    ~EventsManagerView() { Destroy(); }

    void Bind(HINSTANCE inst, HWND owner, const model::CalendarModel* cal,
              const model::EventStore* events, const Theme* theme,
              const core::FontPrefs* fonts, IAppActions* actions) {
        inst_ = inst;
        owner_ = owner;
        cal_ = cal;
        events_ = events;
        theme_ = theme;
        fonts_ = fonts;
        actions_ = actions;
    }

    static bool RegisterWindowClass(HINSTANCE inst, HICON icon, HCURSOR arrow) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpfnWndProc = StaticProc;
        wc.hInstance = inst;
        wc.hIcon = icon;
        wc.hCursor = arrow;
        wc.lpszClassName = kClassName;
        return RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }

    HWND Hwnd() const { return hwnd_; }

    void Show() {
        RebuildUpcoming();
        int x = 0, y = 0, w = 0, h = 0;
        core::CenterRectOnCursorMonitor(kW, kH, x, y, w, h, scale_);

        if (hwnd_ && IsWindow(hwnd_)) {
            CreateFonts();
            if (theme_) core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
            ClampScroll();
            SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW);
            SetForegroundWindow(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }

        hover_ = HIT_NONE;
        tracking_ = false;
        scrollY_ = 0.0;
        statusMsg_.Clear();
        statusErr_ = false;

        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName,
                                L"Quản lý sự kiện cá nhân", WS_POPUP, x, y, w, h,
                                owner_, nullptr, inst_, this);
        if (hwnd_) {
            ShowWindow(hwnd_, SW_SHOW);
            SetForegroundWindow(hwnd_);
        }
    }

    void Refresh() {
        RebuildUpcoming();
        ClampScroll();
        if (hwnd_ && IsWindow(hwnd_)) {
            if (theme_) core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void RefreshTheme() {
        if (!hwnd_ || !IsWindow(hwnd_) || !theme_) return;
        core::ApplyDwmStyle(hwnd_, theme_->dark, theme_->border);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void ShowStatus(const wchar_t* msg, bool isErr) {
        statusMsg_.Clear();
        if (msg) statusMsg_.A(msg);
        statusErr_ = isErr;
        if (hwnd_ && IsWindow(hwnd_)) {
            KillTimer(hwnd_, TIMER_STATUS);
            if (statusMsg_.n > 0) SetTimer(hwnd_, TIMER_STATUS, 5000, nullptr);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void Destroy() {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        ReleaseFonts();
    }

private:
    int D(double v) const { return static_cast<int>(v * scale_ + 0.5); }
    RECT R(double x, double y, double w, double h) const { return {D(x), D(y), D(x + w), D(y + h)}; }

    RECT CloseRc() const { return R(kW - 38.0, 9.0, 30.0, 28.0); }
    RECT BtnAddRc() const { return R(kPad, kToolY, 118.0, kToolH); }
    RECT BtnImportRc() const { return R(kPad + 126.0, kToolY, 80.0, kToolH); }
    RECT BtnExportRc() const { return R(kPad + 214.0, kToolY, 76.0, kToolH); }
    RECT BtnOpenFileRc() const { return R(kW - kPad - 110.0, kToolY, 110.0, kToolH); }
    RECT ListCardRc() const { return R(kPad, kListY, kW - 2.0 * kPad, kListH); }
    RECT ListViewportRc() const { return R(kPad + 1.0, kListY + kListPadV, kW - 2.0 * kPad - 2.0, kListH - 2.0 * kListPadV); }
    RECT BtnCloseRc() const { return R(kW - kPad - 88.0, kH - 48.0, 88.0, 34.0); }

    double ViewportDipH() const { return kListH - 2.0 * kListPadV; }
    double ContentDipH() const { return upcomingCount_ * kRowH; }
    double MaxScrollDip() const {
        double m = ContentDipH() - ViewportDipH();
        return m > 0.0 ? m : 0.0;
    }
    bool HasScrollbar() const { return MaxScrollDip() > 0.5; }

    RECT ScrollbarTrackRc() const {
        return R(kW - kPad - 12.0, kListY + kListPadV, 10.0, ViewportDipH());
    }

    void ScrollToClientY(int clientY) {
        double vpTop = kListY + kListPadV;
        double vpH = ViewportDipH();
        double maxSc = MaxScrollDip();
        if (maxSc <= 0.0 || vpH <= 0.0) return;
        double ratio = (clientY / scale_ - vpTop) / vpH;
        if (ratio < 0.0) ratio = 0.0;
        if (ratio > 1.0) ratio = 1.0;
        scrollY_ = ratio * maxSc;
        ClampScroll();
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void ClampScroll() {
        double m = MaxScrollDip();
        if (scrollY_ < 0.0) scrollY_ = 0.0;
        if (scrollY_ > m) scrollY_ = m;
    }

    RECT RowRc(int idx) const {
        double ry = kListY + kListPadV + idx * kRowH - scrollY_;
        double rw = kW - 2.0 * kPad - (HasScrollbar() ? 12.0 : 2.0);
        return R(kPad + 1.0, ry, rw, kRowH);
    }

    RECT RowDelBtnRc(const RECT& row) const {
        int bw = D(44.0), bh = D(24.0);
        int top = row.top + ((row.bottom - row.top) - bh) / 2;
        return {row.right - D(6.0) - bw, top, row.right - D(6.0), top + bh};
    }

    RECT RowEditBtnRc(const RECT& row) const {
        int bw = D(44.0), bh = D(24.0);
        int top = row.top + ((row.bottom - row.top) - bh) / 2;
        int right = row.right - D(56.0);
        return {right - bw, top, right, top + bh};
    }

    RECT RowBadgeRc(const RECT& row) const {
        int bw = D(96.0), bh = D(22.0);
        int top = row.top + ((row.bottom - row.top) - bh) / 2;
        int right = row.right - D(108.0);
        return {right - bw, top, right, top + bh};
    }

    void RebuildUpcoming() {
        upcomingCount_ = 0;
        if (!cal_ || !events_) return;
        upcomingCount_ = cal_->ComputeUpcomingEvents(*events_, cal_->TodayJdn(), upcoming_, model::kMaxEvents);
    }

    void ReleaseFonts() {
        HFONT* fs[] = {&fTitle_, &fSemi_, &fText_, &fSub_, &fBtn_, &fBadge_};
        for (HFONT* f : fs) { if (*f) { DeleteObject(*f); *f = nullptr; } }
    }

    void CreateFonts() {
        ReleaseFonts();
        if (!fonts_) return;
        auto mk = [&](double dip, int wt) {
            return CreateFontW(-D(dip), 0, 0, 0, wt, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, fonts_->ui);
        };
        fTitle_ = mk(15.0, FW_SEMIBOLD);
        fSemi_ = mk(13.0, FW_SEMIBOLD);
        fText_ = mk(12.5, FW_NORMAL);
        fSub_ = mk(11.5, FW_NORMAL);
        fBtn_ = mk(12.0, FW_SEMIBOLD);
        fBadge_ = mk(11.0, FW_SEMIBOLD);
    }

    int HitTest(int x, int y) const {
        POINT p{x, y};
        RECT r = CloseRc(); if (PtInRect(&r, p)) return HIT_CLOSE;
        r = BtnAddRc(); if (PtInRect(&r, p)) return HIT_BTN_ADD;
        r = BtnImportRc(); if (PtInRect(&r, p)) return HIT_BTN_IMPORT;
        r = BtnExportRc(); if (PtInRect(&r, p)) return HIT_BTN_EXPORT;
        r = BtnOpenFileRc(); if (PtInRect(&r, p)) return HIT_BTN_OPEN_FILE;
        r = BtnCloseRc(); if (PtInRect(&r, p)) return HIT_BTN_CLOSE;

        RECT vp = ListViewportRc();
        if (PtInRect(&vp, p) && upcomingCount_ > 0) {
            for (int i = 0; i < upcomingCount_; ++i) {
                RECT rr = RowRc(i);
                if (rr.bottom < vp.top || rr.top > vp.bottom) continue;
                if (PtInRect(&rr, p)) {
                    RECT delRc = RowDelBtnRc(rr);
                    if (PtInRect(&delRc, p)) return HIT_ROW_BASE + i * 3 + HIT_DEL_OFFSET;
                    RECT edRc = RowEditBtnRc(rr);
                    if (PtInRect(&edRc, p)) return HIT_ROW_BASE + i * 3 + HIT_EDIT_OFFSET;
                    return HIT_ROW_BASE + i * 3;
                }
            }
        }
        return HIT_NONE;
    }

    static void FormatEventSubtitle(const model::UserEvent& ev, const model::UpcomingEvent& ue, core::Str& out) {
        out.Clear();
        out.N(ev.day).C(L'/').N(ev.month);
        if (ev.isLunar && ev.leap) out.C(L'n');
        if (ev.year > 0) out.C(L'/').N(ev.year);
        out.A(ev.isLunar ? L" ÂL" : L" DL");
        out.A(ev.year == 0 ? L"  \u2022  Hằng năm" : L"  \u2022  Một lần");
        if (!ue.isPast && ue.targetJdn > 0 && (ev.year == 0 || ev.isLunar)) {
            int sy = 0, sm = 0, sd = 0;
            model::lunar::JdnToDate(ue.targetJdn, sy, sm, sd);
            out.A(L"  \u2192  ").N2(sd).C(L'/').N2(sm).C(L'/').N(sy);
        }
    }

    void Paint(HWND hwnd, HDC targetDC) {
        if (!theme_ || !events_) return;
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
            gfx::DrawStr(dc, fTitle_, t.text, L"Quản lý sự kiện cá nhân",
                         R(kPad, 0, 210.0, kHdrH), DT_LEFT | DT_VCENTER);

            core::Str cntStr;
            cntStr.N(events_->Count()).A(L" / ").N(model::kMaxEvents);
            RECT cntRc = R(kPad + 190.0, 14.0, 66.0, 19.0);
            cv.FillRoundRect(cntRc, 9.5f * sc, t.accent, 34);
            gfx::DrawStr(dc, fBadge_, t.link, cntStr.s, cntRc, DT_CENTER | DT_VCENTER);

            RECT xRc = CloseRc();
            bool xHov = (hover_ == HIT_CLOSE);
            if (xHov) cv.FillRoundRect(xRc, 6.0f * sc, t.exitHoverBg);
            cv.DrawCloseGlyph(xRc, xHov ? RGB(255, 255, 255) : t.subtext, 4.3f * sc, 1.5f * sc);

            RECT bAdd = BtnAddRc();
            COLORREF addBg = (hover_ == HIT_BTN_ADD) ? gfx::Blend(t.accent, RGB(255, 255, 255), 26) : t.accent;
            cv.FillRoundRect(bAdd, 8.0f * sc, addBg);
            gfx::DrawStr(dc, fBtn_, gfx::ContrastText(addBg), L"+ Thêm sự kiện", bAdd, DT_CENTER | DT_VCENTER);

            auto drawToolBtn = [&](const RECT& rc, int hitId, const wchar_t* label, bool isLink) {
                bool hov = (hover_ == hitId);
                cv.FillRoundRect(rc, 8.0f * sc, hov ? t.hover : (isLink ? t.pillBg : t.cardBg));
                cv.DrawRoundRect(rc, 8.0f * sc, hov ? t.link : t.cardBorder, 1.0f * sc);
                gfx::DrawStr(dc, isLink ? fSub_ : fBtn_, isLink ? t.link : t.text, label, rc, DT_CENTER | DT_VCENTER);
            };
            drawToolBtn(BtnImportRc(), HIT_BTN_IMPORT, L"Nhập file", false);
            drawToolBtn(BtnExportRc(), HIT_BTN_EXPORT, L"Sao lưu", false);
            drawToolBtn(BtnOpenFileRc(), HIT_BTN_OPEN_FILE, L"Mở events.txt", true);

            RECT card = ListCardRc();
            cv.FillRoundRect(card, 10.0f * sc, t.cardBg);
            cv.DrawRoundRect(card, 10.0f * sc, t.cardBorder, 1.0f * sc);
        }

        RECT vp = ListViewportRc();
        if (upcomingCount_ == 0) {
            gfx::Canvas emptyCv(dc);
            float cx = (vp.left + vp.right) * 0.5f;
            float cy = static_cast<float>(vp.top) + static_cast<float>(D(112.0));
            emptyCv.FillCircle(cx, cy, 24.0f * sc, t.accent, t.dark ? 42 : 28);
            RECT starRc{static_cast<int>(cx) - D(20.0), static_cast<int>(cy) - D(20.0),
                        static_cast<int>(cx) + D(20.0), static_cast<int>(cy) + D(20.0)};
            gfx::DrawStr(dc, fTitle_, t.link, L"\u2605", starRc, DT_CENTER | DT_VCENTER);
            gfx::DrawStr(dc, fSemi_, t.text, L"Chưa có sự kiện cá nhân nào",
                         {vp.left + D(24.0), vp.top + D(148.0), vp.right - D(24.0), vp.top + D(172.0)},
                         DT_CENTER | DT_VCENTER);
            gfx::DrawWrapStr(dc, fSub_, t.subtext,
                             L"Bấm \"+ Thêm sự kiện\" ở trên hoặc chuột phải vào một ngày trên lịch để lưu ngày giỗ, sinh nhật Âm / Dương lịch.",
                             {vp.left + D(44.0), vp.top + D(178.0), vp.right - D(44.0), vp.top + D(236.0)},
                             DT_CENTER);
        } else {
            int savedShape = SaveDC(dc);
            IntersectClipRect(dc, vp.left, vp.top, vp.right, vp.bottom);
            {
                gfx::Canvas listCv(dc);
                for (int i = 0; i < upcomingCount_; ++i) {
                    RECT row = RowRc(i);
                    if (row.bottom <= vp.top || row.top >= vp.bottom) continue;

                    const model::UpcomingEvent& ue = upcoming_[i];
                    int baseHit = HIT_ROW_BASE + i * 3;
                    bool rowHov = (hover_ >= baseHit && hover_ <= baseHit + 2);
                    bool editHov = (hover_ == baseHit + HIT_EDIT_OFFSET);
                    bool delHov = (hover_ == baseHit + HIT_DEL_OFFSET);

                    if (rowHov) {
                        RECT hr{row.left + D(4.0), row.top + D(3.0), row.right - D(2.0), row.bottom - D(3.0)};
                        listCv.FillRoundRect(hr, 7.0f * sc, t.hover);
                    }

                    RECT badgeRc = RowBadgeRc(row);
                    RECT editRc = RowEditBtnRc(row);
                    RECT delRc = RowDelBtnRc(row);

                    COLORREF bBg = t.pillBg, bBorder = t.cardBorder;
                    BYTE bAlpha = 255;
                    if (!ue.isPast) {
                        if (ue.daysUntil == 0) {
                            bBg = t.red;
                            bBorder = t.red;
                            bAlpha = t.dark ? 42 : 28;
                        } else if (ue.daysUntil <= 7) {
                            bBg = t.gold;
                            bBorder = t.gold;
                            bAlpha = t.dark ? 38 : 26;
                        }
                    }
                    listCv.FillRoundRect(badgeRc, 11.0f * sc, bBg, bAlpha);
                    listCv.DrawRoundRect(badgeRc, 11.0f * sc, bBorder, 1.0f * sc, bAlpha == 255 ? 255 : 170);

                    listCv.FillRoundRect(editRc, 6.0f * sc, editHov ? t.accent : t.pillBg);
                    if (!editHov) listCv.DrawRoundRect(editRc, 6.0f * sc, t.cardBorder, 1.0f * sc);

                    listCv.FillRoundRect(delRc, 6.0f * sc, delHov ? t.exitHoverBg : t.pillBg);
                    if (!delHov) listCv.DrawRoundRect(delRc, 6.0f * sc, t.cardBorder, 1.0f * sc);
                }
            }
            RestoreDC(dc, savedShape);

            int savedText = SaveDC(dc);
            IntersectClipRect(dc, vp.left, vp.top, vp.right, vp.bottom);
            for (int i = 0; i < upcomingCount_; ++i) {
                RECT row = RowRc(i);
                if (row.bottom <= vp.top || row.top >= vp.bottom) continue;

                const model::UpcomingEvent& ue = upcoming_[i];
                const model::UserEvent& ev = events_->At(ue.eventIndex);
                int baseHit = HIT_ROW_BASE + i * 3;
                bool editHov = (hover_ == baseHit + HIT_EDIT_OFFSET);
                bool delHov = (hover_ == baseHit + HIT_DEL_OFFSET);

                if (i > 0) {
                    gfx::FillRectSolid(dc, {row.left + D(12.0), row.top, row.right - D(8.0), row.top + 1}, t.divider);
                }

                RECT badgeRc = RowBadgeRc(row);
                RECT editRc = RowEditBtnRc(row);
                RECT delRc = RowDelBtnRc(row);

                int txL = row.left + D(12.0);
                int txR = badgeRc.left - D(10.0);
                gfx::DrawStr(dc, fSemi_, ue.isPast ? t.subtext : t.text, ev.name,
                             {txL, row.top + D(7.0), txR, row.top + D(27.0)},
                             DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

                core::Str sub;
                FormatEventSubtitle(ev, ue, sub);
                gfx::DrawStr(dc, fSub_, ue.isPast ? t.dim : t.subtext, sub.s,
                             {txL, row.top + D(29.0), txR, row.top + D(47.0)},
                             DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

                core::Str bTxt;
                COLORREF bFg = t.subtext;
                if (ue.isPast) {
                    bTxt.A(L"Đã qua");
                    bFg = t.dim;
                } else if (ue.daysUntil == 0) {
                    bTxt.A(L"Hôm nay");
                    bFg = t.red;
                } else if (ue.daysUntil == 1) {
                    bTxt.A(L"Ngày mai");
                    bFg = t.gold;
                } else if (ue.daysUntil <= 7) {
                    bTxt.A(L"Còn ").N(ue.daysUntil).A(L" ngày");
                    bFg = t.gold;
                } else {
                    bTxt.A(L"Còn ").N(ue.daysUntil).A(L" ngày");
                }
                gfx::DrawStr(dc, fBadge_, bFg, bTxt.s, badgeRc, DT_CENTER | DT_VCENTER);
                gfx::DrawStr(dc, fBadge_, editHov ? gfx::ContrastText(t.accent) : t.text,
                             L"Sửa", editRc, DT_CENTER | DT_VCENTER);
                gfx::DrawStr(dc, fBadge_, delHov ? RGB(255, 255, 255) : t.subtext,
                             L"Xóa", delRc, DT_CENTER | DT_VCENTER);
            }
            RestoreDC(dc, savedText);
        }

        {
            gfx::Canvas cv(dc);
            if (HasScrollbar()) {
                double maxSc = MaxScrollDip();
                double vpH = ViewportDipH();
                double ratio = vpH / ContentDipH();
                double thumbH = vpH * ratio;
                if (thumbH < 28.0) thumbH = 28.0;
                double trackH = vpH - thumbH;
                double thumbY = kListY + kListPadV + (maxSc > 0.0 ? (scrollY_ / maxSc) * trackH : 0.0);
                RECT sbTrack = R(kW - kPad - 8.0, kListY + kListPadV, 4.0, vpH);
                RECT sbThumb = R(kW - kPad - 8.0, thumbY, 4.0, thumbH);
                cv.FillRoundRect(sbTrack, 2.0f * sc, t.divider, 100);
                cv.FillRoundRect(sbThumb, 2.0f * sc, t.subtext, 175);
            }

            RECT footRc = R(kPad + 2.0, kH - 46.0, kW - 2.0 * kPad - 98.0, 30.0);
            if (statusMsg_.n > 0) {
                gfx::DrawStr(dc, fSub_, statusErr_ ? t.red : t.emerald, statusMsg_.s,
                             footRc, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            } else {
                gfx::DrawStr(dc, fSub_, t.subtext, events_->Path(),
                             footRc, DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
            }

            RECT bClose = BtnCloseRc();
            cv.FillRoundRect(bClose, 8.0f * sc, hover_ == HIT_BTN_CLOSE ? t.hover : t.cardBg);
            cv.DrawRoundRect(bClose, 8.0f * sc, hover_ == HIT_BTN_CLOSE ? t.link : t.cardBorder, 1.0f * sc);
            gfx::DrawStr(dc, fBtn_, t.text, L"Đóng", bClose, DT_CENTER | DT_VCENTER);
        }

        gfx::FrameRect1px(dc, client, t.border);
    }

    void ScrollBy(double deltaDip) {
        if (!HasScrollbar()) return;
        double old = scrollY_;
        scrollY_ += deltaDip;
        ClampScroll();
        if (scrollY_ != old && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }

    LRESULT HandleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_CREATE:
                CreateFonts();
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
                if (draggingScroll_) {
                    ScrollToClientY(GET_Y_LPARAM(lp));
                    return 0;
                }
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
            case WM_LBUTTONDOWN: {
                if (HasScrollbar()) {
                    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                    RECT sb = ScrollbarTrackRc();
                    if (PtInRect(&sb, pt)) {
                        draggingScroll_ = true;
                        SetCapture(hwnd);
                        ScrollToClientY(pt.y);
                        return 0;
                    }
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                draggingScroll_ = false;
                return 0;
            case WM_MOUSEWHEEL: {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                ScrollBy(delta > 0 ? -kRowH : kRowH);
                return 0;
            }
            case WM_LBUTTONDBLCLK: {
                if (!actions_) return 0;
                int h = HitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (h >= HIT_ROW_BASE) {
                    int rowIdx = (h - HIT_ROW_BASE) / 3;
                    int sub = (h - HIT_ROW_BASE) % 3;
                    if (sub == 0 && rowIdx >= 0 && rowIdx < upcomingCount_) {
                        suppressNextUp_ = true;
                        actions_->OnOpenAddEventDialog(nullptr, upcoming_[rowIdx].eventIndex);
                        return 0;
                    }
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                if (draggingScroll_) {
                    draggingScroll_ = false;
                    ReleaseCapture();
                    return 0;
                }
                if (suppressNextUp_) { suppressNextUp_ = false; return 0; }
                if (!actions_) return 0;
                int h = HitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (h == HIT_CLOSE || h == HIT_BTN_CLOSE) { DestroyWindow(hwnd); return 0; }
                if (h == HIT_BTN_ADD) { actions_->OnOpenAddEventDialog(nullptr, -1); return 0; }
                if (h == HIT_BTN_IMPORT) { actions_->OnImportEvents(hwnd); return 0; }
                if (h == HIT_BTN_EXPORT) { actions_->OnExportEvents(hwnd); return 0; }
                if (h == HIT_BTN_OPEN_FILE) { actions_->OnOpenEventsFile(); return 0; }
                if (h >= HIT_ROW_BASE) {
                    int rowIdx = (h - HIT_ROW_BASE) / 3;
                    int sub = (h - HIT_ROW_BASE) % 3;
                    if (rowIdx >= 0 && rowIdx < upcomingCount_) {
                        const model::UpcomingEvent& ue = upcoming_[rowIdx];
                        if (sub == HIT_EDIT_OFFSET) {
                            actions_->OnOpenAddEventDialog(nullptr, ue.eventIndex);
                        } else if (sub == HIT_DEL_OFFSET) {
                            actions_->OnDeleteEvent(ue.eventIndex);
                        } else if (!ue.isPast && ue.targetJdn > 0) {
                            actions_->OnOpenCalendar(ue.targetJdn);
                        }
                    }
                }
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) DestroyWindow(hwnd);
                else if (wp == VK_UP) ScrollBy(-kRowH);
                else if (wp == VK_DOWN) ScrollBy(kRowH);
                else if (wp == VK_PRIOR) ScrollBy(-ViewportDipH());
                else if (wp == VK_NEXT) ScrollBy(ViewportDipH());
                else if (wp == VK_HOME) { scrollY_ = 0.0; InvalidateRect(hwnd, nullptr, FALSE); }
                else if (wp == VK_END) { scrollY_ = MaxScrollDip(); InvalidateRect(hwnd, nullptr, FALSE); }
                return 0;
            case WM_TIMER:
                if (wp == TIMER_STATUS) {
                    KillTimer(hwnd, TIMER_STATUS);
                    statusMsg_.Clear();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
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
                CreateFonts();
                const RECT* sug = reinterpret_cast<const RECT*>(lp);
                SetWindowPos(hwnd, nullptr, sug->left, sug->top, D(kW), D(kH), SWP_NOZORDER | SWP_NOACTIVATE);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_DESTROY:
                KillTimer(hwnd, TIMER_STATUS);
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
        auto* self = reinterpret_cast<EventsManagerView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->HandleMsg(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE inst_ = nullptr;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    const model::CalendarModel* cal_ = nullptr;
    const model::EventStore* events_ = nullptr;
    const Theme* theme_ = nullptr;
    const core::FontPrefs* fonts_ = nullptr;
    IAppActions* actions_ = nullptr;

    model::UpcomingEvent upcoming_[model::kMaxEvents]{};
    int upcomingCount_ = 0;

    double scale_ = 1.0;
    double scrollY_ = 0.0;
    int hover_ = HIT_NONE;
    bool tracking_ = false;
    bool suppressNextUp_ = false;
    bool draggingScroll_ = false;
    core::Str statusMsg_{};
    bool statusErr_ = false;
    HFONT fTitle_ = nullptr, fSemi_ = nullptr, fText_ = nullptr, fSub_ = nullptr, fBtn_ = nullptr, fBadge_ = nullptr;
};

}
