#pragma once
#include <windows.h>
#include "../core/str.h"
#include "../core/win_dpi.h"
#include "vn_lunar.h"
#include "event_store.h"
#include "settings_model.h"

namespace model {

enum class ViewMode { Days = 0, Months = 1, Years = 2 };

struct DayCell {
    int jdn = 0, y = 0, m = 0, d = 0;
    bool inMonth = false;
    bool isEve = false;
    bool hoangDao = false;
    lunar::LunarDate lunar{};
    const lunar::Festival* fest = nullptr;
    const wchar_t* solarName = nullptr;
    const wchar_t* solarTerm = nullptr;
    bool hasUserEvent = false;
};

struct UpcomingEvent {
    int eventIndex = -1;
    int targetJdn = 0;
    int daysUntil = -1;
    bool isPast = false;
};

class CalendarModel {
public:
    static constexpr int kMinYear = 1950;
    static constexpr int kMaxYear = 2150;

    static const wchar_t* VnWeekdayFull(int sun0) {
        static const wchar_t* kW[7] = {
            L"Chủ Nhật", L"Thứ Hai", L"Thứ Ba", L"Thứ Tư", L"Thứ Năm", L"Thứ Sáu", L"Thứ Bảy"
        };
        return kW[lunar::ModPos(sun0, 7)];
    }

    static const wchar_t* VnWeekdayShort(int sun0) {
        static const wchar_t* kS[7] = {L"CN", L"T2", L"T3", L"T4", L"T5", L"T6", L"T7"};
        return kS[lunar::ModPos(sun0, 7)];
    }

    static SYSTEMTIME MakeSystemDate(int y, int m, int d) {
        SYSTEMTIME st{};
        st.wYear = static_cast<WORD>(y);
        st.wMonth = static_cast<WORD>(m);
        st.wDay = static_cast<WORD>(d);
        return st;
    }

    static void FormatLunarFull(const lunar::LunarDate& l, core::Str& out) {
        out.N(l.day).C(L'/').N(l.month);
        if (l.leap) out.C(L'n');
    }

    static void FormatLunarFull(const lunar::LunarDate& l, core::LongStr& out) {
        out.N(l.day).C(L'/').N(l.month);
        if (l.leap) out.C(L'n');
    }

    static void FormatCanChiYear(int lunarYear, core::Str& out) {
        out.A(lunar::Can(lunar::YearCan(lunarYear))).C(L' ').A(lunar::Chi(lunar::YearChi(lunarYear)));
    }

    static void FormatCanChiYear(int lunarYear, core::LongStr& out) {
        out.A(lunar::Can(lunar::YearCan(lunarYear))).C(L' ').A(lunar::Chi(lunar::YearChi(lunarYear)));
    }

    static void FormatCanChiLine(int jdn, const lunar::LunarDate& l, core::Str& out) {
        out.A(L"Ngày ").A(lunar::Can(lunar::DayCan(jdn))).C(L' ').A(lunar::Chi(lunar::DayChi(jdn)));
        out.A(L", tháng ").A(lunar::Can(lunar::MonthCan(l.year, l.month))).C(L' ').A(lunar::Chi(lunar::MonthChi(l.month)));
        if (l.leap) out.A(L" (nhuận)");
        out.A(L", năm ");
        FormatCanChiYear(l.year, out);
    }

    static void FormatCanChiLine(int jdn, const lunar::LunarDate& l, core::LongStr& out) {
        out.A(L"Ngày ").A(lunar::Can(lunar::DayCan(jdn))).C(L' ').A(lunar::Chi(lunar::DayChi(jdn)));
        out.A(L", tháng ").A(lunar::Can(lunar::MonthCan(l.year, l.month))).C(L' ').A(lunar::Chi(lunar::MonthChi(l.month)));
        if (l.leap) out.A(L" (nhuận)");
        out.A(L", năm ");
        FormatCanChiYear(l.year, out);
    }

    void FormatLunarCellLabel(const lunar::LunarDate& l, bool compact, core::Str& out) const {
        if (!compact || l.day == 1) FormatLunarFull(l, out);
        else out.N(l.day);
    }

    void FormatLongDate(int y, int m, int d, bool vnDates, wchar_t* buf, int cap) const {
        if (vnDates) {
            core::Str s;
            s.A(VnWeekdayFull(lunar::DayOfWeekSun0(lunar::Jdn(d, m, y))))
             .A(L", ").N(d).A(L" tháng ").N(m).A(L", ").N(y);
            core::CopyWStr(buf, cap, s.s);
            return;
        }
        SYSTEMTIME st = MakeSystemDate(y, m, d);
        buf[0] = 0;
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &st, nullptr, buf, cap, nullptr);
    }

    void FormatWeekdaySlashDate(int y, int m, int d, bool vnDates, wchar_t* buf, int cap) const {
        if (vnDates) {
            core::Str s;
            s.A(VnWeekdayFull(lunar::DayOfWeekSun0(lunar::Jdn(d, m, y))))
             .A(L", ").N2(d).C(L'/').N2(m).C(L'/').N(y);
            core::CopyWStr(buf, cap, s.s);
            return;
        }
        SYSTEMTIME st = MakeSystemDate(y, m, d);
        buf[0] = 0;
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"dddd, dd/MM/yyyy", buf, cap, nullptr);
        if (buf[0] == L't') buf[0] = L'T';
    }

    void FormatMonthYearTitle(int y, int m, bool vnDates, wchar_t* buf, int cap) const {
        if (vnDates) {
            core::Str s;
            s.A(L"Tháng ").N(m).A(L", ").N(y);
            core::CopyWStr(buf, cap, s.s);
            return;
        }
        SYSTEMTIME st = MakeSystemDate(y, m, 1);
        buf[0] = 0;
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"MMMM, yyyy", buf, cap, nullptr);
        if (buf[0] == L't') buf[0] = L'T';
    }

    void FormatWeekdayColumn(int col, bool vnDates, wchar_t* buf, int cap, int& sun0Out) const {
        int sun0 = (firstDaySun0_ + col) % 7;
        sun0Out = sun0;
        if (vnDates) {
            core::CopyWStr(buf, cap, VnWeekdayShort(sun0));
            return;
        }
        int winDay = (sun0 + 6) % 7;
        buf[0] = 0;
        if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SSHORTESTDAYNAME1 + winDay, buf, cap) <= 0 || !buf[0]) {
            core::CopyWStr(buf, cap, VnWeekdayShort(sun0));
        }
    }

    void FormatFullCopyText(const DayCell& c, const AppSettings& cfg, const EventStore& events, core::LongStr& out) const {
        wchar_t sDate[128]{};
        FormatWeekdaySlashDate(c.y, c.m, c.d, cfg.vnDates, sDate, 128);
        out.A(sDate).A(L" | Âm lịch: ");
        FormatLunarFull(c.lunar, out);
        out.C(L' ');
        FormatCanChiYear(c.lunar.year, out);
        out.A(L" | ");
        FormatCanChiLine(c.jdn, c.lunar, out);
        if (cfg.showHoangDao) {
            out.A(c.hoangDao ? L" | Ngày Hoàng Đạo" : L" | Ngày Hắc Đạo");
            out.A(L" | Giờ Hoàng Đạo: ").A(lunar::AuspiciousHoursShort(lunar::DayChi(c.jdn)));
        }
        wchar_t userEv[128]{};
        if (events.FindMatches(c.d, c.m, c.y, c.lunar.day, c.lunar.month, c.lunar.year, c.lunar.leap, userEv, 128) > 0) {
            out.A(L" | ").A(userEv);
        }
        if (c.fest) out.A(L" | ").A(c.fest->name);
        if (c.solarTerm) out.A(L" | Tiết ").A(c.solarTerm);
        if (c.solarName) out.A(L" | ").A(c.solarName);
    }

    static int ResolveEventYearJdn(const UserEvent& ev, int year) {
        if (year < kMinYear || year > kMaxYear) return 0;
        if (!ev.isLunar) {
            return lunar::IsValidSolarDate(year, ev.month, ev.day) ? lunar::Jdn(ev.day, ev.month, year) : 0;
        }
        int j = lunar::FromLunarToJdn(ev.day, ev.month, year, ev.leap);
        if (j > 0) return j;
        if (ev.day == 30) {
            j = lunar::FromLunarToJdn(29, ev.month, year, ev.leap);
            if (j > 0) return j;
        }
        return 0;
    }

    static int ComputeNextOccurrenceJdn(const UserEvent& ev, int fromJdn) {
        if (ev.year > 0) {
            return ResolveEventYearJdn(ev, ev.year);
        }
        if (!ev.isLunar) {
            int sy = 0, sm = 0, sd = 0;
            lunar::JdnToDate(fromJdn, sy, sm, sd);
            int maxY = sy + 8;
            if (maxY > kMaxYear) maxY = kMaxYear;
            for (int y = sy; y <= maxY; ++y) {
                int j = ResolveEventYearJdn(ev, y);
                if (j >= fromJdn) return j;
            }
            return 0;
        }
        lunar::LunarDate curL = lunar::ToLunarJdn(fromJdn);
        int maxY = curL.year + (ev.leap ? 25 : 4);
        if (maxY > kMaxYear) maxY = kMaxYear;
        for (int y = curL.year; y <= maxY; ++y) {
            int j = ResolveEventYearJdn(ev, y);
            if (j >= fromJdn) return j;
        }
        return 0;
    }

    int ComputeUpcomingEvents(const EventStore& events, int fromJdn, UpcomingEvent* outArr, int outCap) const {
        if (!outArr || outCap <= 0) return 0;
        int n = events.Count();
        if (n > outCap) n = outCap;
        for (int i = 0; i < n; ++i) {
            UpcomingEvent ue{};
            ue.eventIndex = i;
            ue.targetJdn = ComputeNextOccurrenceJdn(events.At(i), fromJdn);
            if (ue.targetJdn > 0 && ue.targetJdn >= fromJdn) {
                ue.daysUntil = ue.targetJdn - fromJdn;
                ue.isPast = false;
            } else {
                ue.daysUntil = -1;
                ue.isPast = true;
            }
            outArr[i] = ue;
        }
        for (int i = 1; i < n; ++i) {
            UpcomingEvent key = outArr[i];
            int j = i - 1;
            auto comesBefore = [](const UpcomingEvent& a, const UpcomingEvent& b) {
                if (a.isPast != b.isPast) return !a.isPast;
                if (!a.isPast) {
                    if (a.daysUntil != b.daysUntil) return a.daysUntil < b.daysUntil;
                } else {
                    if (a.targetJdn != b.targetJdn) return a.targetJdn > b.targetJdn;
                }
                return a.eventIndex < b.eventIndex;
            };
            while (j >= 0 && comesBefore(key, outArr[j])) {
                outArr[j + 1] = outArr[j];
                --j;
            }
            outArr[j + 1] = key;
        }
        return n;
    }

    bool BuildDailyReminder(const EventStore& events, const AppSettings& cfg,
                            core::Str& titleOut, core::Str& bodyOut) const {
        if (!cfg.remindersEnabled && !cfg.remindLunarDays) return false;
        const int lead = AppSettings::NormalizeLeadDays(cfg.reminderLeadDays);

        UpcomingEvent upcoming[kMaxEvents]{};
        int uCount = cfg.remindersEnabled ? ComputeUpcomingEvents(events, todayJdn_, upcoming, kMaxEvents) : 0;

        bodyOut.Clear();
        auto appendLine = [&](const wchar_t* prefix, const wchar_t* text) {
            if (bodyOut.n >= 235) return;
            if (bodyOut.n > 0) bodyOut.C(L'\n');
            int startLen = bodyOut.n;
            bodyOut.A(prefix).A(text);
            if (bodyOut.n > 250) {
                bodyOut.s[247] = L'.';
                bodyOut.s[248] = L'.';
                bodyOut.s[249] = L'.';
                bodyOut.s[250] = 0;
                bodyOut.n = 250;
            }
            (void)startLen;
        };

        auto collectEventsForDayOffset = [&](int targetOffset, core::Str& joined) {
            joined.Clear();
            int hits = 0;
            for (int i = 0; i < uCount; ++i) {
                if (upcoming[i].isPast || upcoming[i].daysUntil != targetOffset) continue;
                if (hits > 0) joined.A(L" \u2022 ");
                joined.A(events.At(upcoming[i].eventIndex).name);
                ++hits;
            }
            return hits > 0;
        };

        DayCell today = ComputeCell(todayJdn_, 0, 0, events);
        DayCell tomorrow = ComputeCell(todayJdn_ + 1, 0, 0, events);

        core::Str evStr;
        if (cfg.remindersEnabled && collectEventsForDayOffset(0, evStr)) {
            appendLine(L"Hôm nay: ", evStr.s);
        }
        if (cfg.remindLunarDays) {
            if (today.fest) appendLine(L"Lễ hôm nay: ", today.fest->name);
            else if (today.lunar.day == 1) appendLine(L"Hôm nay: ", L"Mùng Một (Sóc)");
            else if (today.lunar.day == 15) appendLine(L"Hôm nay: ", L"Ngày Rằm (Vọng)");
        }

        if (cfg.remindersEnabled && collectEventsForDayOffset(1, evStr)) {
            appendLine(L"Ngày mai: ", evStr.s);
        }
        if (cfg.remindLunarDays) {
            if (tomorrow.fest && tomorrow.fest->redSolar) appendLine(L"Ngày mai: ", tomorrow.fest->name);
            else if (tomorrow.lunar.day == 1) appendLine(L"Ngày mai: ", L"Mùng Một (Sóc)");
            else if (tomorrow.lunar.day == 15) appendLine(L"Ngày mai: ", L"Ngày Rằm (Vọng)");
        }

        if (cfg.remindersEnabled && lead >= 2) {
            for (int d = 2; d <= lead; ++d) {
                if (collectEventsForDayOffset(d, evStr)) {
                    core::Str pfx;
                    pfx.A(L"Còn ").N(d).A(L" ngày: ");
                    appendLine(pfx.s, evStr.s);
                }
            }
        }

        if (bodyOut.n == 0) return false;

        titleOut.Clear();
        titleOut.A(L"Lịch Âm ");
        FormatLunarFull(today.lunar, titleOut);
        titleOut.C(L' ');
        FormatCanChiYear(today.lunar.year, titleOut);
        return true;
    }

    void LoadLocaleFirstDay() {
        DWORD v = 0;
        if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER,
                            reinterpret_cast<LPWSTR>(&v), sizeof(v) / sizeof(WCHAR)) > 0) {
            firstDaySun0_ = static_cast<int>((v + 1) % 7);
        }
    }

    void SetFirstDaySun0(int d) { firstDaySun0_ = lunar::ModPos(d, 7); }
    int FirstDaySun0() const { return firstDaySun0_; }

    bool SyncTodayFromSystem() {
        SYSTEMTIME st;
        GetLocalTime(&st);
        return SetTodayDate(st.wYear, st.wMonth, st.wDay);
    }

    bool SetTodayDate(int y, int m, int d) {
        int jdn = lunar::Jdn(d, m, y);
        if (jdn == todayJdn_) return false;
        todayJdn_ = jdn;
        todayY_ = y;
        todayM_ = m;
        todayD_ = d;
        todayLunar_ = lunar::ToLunar(y, m, d);
        daysToTet_ = lunar::DaysUntilTet(jdn);
        todayIsEve_ = lunar::IsLunarNewYearsEve(jdn);
        return true;
    }

    DayCell ComputeCell(int jdn, int viewY, int viewM, const EventStore& events) const {
        DayCell c{};
        c.jdn = jdn;
        lunar::JdnToDate(jdn, c.y, c.m, c.d);
        c.inMonth = (c.m == viewM && c.y == viewY);
        c.lunar = lunar::ToLunar(c.y, c.m, c.d);
        c.isEve = lunar::IsLunarNewYearsEve(jdn);
        c.hoangDao = lunar::IsHoangDaoDay(c.lunar.month, lunar::DayChi(jdn));
        c.fest = lunar::FindLunarFestival(c.lunar.day, c.lunar.month, c.lunar.leap, c.isEve);
        c.solarName = lunar::FindSolarHoliday(c.d, c.m);
        c.solarTerm = lunar::SolarTermOnDay(jdn, c.y);
        c.hasUserEvent = events.FindMatches(c.d, c.m, c.y,
                                            c.lunar.day, c.lunar.month, c.lunar.year, c.lunar.leap,
                                            nullptr, 0) > 0;
        return c;
    }

    void RebuildCells(const EventStore& events) {
        int first = lunar::Jdn(1, viewMonth_, viewYear_);
        int col = (lunar::DayOfWeekSun0(first) - firstDaySun0_ + 7) % 7;
        int start = first - col;
        for (int i = 0; i < 42; ++i) {
            cells_[i] = ComputeCell(start + i, viewYear_, viewMonth_, events);
        }
    }

    void SyncYearPage() {
        yearPageStart_ = (viewYear_ / 12) * 12;
        if (yearPageStart_ < kMinYear) yearPageStart_ = kMinYear;
        if (yearPageStart_ > kMaxYear - 11) yearPageStart_ = kMaxYear - 11;
    }

    void GoToToday(const EventStore& events) {
        if (todayJdn_ == 0) SyncTodayFromSystem();
        viewYear_ = todayY_;
        viewMonth_ = todayM_;
        viewMode_ = ViewMode::Days;
        selectedIndex_ = -1;
        SyncYearPage();
        RebuildCells(events);
    }

    void JumpToJdn(int targetJdn, const EventStore& events) {
        int y = 0, m = 0, d = 0;
        lunar::JdnToDate(targetJdn, y, m, d);
        if (y < kMinYear || y > kMaxYear) return;
        viewYear_ = y;
        viewMonth_ = m;
        viewMode_ = ViewMode::Days;
        SyncYearPage();
        RebuildCells(events);
        selectedIndex_ = -1;
        for (int i = 0; i < 42; ++i) {
            if (cells_[i].jdn == targetJdn) { selectedIndex_ = i; break; }
        }
    }

    void ChangeMonth(int delta, const EventStore& events) {
        int m = viewMonth_ + delta, y = viewYear_;
        while (m < 1) { m += 12; y--; }
        while (m > 12) { m -= 12; y++; }
        if (y < kMinYear || y > kMaxYear) return;
        viewYear_ = y;
        viewMonth_ = m;
        selectedIndex_ = -1;
        RebuildCells(events);
    }

    void NavigateStep(int delta, const EventStore& events) {
        if (viewMode_ == ViewMode::Days) ChangeMonth(delta, events);
        else if (viewMode_ == ViewMode::Months) viewYear_ = core::ClampI(viewYear_ + delta, kMinYear, kMaxYear);
        else yearPageStart_ = core::ClampI(yearPageStart_ + delta * 12, kMinYear, kMaxYear - 11);
    }

    void CycleViewMode(const EventStore& events) {
        if (viewMode_ == ViewMode::Days) {
            viewMode_ = ViewMode::Months;
        } else if (viewMode_ == ViewMode::Months) {
            SyncYearPage();
            viewMode_ = ViewMode::Years;
        } else {
            viewMode_ = ViewMode::Days;
            RebuildCells(events);
        }
    }

    void PickMonth(int month1To12, const EventStore& events) {
        viewMonth_ = core::ClampI(month1To12, 1, 12);
        viewMode_ = ViewMode::Days;
        selectedIndex_ = -1;
        RebuildCells(events);
    }

    void PickYear(int year) {
        if (year >= kMinYear && year <= kMaxYear) {
            viewYear_ = year;
            viewMode_ = ViewMode::Months;
        }
    }

    bool BackFromPicker(const EventStore& events) {
        if (viewMode_ == ViewMode::Years) {
            viewMode_ = ViewMode::Months;
            return true;
        }
        if (viewMode_ == ViewMode::Months) {
            viewMode_ = ViewMode::Days;
            RebuildCells(events);
            return true;
        }
        return false;
    }

    void SelectCell(int idx) {
        if (idx >= 0 && idx < 42) selectedIndex_ = idx;
    }

    bool MoveSelectionByDays(int deltaDays, const EventStore& events) {
        if (viewMode_ != ViewMode::Days) return false;
        int baseJdn = 0;
        if (selectedIndex_ >= 0 && selectedIndex_ < 42) {
            baseJdn = cells_[selectedIndex_].jdn;
        } else if (IsViewingCurrentMonth() && todayJdn_ > 0) {
            baseJdn = todayJdn_;
        } else {
            baseJdn = lunar::Jdn(1, viewMonth_, viewYear_);
        }
        int targetJdn = baseJdn + deltaDays;
        int ty = 0, tm = 0, td = 0;
        lunar::JdnToDate(targetJdn, ty, tm, td);
        if (ty < kMinYear || ty > kMaxYear) return false;

        if (ty == viewYear_ && tm == viewMonth_) {
            for (int i = 0; i < 42; ++i) {
                if (cells_[i].jdn == targetJdn) {
                    selectedIndex_ = i;
                    return true;
                }
            }
        }
        JumpToJdn(targetJdn, events);
        return true;
    }

    DayCell ActiveInfoCell(int hoverCellIndex, const EventStore& events) const {
        if (viewMode_ == ViewMode::Days) {
            if (hoverCellIndex >= 0 && hoverCellIndex < 42) return cells_[hoverCellIndex];
            if (selectedIndex_ >= 0 && selectedIndex_ < 42) return cells_[selectedIndex_];
            for (int i = 0; i < 42; ++i) {
                if (cells_[i].jdn == todayJdn_) return cells_[i];
            }
        }
        return ComputeCell(todayJdn_, viewYear_, viewMonth_, events);
    }

    int TodayJdn() const { return todayJdn_; }
    int TodayYear() const { return todayY_; }
    int TodayMonth() const { return todayM_; }
    int TodayDay() const { return todayD_; }
    const lunar::LunarDate& TodayLunar() const { return todayLunar_; }
    int DaysToTet() const { return daysToTet_; }
    bool TodayIsEve() const { return todayIsEve_; }

    int ViewYear() const { return viewYear_; }
    int ViewMonth() const { return viewMonth_; }
    int YearPageStart() const { return yearPageStart_; }
    ViewMode Mode() const { return viewMode_; }
    int SelectedIndex() const { return selectedIndex_; }
    bool IsViewingCurrentMonth() const {
        return viewMode_ == ViewMode::Days && viewYear_ == todayY_ && viewMonth_ == todayM_;
    }
    const DayCell& CellAt(int idx) const { return cells_[idx]; }

private:
    int firstDaySun0_ = 1;
    int todayJdn_ = 0, todayY_ = 2000, todayM_ = 1, todayD_ = 1;
    lunar::LunarDate todayLunar_{};
    int daysToTet_ = 0;
    bool todayIsEve_ = false;

    int viewYear_ = 2000, viewMonth_ = 1;
    int yearPageStart_ = 2020;
    ViewMode viewMode_ = ViewMode::Days;
    int selectedIndex_ = -1;
    DayCell cells_[42]{};
};

}
