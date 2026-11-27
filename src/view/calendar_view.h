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

class CalendarView {
public:
    static constexpr double kWidthDip = 380.0;
    static constexpr double kMargin = 16.0;
    static constexpr double kHdrH = 116.0;
    static constexpr double kTimeY = 10.0, kTimeH = 46.0;
    static constexpr double kDateY = 60.0, kDateH = 20.0;
    static constexpr double kCanChiY = 82.0, kCanChiH = 19.0;
    static constexpr double kNavY = 124.0, kNavH = 32.0;
    static constexpr double kWdY = 162.0, kWdH = 20.0;
    static constexpr double kGridY = 186.0, kCellH = 45.0;
    static constexpr double kInfoY = 464.0;
    static constexpr double kFootH = 32.0;

    static constexpr int HIT_NONE = -1;
    static constexpr int HIT_PREV = 100;
    static constexpr int HIT_NEXT = 101;
    static constexpr int HIT_FOOT_DATETIME = 102;
    static constexpr int HIT_MONTH_TITLE = 103;
    static constexpr int HIT_TODAY_BTN = 104;
    static constexpr int HIT_HEADER_TODAY = 105;
    static constexpr int HIT_FOOT_COPY = 106;
    static constexpr int HIT_FOOT_SETTINGS = 107;
    static constexpr int HIT_FOOT_CONVERTER = 108;
    static constexpr int HIT_PICKER_BASE = 200;

    ~CalendarView() { ReleaseResources(); }

    void Bind(HWND hwnd, const core::FontPrefs* fonts, IAppActions* actions) {
        hwnd_ = hwnd;
        fonts_ = fonts;
        actions_ = actions;
    }

    HWND Hwnd() const { return hwnd_; }
    bool IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }
    int HoverHit() const { return hover_; }
    double Scale() const { return scale_; }
    int S(double dip) const { return static_cast<int>(dip * scale_ + 0.5); }

    double InfoCardHeightDip(const model::AppSettings& cfg) const { return cfg.showHoangDao ? 104.0 : 84.0; }
    double FootTopDip(const model::AppSettings& cfg) const { return kInfoY + InfoCardHeightDip(cfg) + 8.0; }
    double TotalHeightDip(const model::AppSettings& cfg) const { return FootTopDip(cfg) + kFootH + 8.0; }

    void SetCopiedToast(bool on) { copiedToast_ = on; }

    bool PrepareSurface(double scale, const model::AppSettings& cfg, int& outW, int& outH) {
        scale_ = scale > 0.0 ? scale : 1.0;
        outW = S(kWidthDip);
        outH = S(TotalHeightDip(cfg));
        return AcquireResources(outW, outH);
    }

    void ReleaseResources() {
        HFONT* all[] = {&fTime_, &fDate_, &fMonth_, &fDay_, &fDaySemi_,
                        &fLunar_, &fLunarBold_, &fSmall_, &fSmallSemi_, &fBadge_};
        for (HFONT* f : all) {
            if (*f) { DeleteObject(*f); *f = nullptr; }
        }
        if (memDC_) {
            if (memOld_) SelectObject(memDC_, memOld_);
            DeleteDC(memDC_);
            memDC_ = nullptr;
        }
        if (memBmp_) {
            DeleteObject(memBmp_);
            memBmp_ = nullptr;
        }
        memOld_ = nullptr;
        bufW_ = bufH_ = 0;
    }

    void ResetTransientState() {
        hover_ = HIT_NONE;
        tracking_ = false;
        copiedToast_ = false;
    }

    void Render(const model::CalendarModel& cal, const model::AppSettings& cfg,
                const model::EventStore& events, const Theme& t, const wchar_t* clockText = nullptr) {
        if (!memDC_) return;
        HDC dc = memDC_;
        float sc = static_cast<float>(scale_);

        RECT all{0, 0, bufW_, bufH_};
        gfx::FillRectSolid(dc, all, t.bg);
        SetBkMode(dc, TRANSPARENT);

        wchar_t buf[128]{};
        const wchar_t* timeStr = clockText;
        if (!timeStr || !timeStr[0]) {
            SYSTEMTIME now;
            GetLocalTime(&now);
            GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &now, nullptr, buf, 128);
            timeStr = buf;
        }

        {
            gfx::Canvas cv(dc);

            gfx::FillRectSolid(dc, RectDip(0, 0, kWidthDip, kHdrH), t.headerBg);
            gfx::FillRectSolid(dc, RectDip(0, kHdrH, kWidthDip, 1.0), t.divider);

            gfx::DrawStr(dc, fTime_, t.text, timeStr,
                         RectDip(kMargin, kTimeY, kWidthDip - 2.0 * kMargin - 124.0, kTimeH),
                         DT_LEFT | DT_VCENTER);

            const auto& todayL = cal.TodayLunar();
            RECT badgeRc = LunarBadgeRect();
            BYTE badgeAlpha = (hover_ == HIT_HEADER_TODAY) ? 56 : 36;
            cv.FillRoundRect(badgeRc, 14.0f * sc, t.accent, badgeAlpha);
            cv.DrawRoundRect(badgeRc, 14.0f * sc, t.link, 1.0f * sc, 130);
            core::Str badgeText;
            if (todayL.day == 1) {
                badgeText.A(L"Mùng 1/").N(todayL.month);
                if (todayL.leap) badgeText.C(L'n');
            } else if (todayL.day == 15) {
                badgeText.A(L"Rằm ").N(todayL.day).C(L'/').N(todayL.month);
            } else {
                model::CalendarModel::FormatLunarFull(todayL, badgeText);
                badgeText.A(L" ÂL");
            }
            gfx::DrawStr(dc, fBadge_, t.link, badgeText.s, badgeRc, DT_CENTER | DT_VCENTER);

            int daysToTet = cal.DaysToTet();
            if ((todayL.month == 1 && !todayL.leap && todayL.day >= 1 && todayL.day <= 4) ||
                (daysToTet > 0 && daysToTet <= 99)) {
                RECT tetRc = RectDip(kWidthDip - kMargin - 118.0, 47.0, 118.0, 21.0);
                cv.FillRoundRect(tetRc, 10.5f * sc, t.red, t.dark ? 38 : 26);
                core::Str tetStr;
                if (todayL.month == 1 && !todayL.leap && todayL.day <= 4) {
                    tetStr.A(L"Chúc Mừng Năm Mới");
                } else {
                    tetStr.A(L"Tết: còn ").N(daysToTet).A(L" ngày");
                }
                gfx::DrawStr(dc, fLunarBold_, t.red, tetStr.s, tetRc, DT_CENTER | DT_VCENTER);
            }

            cal.FormatLongDate(cal.TodayYear(), cal.TodayMonth(), cal.TodayDay(), cfg.vnDates, buf, 128);
            COLORREF dateCol = (hover_ == HIT_HEADER_TODAY) ? gfx::Blend(t.link, t.text, 70) : t.link;
            gfx::DrawStr(dc, fDate_, dateCol, buf,
                         RectDip(kMargin, kDateY, kWidthDip - 2.0 * kMargin - 122.0, kDateH),
                         DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

            core::Str canChi;
            model::CalendarModel::FormatCanChiLine(cal.TodayJdn(), todayL, canChi);
            gfx::DrawStr(dc, fSmall_, t.subtext, canChi.s,
                         RectDip(kMargin, kCanChiY, kWidthDip - 2.0 * kMargin, kCanChiH),
                         DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

            core::Str navTitle;
            if (cal.Mode() == model::ViewMode::Days) {
                cal.FormatMonthYearTitle(cal.ViewYear(), cal.ViewMonth(), cfg.vnDates, buf, 128);
                navTitle.A(buf);
            } else if (cal.Mode() == model::ViewMode::Months) {
                navTitle.A(L"Năm ").N(cal.ViewYear());
            } else {
                int endY = cal.YearPageStart() + 11;
                if (endY > model::CalendarModel::kMaxYear) endY = model::CalendarModel::kMaxYear;
                navTitle.N(cal.YearPageStart()).A(L" \u2013 ").N(endY);
            }
            {
                HGDIOBJ oldF = SelectObject(dc, fMonth_);
                SIZE tsz{};
                GetTextExtentPoint32W(dc, navTitle.s, navTitle.n, &tsz);
                SelectObject(dc, oldF);
                navTitleWidthPx_ = tsz.cx + S(32.0);
            }
            RECT mtRc = MonthTitleRect(cal);
            if (hover_ == HIT_MONTH_TITLE) cv.FillRoundRect(mtRc, 7.0f * sc, t.hover);
            RECT mtTextRc{mtRc.left + S(6.0), mtRc.top, mtRc.right - S(22.0), mtRc.bottom};
            gfx::DrawStr(dc, fMonth_, t.text, navTitle.s, mtTextRc, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            RECT mtChevRc{mtRc.right - S(22.0), mtRc.top, mtRc.right - S(4.0), mtRc.bottom};
            cv.DrawChevron(mtChevRc, cal.Mode() == model::ViewMode::Years ? 0 : 1, t.subtext, 3.6f * sc, 1.4f * sc);

            if (!cal.IsViewingCurrentMonth()) {
                RECT tbRc = TodayBtnRect();
                cv.FillRoundRect(tbRc, 13.0f * sc, hover_ == HIT_TODAY_BTN ? t.hover : t.pillBg);
                cv.DrawRoundRect(tbRc, 13.0f * sc, t.cardBorder, 1.0f * sc);
                gfx::DrawStr(dc, fBadge_, t.link, L"Hôm nay", tbRc, DT_CENTER | DT_VCENTER);
            }

            RECT pr = PrevRect(), nr = NextRect();
            if (hover_ == HIT_PREV) cv.FillRoundRect(pr, 7.0f * sc, t.hover);
            if (hover_ == HIT_NEXT) cv.FillRoundRect(nr, 7.0f * sc, t.hover);
            cv.DrawChevron(pr, 0, t.text, 4.5f * sc, 1.5f * sc);
            cv.DrawChevron(nr, 1, t.text, 4.5f * sc, 1.5f * sc);

            if (cal.Mode() == model::ViewMode::Days) {
                RenderDaysGrid(dc, cv, cal, cfg, t, sc);
            } else if (cal.Mode() == model::ViewMode::Months) {
                RenderMonthsPicker(dc, cv, cal, t, sc);
            } else {
                RenderYearsPicker(dc, cv, cal, t, sc);
            }

            RenderInfoCard(dc, cv, cal, cfg, events, t, sc);

            RECT fConv = FootConverterRect(cfg);
            if (hover_ == HIT_FOOT_CONVERTER) cv.FillRoundRect(fConv, 6.0f * sc, t.hover);
            gfx::DrawStr(dc, fSmallSemi_, t.link, L"Đổi ngày", fConv, DT_CENTER | DT_VCENTER);

            RECT fDt = FootDateTimeRect(cfg);
            if (hover_ == HIT_FOOT_DATETIME) cv.FillRoundRect(fDt, 6.0f * sc, t.hover);
            gfx::DrawStr(dc, fSmall_, t.subtext, L"Ngày & giờ", fDt, DT_CENTER | DT_VCENTER);

            RECT fCopy = FootCopyRect(cfg);
            if (copiedToast_) {
                cv.FillRoundRect(fCopy, 6.0f * sc, t.accent);
                gfx::DrawStr(dc, fBadge_, gfx::ContrastText(t.accent), L"Đã chép!", fCopy, DT_CENTER | DT_VCENTER);
            } else {
                if (hover_ == HIT_FOOT_COPY) cv.FillRoundRect(fCopy, 6.0f * sc, t.hover);
                gfx::DrawStr(dc, fSmall_, t.subtext, L"Sao chép", fCopy, DT_CENTER | DT_VCENTER);
            }

            RECT fCfg = FootSettingsRect(cfg);
            if (hover_ == HIT_FOOT_SETTINGS) cv.FillRoundRect(fCfg, 6.0f * sc, t.hover);
            gfx::DrawStr(dc, fSmall_, t.subtext, L"Cấu hình", fCfg, DT_CENTER | DT_VCENTER);
        }

        gfx::FrameRect1px(dc, all, t.border);
    }

    void PaintTo(HDC targetDC) const {
        if (memDC_) BitBlt(targetDC, 0, 0, bufW_, bufH_, memDC_, 0, 0, SRCCOPY);
    }

    void Invalidate() const {
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }

    bool HandleMouseMove(int x, int y, const model::CalendarModel& cal, const model::AppSettings& cfg) {
        if (!tracking_ && hwnd_) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
            TrackMouseEvent(&tme);
            tracking_ = true;
        }
        int hit = HitTest(x, y, cal, cfg);
        if (hit != hover_) {
            hover_ = hit;
            return true;
        }
        return false;
    }

    bool HandleMouseLeave() {
        tracking_ = false;
        if (hover_ != HIT_NONE) {
            hover_ = HIT_NONE;
            return true;
        }
        return false;
    }

    void HandleLeftClick(int x, int y, const model::CalendarModel& cal, const model::AppSettings& cfg,
                         const model::EventStore& events) {
        if (!actions_) return;
        int hit = HitTest(x, y, cal, cfg);
        if (hit == HIT_PREV) actions_->OnCalendarNavigate(-1);
        else if (hit == HIT_NEXT) actions_->OnCalendarNavigate(1);
        else if (hit == HIT_TODAY_BTN || hit == HIT_HEADER_TODAY) actions_->OnCalendarGoToday();
        else if (hit == HIT_MONTH_TITLE) { hover_ = HIT_NONE; actions_->OnCalendarCycleViewMode(); }
        else if (hit == HIT_FOOT_CONVERTER) {
            model::DayCell active = cal.ActiveInfoCell(hover_, events);
            actions_->OnOpenConverter(&active);
        }
        else if (hit == HIT_FOOT_DATETIME) actions_->OnCalendarOpenDateTimeSettings();
        else if (hit == HIT_FOOT_COPY) actions_->OnCalendarCopyActive();
        else if (hit == HIT_FOOT_SETTINGS) actions_->OnOpenSettings();
        else if (hit >= HIT_PICKER_BASE && hit < HIT_PICKER_BASE + 12) {
            int idx = hit - HIT_PICKER_BASE;
            hover_ = HIT_NONE;
            if (cal.Mode() == model::ViewMode::Months) actions_->OnCalendarPickMonth(idx + 1);
            else if (cal.Mode() == model::ViewMode::Years) actions_->OnCalendarPickYear(cal.YearPageStart() + idx);
        } else if (hit >= 0 && hit < 42) {
            actions_->OnCalendarSelectCell(hit);
        }
    }

    void HandleRightClick(int x, int y, const model::CalendarModel& cal, const model::AppSettings& cfg,
                          const model::EventStore& events) {
        if (!actions_) return;
        int hit = HitTest(x, y, cal, cfg);
        if (hit >= 0 && hit < 42) actions_->OnCalendarSelectCell(hit);
        model::DayCell active = cal.ActiveInfoCell(hit >= 0 && hit < 42 ? hit : hover_, events);
        actions_->OnCalendarContextMenu(active);
    }

    void HandleKeyDown(WPARAM wp, model::ViewMode mode) {
        if (!actions_) return;
        if (wp == VK_ESCAPE) {
            actions_->OnCalendarBackOrHide();
        } else if (wp == VK_HOME) {
            hover_ = HIT_NONE;
            actions_->OnCalendarGoToday();
        } else if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            actions_->OnCalendarCopyActive();
        } else if (wp == VK_PRIOR) {
            hover_ = HIT_NONE;
            actions_->OnCalendarNavigate(-1);
        } else if (wp == VK_NEXT) {
            hover_ = HIT_NONE;
            actions_->OnCalendarNavigate(1);
        } else if (mode == model::ViewMode::Days) {
            if (wp == VK_LEFT) { hover_ = HIT_NONE; actions_->OnCalendarMoveSelection(-1); }
            else if (wp == VK_RIGHT) { hover_ = HIT_NONE; actions_->OnCalendarMoveSelection(1); }
            else if (wp == VK_UP) { hover_ = HIT_NONE; actions_->OnCalendarMoveSelection(-7); }
            else if (wp == VK_DOWN) { hover_ = HIT_NONE; actions_->OnCalendarMoveSelection(7); }
            else if (wp == VK_RETURN) { actions_->OnCalendarActivateSelected(); }
        } else {
            if (wp == VK_LEFT || wp == VK_UP) { hover_ = HIT_NONE; actions_->OnCalendarNavigate(-1); }
            else if (wp == VK_RIGHT || wp == VK_DOWN) { hover_ = HIT_NONE; actions_->OnCalendarNavigate(1); }
            else if (wp == VK_RETURN) { actions_->OnCalendarActivateSelected(); }
        }
    }

private:
    RECT RectDip(double x, double y, double w, double h) const {
        return {S(x), S(y), S(x + w), S(y + h)};
    }

    RECT CellRect(int idx) const {
        int row = idx / 7, col = idx % 7;
        double cw = (kWidthDip - 2.0 * kMargin) / 7.0;
        return {S(kMargin + col * cw), S(kGridY + row * kCellH),
                S(kMargin + (col + 1) * cw), S(kGridY + (row + 1) * kCellH)};
    }

    RECT PickerTileRect(int idx) const {
        int row = idx / 4, col = idx % 4;
        double tw = (kWidthDip - 2.0 * kMargin) / 4.0;
        double th = 264.0 / 3.0;
        double y0 = 178.0;
        return {S(kMargin + col * tw + 4.0), S(y0 + row * th + 5.0),
                S(kMargin + (col + 1) * tw - 4.0), S(y0 + (row + 1) * th - 5.0)};
    }

    RECT HeaderTodayArea() const { return RectDip(kMargin - 4.0, 12.0, kWidthDip - 2.0 * kMargin + 8.0, 96.0); }
    RECT LunarBadgeRect() const { return RectDip(kWidthDip - kMargin - 118.0, 14.0, 118.0, 28.0); }
    RECT MonthTitleRect(const model::CalendarModel& cal) const {
        int w = navTitleWidthPx_ > 0 ? navTitleWidthPx_ : S(168.0);
        int maxW = S(cal.IsViewingCurrentMonth() ? 244.0 : 188.0);
        if (w > maxW) w = maxW;
        return {S(kMargin - 4.0), S(kNavY), S(kMargin - 4.0) + w, S(kNavY + kNavH)};
    }
    RECT TodayBtnRect() const { return RectDip(kWidthDip - kMargin - 144.0, kNavY + 2.0, 72.0, kNavH - 4.0); }
    RECT PrevRect() const { return RectDip(kWidthDip - kMargin - 66.0, kNavY + 1.0, 31.0, kNavH - 2.0); }
    RECT NextRect() const { return RectDip(kWidthDip - kMargin - 31.0, kNavY + 1.0, 31.0, kNavH - 2.0); }

    RECT FootConverterRect(const model::AppSettings& cfg) const { return RectDip(kMargin - 4.0, FootTopDip(cfg) + 2.0, 74.0, kFootH - 4.0); }
    RECT FootDateTimeRect(const model::AppSettings& cfg) const { return RectDip(kMargin + 74.0, FootTopDip(cfg) + 2.0, 88.0, kFootH - 4.0); }
    RECT FootCopyRect(const model::AppSettings& cfg) const { return RectDip(kWidthDip - kMargin - 150.0, FootTopDip(cfg) + 2.0, 74.0, kFootH - 4.0); }
    RECT FootSettingsRect(const model::AppSettings& cfg) const { return RectDip(kWidthDip - kMargin - 72.0, FootTopDip(cfg) + 2.0, 74.0, kFootH - 4.0); }

    int HitTest(int x, int y, const model::CalendarModel& cal, const model::AppSettings& cfg) const {
        POINT p{x, y};
        RECT r = PrevRect(); if (PtInRect(&r, p)) return HIT_PREV;
        r = NextRect(); if (PtInRect(&r, p)) return HIT_NEXT;
        if (!cal.IsViewingCurrentMonth()) {
            r = TodayBtnRect();
            if (PtInRect(&r, p)) return HIT_TODAY_BTN;
        }
        r = MonthTitleRect(cal); if (PtInRect(&r, p)) return HIT_MONTH_TITLE;
        r = FootConverterRect(cfg); if (PtInRect(&r, p)) return HIT_FOOT_CONVERTER;
        r = FootDateTimeRect(cfg); if (PtInRect(&r, p)) return HIT_FOOT_DATETIME;
        r = FootCopyRect(cfg); if (PtInRect(&r, p)) return HIT_FOOT_COPY;
        r = FootSettingsRect(cfg); if (PtInRect(&r, p)) return HIT_FOOT_SETTINGS;
        r = HeaderTodayArea(); if (PtInRect(&r, p)) return HIT_HEADER_TODAY;

        if (cal.Mode() == model::ViewMode::Days) {
            for (int i = 0; i < 42; ++i) {
                r = CellRect(i);
                if (PtInRect(&r, p)) return i;
            }
        } else {
            for (int i = 0; i < 12; ++i) {
                r = PickerTileRect(i);
                if (PtInRect(&r, p)) return HIT_PICKER_BASE + i;
            }
        }
        return HIT_NONE;
    }

    HFONT MakeFont(double heightDip, int weight, const wchar_t* face) const {
        return CreateFontW(-S(heightDip), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, face);
    }

    bool AcquireResources(int w, int h) {
        ReleaseResources();
        if (!fonts_) return false;
        fTime_ = MakeFont(40.0, FW_LIGHT, fonts_->display);
        fDate_ = MakeFont(13.5, FW_SEMIBOLD, fonts_->ui);
        fMonth_ = MakeFont(15.5, FW_SEMIBOLD, fonts_->ui);
        fDay_ = MakeFont(15.0, FW_NORMAL, fonts_->ui);
        fDaySemi_ = MakeFont(15.0, FW_SEMIBOLD, fonts_->ui);
        fLunar_ = MakeFont(10.5, FW_NORMAL, fonts_->ui);
        fLunarBold_ = MakeFont(10.5, FW_SEMIBOLD, fonts_->ui);
        fSmall_ = MakeFont(12.0, FW_NORMAL, fonts_->ui);
        fSmallSemi_ = MakeFont(12.0, FW_SEMIBOLD, fonts_->ui);
        fBadge_ = MakeFont(11.5, FW_SEMIBOLD, fonts_->ui);
        if (!fTime_ || !fDate_ || !fMonth_ || !fDay_ || !fDaySemi_ ||
            !fLunar_ || !fLunarBold_ || !fSmall_ || !fSmallSemi_ || !fBadge_) {
            ReleaseResources();
            return false;
        }
        HDC screen = GetDC(nullptr);
        if (!screen) { ReleaseResources(); return false; }
        memDC_ = CreateCompatibleDC(screen);
        if (memDC_) memBmp_ = CreateCompatibleBitmap(screen, w, h);
        ReleaseDC(nullptr, screen);
        if (!memDC_ || !memBmp_) { ReleaseResources(); return false; }
        HGDIOBJ old = SelectObject(memDC_, memBmp_);
        if (!old || old == HGDI_ERROR) { ReleaseResources(); return false; }
        memOld_ = static_cast<HBITMAP>(old);
        bufW_ = w;
        bufH_ = h;
        return true;
    }

    void RenderDaysGrid(HDC dc, gfx::Canvas& cv, const model::CalendarModel& cal,
                        const model::AppSettings& cfg, const Theme& t, float sc) const {
        wchar_t buf[32]{};
        double cw = (kWidthDip - 2.0 * kMargin) / 7.0;
        for (int c = 0; c < 7; ++c) {
            int sun0 = 0;
            cal.FormatWeekdayColumn(c, cfg.vnDates, buf, 32, sun0);
            COLORREF wdCol = (sun0 == 0) ? t.weekend : (sun0 == 6 ? gfx::Blend(t.subtext, t.weekend, 90) : t.subtext);
            gfx::DrawStr(dc, fSmallSemi_, wdCol, buf, RectDip(kMargin + c * cw, kWdY, cw, kWdH), DT_CENTER | DT_VCENTER);
        }

        COLORREF accentText = gfx::ContrastText(t.accent);
        COLORREF accentSub = gfx::Blend(accentText, t.accent, 52);

        for (int i = 0; i < 42; ++i) {
            const auto& c = cal.CellAt(i);
            RECT r = CellRect(i);
            bool today = (c.jdn == cal.TodayJdn());
            bool sel = (i == cal.SelectedIndex());
            bool hov = (i == hover_);
            int pad = core::MaxI(1, S(2.0));
            RECT inner{r.left + pad, r.top + pad, r.right - pad, r.bottom - pad};
            float rad = 8.5f * sc;

            if (today) {
                cv.FillRoundRect(inner, rad, t.accent);
                if (sel) {
                    RECT outerRing{inner.left - S(1.0), inner.top - S(1.0), inner.right + S(1.0), inner.bottom + S(1.0)};
                    cv.DrawRoundRect(outerRing, rad + 1.0f * sc, t.text, 1.8f * sc, 235);
                    RECT innerRing{inner.left + S(1.5), inner.top + S(1.5), inner.right - S(1.5), inner.bottom - S(1.5)};
                    cv.DrawRoundRect(innerRing, rad - 1.5f * sc, t.bg, 1.1f * sc, 210);
                }
            } else if (sel) {
                cv.FillRoundRect(inner, rad, t.accent, t.dark ? 44 : 30);
                cv.DrawRoundRect(inner, rad, t.link, 1.8f * sc);
            } else if (hov) {
                cv.FillRoundRect(inner, rad, t.hover);
            }

            bool isSun = (model::lunar::DayOfWeekSun0(c.jdn) == 0);
            COLORREF dayColor = c.inMonth ? (isSun ? t.weekend : t.text) : t.dim;
            COLORREF lunarColor = c.inMonth ? t.lunar : t.lunarDim;
            HFONT dayFont = c.inMonth ? fDaySemi_ : fDay_;
            HFONT lunarFont = fLunar_;

            if (c.inMonth && (c.lunar.day == 1 || c.lunar.day == 15)) {
                lunarColor = t.link;
                lunarFont = fLunarBold_;
            }
            if (c.fest) {
                lunarColor = c.inMonth ? t.red : gfx::Blend(t.red, t.bg, 115);
                lunarFont = fLunarBold_;
                if (c.fest->redSolar) dayColor = c.inMonth ? t.red : gfx::Blend(t.red, t.bg, 115);
            }
            if (today) {
                dayColor = accentText;
                lunarColor = accentSub;
                lunarFont = fLunarBold_;
            }

            RECT dayRect{inner.left, inner.top + S(3.0), inner.right, inner.top + S(23.0)};
            RECT lunarRect{inner.left, inner.top + S(23.0), inner.right, inner.bottom - S(2.0)};
            core::Str num, lab;
            num.N(c.d);
            cal.FormatLunarCellLabel(c.lunar, cfg.compactLunar, lab);
            gfx::DrawStr(dc, dayFont, dayColor, num.s, dayRect, DT_CENTER | DT_VCENTER);
            gfx::DrawStr(dc, lunarFont, lunarColor, lab.s, lunarRect, DT_CENTER | DT_VCENTER);

            float dotR = 2.3f * sc;
            float dotY = static_cast<float>(inner.top) + 6.0f * sc;
            float dotX = static_cast<float>(inner.right) - 6.0f * sc;
            if (c.hasUserEvent && c.solarTerm) {
                cv.FillCircle(dotX, dotY, dotR, today ? accentText : t.gold);
                cv.FillCircle(dotX - 6.0f * sc, dotY, dotR, today ? accentSub : t.teal);
            } else if (c.hasUserEvent) {
                cv.FillCircle(dotX, dotY, dotR, today ? accentText : t.gold);
            } else if (c.solarTerm) {
                cv.FillCircle(dotX, dotY, dotR, today ? accentText : t.teal);
            }
        }
    }

    void RenderMonthsPicker(HDC dc, gfx::Canvas& cv, const model::CalendarModel& cal,
                            const Theme& t, float sc) const {
        COLORREF accentText = gfx::ContrastText(t.accent);
        for (int i = 0; i < 12; ++i) {
            int m = i + 1;
            RECT tr = PickerTileRect(i);
            bool isCur = (cal.ViewYear() == cal.TodayYear() && m == cal.TodayMonth());
            bool isSel = (m == cal.ViewMonth());
            bool isHov = (hover_ == HIT_PICKER_BASE + i);
            float rad = 10.0f * sc;
            if (isCur) {
                cv.FillRoundRect(tr, rad, t.accent);
            } else if (isSel) {
                cv.FillRoundRect(tr, rad, t.accent, t.dark ? 36 : 24);
                cv.DrawRoundRect(tr, rad, t.link, 1.5f * sc);
            } else if (isHov) {
                cv.FillRoundRect(tr, rad, t.hover);
            } else {
                cv.FillRoundRect(tr, rad, t.cardBg);
                cv.DrawRoundRect(tr, rad, t.cardBorder, 1.0f * sc);
            }
            core::Str mLabel;
            mLabel.A(L"Tháng ").N(m);
            gfx::DrawStr(dc, fDaySemi_, isCur ? accentText : t.text, mLabel.s, tr, DT_CENTER | DT_VCENTER);
        }
    }

    void RenderYearsPicker(HDC dc, gfx::Canvas& cv, const model::CalendarModel& cal,
                           const Theme& t, float sc) const {
        COLORREF accentText = gfx::ContrastText(t.accent);
        COLORREF accentSub = gfx::Blend(accentText, t.accent, 55);
        for (int i = 0; i < 12; ++i) {
            int y = cal.YearPageStart() + i;
            if (y > model::CalendarModel::kMaxYear) break;
            RECT tr = PickerTileRect(i);
            bool isCur = (y == cal.TodayYear());
            bool isSel = (y == cal.ViewYear());
            bool isHov = (hover_ == HIT_PICKER_BASE + i);
            float rad = 10.0f * sc;
            if (isCur) {
                cv.FillRoundRect(tr, rad, t.accent);
            } else if (isSel) {
                cv.FillRoundRect(tr, rad, t.accent, t.dark ? 36 : 24);
                cv.DrawRoundRect(tr, rad, t.link, 1.5f * sc);
            } else if (isHov) {
                cv.FillRoundRect(tr, rad, t.hover);
            } else {
                cv.FillRoundRect(tr, rad, t.cardBg);
                cv.DrawRoundRect(tr, rad, t.cardBorder, 1.0f * sc);
            }
            core::Str yNum, yCC;
            yNum.N(y);
            model::CalendarModel::FormatCanChiYear(y, yCC);
            RECT topHalf{tr.left, tr.top + S(12.0), tr.right, tr.top + S(38.0)};
            RECT botHalf{tr.left, tr.top + S(38.0), tr.right, tr.bottom - S(10.0)};
            gfx::DrawStr(dc, fDaySemi_, isCur ? accentText : t.text, yNum.s, topHalf, DT_CENTER | DT_VCENTER);
            gfx::DrawStr(dc, fLunar_, isCur ? accentSub : t.subtext, yCC.s, botHalf, DT_CENTER | DT_VCENTER);
        }
    }

    void RenderInfoCard(HDC dc, gfx::Canvas& cv, const model::CalendarModel& cal,
                        const model::AppSettings& cfg, const model::EventStore& events,
                        const Theme& t, float sc) const {
        RECT cardRc = RectDip(kMargin, kInfoY, kWidthDip - 2.0 * kMargin, InfoCardHeightDip(cfg));
        cv.FillRoundRect(cardRc, 10.0f * sc, t.cardBg);
        cv.DrawRoundRect(cardRc, 10.0f * sc, t.cardBorder, 1.0f * sc);

        model::DayCell info = cal.ActiveInfoCell(hover_, events);
        wchar_t buf[128]{};
        cal.FormatWeekdaySlashDate(info.y, info.m, info.d, cfg.vnDates, buf, 128);

        core::Str l1, l2, l3;
        l1.A(buf).A(L"  \u2022  ");
        model::CalendarModel::FormatLunarFull(info.lunar, l1);
        l1.C(L' ');
        model::CalendarModel::FormatCanChiYear(info.lunar.year, l1);
        model::CalendarModel::FormatCanChiLine(info.jdn, info.lunar, l2);

        wchar_t userEv[128]{};
        bool hasEv = events.FindMatches(info.d, info.m, info.y,
                                        info.lunar.day, info.lunar.month, info.lunar.year, info.lunar.leap,
                                        userEv, 128) > 0;
        COLORREF l3Color = t.subtext;
        HFONT l3Font = fSmall_;

        if (hasEv) {
            l3.A(L"\u2605 ").A(userEv);
            l3Color = t.gold;
            l3Font = fSmallSemi_;
            if (info.fest) l3.A(L"  \u2022  ").A(info.fest->name);
            else if (info.solarTerm) l3.A(L"  \u2022  Tiết ").A(info.solarTerm);
        } else if (info.fest) {
            l3.A(info.fest->name);
            l3Color = t.red;
            l3Font = fSmallSemi_;
            if (info.solarTerm) l3.A(L"  \u2022  Tiết ").A(info.solarTerm);
            else if (info.solarName) l3.A(L"  \u2022  ").A(info.solarName);
        } else if (info.solarTerm) {
            l3.A(L"Tiết ").A(info.solarTerm);
            l3Color = t.teal;
            l3Font = fSmallSemi_;
            if (info.solarName) l3.A(L"  \u2022  ").A(info.solarName);
            else if (info.lunar.day == 1) l3.A(L"  \u2022  Mùng Một (Sóc)");
            else if (info.lunar.day == 15) l3.A(L"  \u2022  Ngày Rằm (Vọng)");
        } else if (info.solarName) {
            l3.A(info.solarName);
            l3Color = t.link;
            l3Font = fSmallSemi_;
            if (info.lunar.day == 1) l3.A(L"  \u2022  Mùng Một (Sóc)");
            else if (info.lunar.day == 15) l3.A(L"  \u2022  Ngày Rằm (Vọng)");
        } else {
            const wchar_t* activeTerm = model::lunar::ActiveSolarTerm(info.jdn, info.y);
            if (info.lunar.day == 1) {
                l3.A(L"Mùng Một (Sóc)  \u2022  Tiết khí: ").A(activeTerm);
                l3Color = t.link;
                l3Font = fSmallSemi_;
            } else if (info.lunar.day == 15) {
                l3.A(L"Ngày Rằm (Vọng)  \u2022  Tiết khí: ").A(activeTerm);
                l3Color = t.link;
                l3Font = fSmallSemi_;
            } else {
                l3.A(L"Tiết khí: ").A(activeTerm);
                l3Color = t.subtext;
            }
        }

        int ix = cardRc.left + S(12.0);
        int ir = cardRc.right - S(12.0);
        int r1Right = ir;
        if (cfg.showHoangDao && info.hoangDao) {
            RECT hdRc{ir - S(68.0), cardRc.top + S(8.0), ir, cardRc.top + S(26.0)};
            cv.FillRoundRect(hdRc, 9.0f * sc, t.emerald, t.dark ? 42 : 28);
            gfx::DrawStr(dc, fLunarBold_, t.emerald, L"Hoàng Đạo", hdRc, DT_CENTER | DT_VCENTER);
            r1Right = hdRc.left - S(6.0);
        }

        UINT f = DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS;
        gfx::DrawStr(dc, fSmallSemi_, t.text, l1.s, {ix, cardRc.top + S(7.0), r1Right, cardRc.top + S(28.0)}, f);
        gfx::DrawStr(dc, fSmall_, t.subtext, l2.s, {ix, cardRc.top + S(30.0), ir, cardRc.top + S(50.0)}, f);
        gfx::DrawStr(dc, l3Font, l3Color, l3.s, {ix, cardRc.top + S(52.0), ir, cardRc.top + S(73.0)}, f);

        if (cfg.showHoangDao) {
            core::Str l4;
            l4.A(L"Giờ Hoàng Đạo: ").A(model::lunar::AuspiciousHoursShort(model::lunar::DayChi(info.jdn)));
            gfx::DrawStr(dc, fLunar_, t.subtext, l4.s, {ix, cardRc.top + S(75.0), ir, cardRc.bottom - S(7.0)}, f);
        }
    }

    HWND hwnd_ = nullptr;
    const core::FontPrefs* fonts_ = nullptr;
    IAppActions* actions_ = nullptr;

    double scale_ = 1.0;
    int hover_ = HIT_NONE;
    bool tracking_ = false;
    bool copiedToast_ = false;
    int navTitleWidthPx_ = 0;

    HFONT fTime_ = nullptr, fDate_ = nullptr, fMonth_ = nullptr;
    HFONT fDay_ = nullptr, fDaySemi_ = nullptr, fLunar_ = nullptr, fLunarBold_ = nullptr;
    HFONT fSmall_ = nullptr, fSmallSemi_ = nullptr, fBadge_ = nullptr;
    HDC memDC_ = nullptr;
    HBITMAP memBmp_ = nullptr, memOld_ = nullptr;
    int bufW_ = 0, bufH_ = 0;
};

}
