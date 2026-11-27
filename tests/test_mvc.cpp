#include <cstdio>
#include <cstring>
#include <cwchar>
#include "core/str.h"
#include "model/vn_lunar.h"
#include "model/event_store.h"
#include "model/settings_model.h"
#include "model/calendar_model.h"

namespace {

int g_failures = 0;

void Check(bool cond, const char* msg, int line) {
    if (!cond) {
        std::printf("FAIL (line %d): %s\n", line, msg);
        g_failures++;
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

bool WriteRawUtf8File(const wchar_t* path, const char* utf8Bytes) {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    bool ok = WriteFile(h, utf8Bytes, static_cast<DWORD>(std::strlen(utf8Bytes)), &wr, nullptr) != FALSE;
    CloseHandle(h);
    return ok;
}

bool FileContainsUtf8Substr(const wchar_t* path, const char* needle) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    char buf[8192]{};
    DWORD rd = 0;
    bool ok = ReadFile(h, buf, sizeof(buf) - 1, &rd, nullptr) != FALSE;
    CloseHandle(h);
    if (!ok) return false;
    buf[rd] = 0;
    return std::strstr(buf, needle) != nullptr;
}

void BuildTempFilePath(wchar_t* out, size_t cap, const wchar_t* suffix) {
    wchar_t tmpDir[MAX_PATH]{};
    DWORD n = GetTempPathW(MAX_PATH, tmpDir);
    if (!n || n >= MAX_PATH - 48) {
        core::CopyWStr(out, cap, suffix);
        return;
    }
    core::Str p;
    p.A(tmpDir).A(L"vnl_test_").N(static_cast<int>(GetCurrentProcessId())).C(L'_').A(suffix);
    core::CopyWStr(out, cap, p.s);
}

void TestCoreStr() {
    core::Str s;
    s.A(L"Ngày ").N2(5).C(L'/').N2(11).C(L'/').N(2026);
    CHECK(std::wcscmp(s.s, L"Ngày 05/11/2026") == 0);

    wchar_t buf[32] = L"   Giỗ ông nội \t\r\n ";
    core::TrimWStr(buf);
    CHECK(std::wcscmp(buf, L"Giỗ ông nội") == 0);
}

void TestKnownTetDates() {
    using namespace model::lunar;
    struct Tet { int y, m, d; const wchar_t* can; const wchar_t* chi; };
    const Tet kCases[] = {
        {1968, 1, 29, L"Mậu",  L"Thân"},
        {1975, 2, 11, L"Ất",   L"Mão"},
        {1985, 1, 21, L"Ất",   L"Sửu"},
        {2000, 2,  5, L"Canh", L"Thìn"},
        {2020, 1, 25, L"Canh", L"Tý"},
        {2023, 1, 22, L"Quý",  L"Mão"},
        {2024, 2, 10, L"Giáp", L"Thìn"},
        {2025, 1, 29, L"Ất",   L"Tỵ"},
        {2026, 2, 17, L"Bính", L"Ngọ"},
        {2027, 2,  6, L"Đinh", L"Mùi"},
        {2028, 1, 26, L"Mậu",  L"Thân"},
    };
    for (const auto& t : kCases) {
        LunarDate l = ToLunar(t.y, t.m, t.d);
        CHECK(l.day == 1 && l.month == 1 && l.year == t.y && !l.leap);
        CHECK(std::wcscmp(Can(YearCan(l.year)), t.can) == 0);
        CHECK(std::wcscmp(Chi(YearChi(l.year)), t.chi) == 0);

        int jdn = Jdn(t.d, t.m, t.y);
        CHECK(FromLunarToJdn(1, 1, t.y, false) == jdn);
        CHECK(IsLunarNewYearsEve(jdn - 1));
        CHECK(!IsLunarNewYearsEve(jdn));
        CHECK(DaysUntilTet(jdn) == 0);
        CHECK(DaysUntilTet(jdn - 1) == 1);
        CHECK(DaysUntilTet(jdn - 10) == 10);
    }
}

void TestNewYearsEve29And30() {
    using namespace model::lunar;
    int eve2025 = Jdn(28, 1, 2025);
    LunarDate l25 = ToLunarJdn(eve2025);
    CHECK(l25.day == 29 && l25.month == 12 && l25.year == 2024);
    CHECK(IsLunarNewYearsEve(eve2025));
    const Festival* f25 = FindLunarFestival(l25.day, l25.month, l25.leap, true);
    CHECK(f25 && f25->redSolar && std::wcsstr(f25->name, L"29") != nullptr);

    int eve2024 = Jdn(9, 2, 2024);
    LunarDate l24 = ToLunarJdn(eve2024);
    CHECK(l24.day == 30 && l24.month == 12 && l24.year == 2023);
    CHECK(IsLunarNewYearsEve(eve2024));
    const Festival* f24 = FindLunarFestival(l24.day, l24.month, l24.leap, true);
    CHECK(f24 && f24->redSolar && std::wcsstr(f24->name, L"30") != nullptr);
}

void TestSolarTermsAndHoangDao() {
    using namespace model::lunar;
    for (int y = 2020; y <= 2030; ++y) {
        int start = Jdn(1, 1, y), end = Jdn(31, 12, y), count = 0;
        for (int j = start; j <= end; ++j) if (SolarTermOnDay(j, y)) count++;
        CHECK(count == 24);
    }
    auto hasTerm = [](int d, int m, int y, const wchar_t* name) {
        const wchar_t* t = SolarTermOnDay(Jdn(d, m, y), y);
        return t && std::wcscmp(t, name) == 0;
    };
    CHECK(hasTerm(4, 2, 2026, L"Lập Xuân"));
    CHECK(hasTerm(20, 3, 2026, L"Xuân Phân"));
    CHECK(hasTerm(5, 4, 2026, L"Thanh Minh"));
    CHECK(hasTerm(21, 6, 2026, L"Hạ Chí"));
    CHECK(hasTerm(23, 9, 2026, L"Thu Phân"));
    CHECK(hasTerm(22, 12, 2026, L"Đông Chí"));

    for (int m = 1; m <= 12; ++m) {
        int hdCount = 0;
        for (int chi = 0; chi < 12; ++chi) if (IsHoangDaoDay(m, chi)) hdCount++;
        CHECK(hdCount == 6);
    }
    for (int c = 0; c < 6; ++c) {
        CHECK(std::wcscmp(AuspiciousHoursShort(c), AuspiciousHoursShort(c + 6)) == 0);
    }
    CHECK(std::wcsstr(AuspiciousHoursShort(0), L"Tý, Sửu, Mão, Ngọ, Thân, Dậu") != nullptr);
}

void TestEventStore() {
    model::EventStore store;
    wchar_t sample[] =
        L"# comment\n"
        L"15/7 âm = Giỗ ông nội\n"
        L"20/10 dương = Kỷ niệm\n"
        L"1/6n âm = Tháng nhuận\n"
        L"25/12/2026 dương = Sự kiện 2026\n"
        L"19/10/2026 âm = Họp mặt 2026\n"
        L"10/3 DƯƠNG = Chữ hoa có dấu Dương\n"
        L"11/4 Dương = Chữ thường có dấu Dương\n"
        L"12/5 ÂM = Chữ hoa có dấu Âm\n";
    store.ParseBufferForTest(sample);
    CHECK(store.Count() == 8);
    CHECK(!store.IsFull());
    CHECK(store.At(0).day == 15 && store.At(0).month == 7 && store.At(0).isLunar);
    CHECK(store.At(-1).day == 0 && store.At(999).day == 0);

    wchar_t out[128]{};
    CHECK(store.FindMatches(1, 1, 2027, 15, 7, 2027, false, out, 128) == 1);
    CHECK(std::wcscmp(out, L"Giỗ ông nội") == 0);
    CHECK(store.FindMatches(25, 12, 2026, 1, 1, 2026, false, out, 128) == 1);
    CHECK(store.FindMatches(25, 12, 2027, 1, 1, 2027, false, out, 128) == 0);
    CHECK(store.FindMatches(1, 1, 2025, 1, 6, 2025, true, out, 128) == 1);
    CHECK(store.FindMatches(1, 1, 2025, 1, 6, 2025, false, out, 128) == 0);

    CHECK(store.FindMatches(10, 3, 2026, 1, 1, 2026, false, out, 128) == 1);
    CHECK(std::wcscmp(out, L"Chữ hoa có dấu Dương") == 0);
    CHECK(store.FindMatches(1, 1, 2026, 10, 3, 2026, false, out, 128) == 0);

    CHECK(store.FindMatches(11, 4, 2026, 1, 1, 2026, false, out, 128) == 1);
    CHECK(std::wcscmp(out, L"Chữ thường có dấu Dương") == 0);

    CHECK(store.FindMatches(1, 1, 2026, 12, 5, 2026, false, out, 128) == 1);
    CHECK(std::wcscmp(out, L"Chữ hoa có dấu Âm") == 0);
    CHECK(store.FindMatches(12, 5, 2026, 1, 1, 2026, false, out, 128) == 0);
}

void TestEventStoreMaxLimit() {
    model::EventStore store;
    constexpr int kExtra = model::kMaxEvents + 15;
    static wchar_t bigBuf[kExtra * 28]{};
    int pos = 0;
    for (int i = 0; i < kExtra; ++i) {
        core::Str line;
        line.N((i % 28) + 1).C(L'/').N((i % 12) + 1).A(L" âm = Ev").N(i).C(L'\n');
        for (int k = 0; k < line.n && pos < static_cast<int>(sizeof(bigBuf) / sizeof(bigBuf[0])) - 1; ++k) {
            bigBuf[pos++] = line.s[k];
        }
    }
    bigBuf[pos] = 0;

    store.ParseBufferForTest(bigBuf);
    CHECK(store.Count() == model::kMaxEvents);
    CHECK(store.IsFull());
    CHECK(!store.AppendEvent(1, 1, 0, true, false, L"Overflow Event"));
}

void TestEventStoreCrudAndBackupImport() {
    wchar_t mainFile[MAX_PATH]{};
    wchar_t exportFile[MAX_PATH]{};
    wchar_t importFile[MAX_PATH]{};
    BuildTempFilePath(mainFile, MAX_PATH, L"events.txt");
    BuildTempFilePath(exportFile, MAX_PATH, L"export.txt");
    BuildTempFilePath(importFile, MAX_PATH, L"import.txt");

    const char* initUtf8 =
        "\xEF\xBB\xBF"
        "# Keep Header Comment 1\r\n"
        "; Keep Semicolon Comment 2\r\n"
        "15/7 âm = Giỗ ông nội\r\n"
        "20/10 dương = Sinh nhật\r\n";
    CHECK(WriteRawUtf8File(mainFile, initUtf8));

    model::EventStore store;
    store.SetPathForTest(mainFile);
    store.ReloadIfChanged();
    CHECK(store.Count() == 2);
    CHECK(store.At(0).day == 15 && store.At(0).month == 7 && store.At(0).isLunar);
    CHECK(store.At(1).day == 20 && store.At(1).month == 10 && !store.At(1).isLunar);

    CHECK(store.UpdateEvent(0, 16, 7, 0, true, false, L"Giỗ ông nội (mới)"));
    CHECK(!store.UpdateEvent(-1, 1, 1, 0, true, false, L"Bad index"));
    CHECK(!store.UpdateEvent(5, 1, 1, 0, true, false, L"Bad index"));
    CHECK(store.Count() == 2);
    CHECK(store.At(0).day == 16 && store.At(0).month == 7 && std::wcscmp(store.At(0).name, L"Giỗ ông nội (mới)") == 0);
    CHECK(FileContainsUtf8Substr(mainFile, "# Keep Header Comment 1"));
    CHECK(FileContainsUtf8Substr(mainFile, "; Keep Semicolon Comment 2"));

    CHECK(store.DeleteEvent(1));
    CHECK(!store.DeleteEvent(5));
    CHECK(store.Count() == 1);
    CHECK(store.At(0).day == 16);
    CHECK(FileContainsUtf8Substr(mainFile, "# Keep Header Comment 1"));

    CHECK(store.ExportToFile(exportFile));
    CHECK(FileContainsUtf8Substr(exportFile, "# Keep Header Comment 1"));
    model::EventStore exported;
    exported.SetPathForTest(exportFile);
    exported.ReloadIfChanged();
    CHECK(exported.Count() == 1);
    CHECK(exported.At(0).day == 16 && std::wcscmp(exported.At(0).name, L"Giỗ ông nội (mới)") == 0);

    const char* importUtf8 =
        "\xEF\xBB\xBF"
        "# Imported file\r\n"
        "16/7 ÂM = GIỖ ÔNG NỘI (MỚI)\r\n"
        "25/12/2026 dương = Sự kiện cuối năm\r\n"
        "1/6n âm = Tháng 6 nhuận\r\n";
    CHECK(WriteRawUtf8File(importFile, importUtf8));
    CHECK(store.ImportFromFile(importFile) == 2);
    CHECK(store.Count() == 3);
    CHECK(store.ImportFromFile(importFile) == 0);
    CHECK(store.Count() == 3);
    CHECK(store.At(1).day == 25 && store.At(1).month == 12 && store.At(1).year == 2026 && !store.At(1).isLunar);
    CHECK(store.At(2).day == 1 && store.At(2).month == 6 && store.At(2).isLunar && store.At(2).leap);

    CHECK(store.ImportFromFile(L"Z:\\nonexistent_vnl_file_999.txt") == -1);

    DeleteFileW(mainFile);
    DeleteFileW(exportFile);
    DeleteFileW(importFile);
}

void TestFromLunarEdgeCases() {
    using namespace model::lunar;

    CHECK(FromLunarToJdn(0, 1, 2026, false) == 0);
    CHECK(FromLunarToJdn(31, 1, 2026, false) == 0);
    CHECK(FromLunarToJdn(1, 0, 2026, false) == 0);
    CHECK(FromLunarToJdn(1, 13, 2026, false) == 0);

    CHECK(FromLunarToJdn(29, 12, 2024, false) == Jdn(28, 1, 2025));
    CHECK(FromLunarToJdn(30, 12, 2024, false) == 0);

    for (int m = 1; m <= 12; ++m) {
        CHECK(FromLunarToJdn(1, m, 2026, true) == 0);
    }

    CHECK(FromLunarToJdn(1, 6, 2025, true) == Jdn(25, 7, 2025));
    CHECK(FromLunarToJdn(1, 5, 2025, true) == 0);
    CHECK(FromLunarToJdn(1, 7, 2025, true) == 0);

    int j2033Leap11 = FromLunarToJdn(1, 11, 2033, true);
    CHECK(j2033Leap11 > 0);
    LunarDate check33 = ToLunarJdn(j2033Leap11);
    CHECK(check33.day == 1 && check33.month == 11 && check33.year == 2033 && check33.leap);
    CHECK(FromLunarToJdn(1, 12, 2033, true) == 0);

    int leapMonthCount = 0;
    int start = Jdn(1, 1, 1850);
    int end = Jdn(31, 12, 2150);
    for (int j = start; j <= end; ++j) {
        LunarDate l = ToLunarJdn(j);
        if (l.leap && l.day == 1) {
            leapMonthCount++;
            CHECK(FromLunarToJdn(1, l.month, l.year, true) == j);
            int nonLeap = FromLunarToJdn(1, l.month, l.year, false);
            CHECK(nonLeap > 0 && nonLeap < j);
        }
    }
    CHECK(leapMonthCount > 100);
}

void TestCalendarModelNavigationAndReminders() {
    model::EventStore store;
    wchar_t sample[] = L"19/10 âm = Kỷ niệm gia đình\n20/10 âm = Họp mặt ngày mai\n";
    store.ParseBufferForTest(sample);

    model::CalendarModel cal;
    cal.SetFirstDaySun0(1);
    cal.SetTodayDate(2026, 11, 27);
    cal.GoToToday(store);
    CHECK(cal.ViewYear() == 2026 && cal.ViewMonth() == 11);
    CHECK(cal.IsViewingCurrentMonth());
    CHECK(cal.TodayLunar().day == 19 && cal.TodayLunar().month == 10);
    CHECK(cal.DaysToTet() == 71);

    cal.CycleViewMode(store);
    CHECK(cal.Mode() == model::ViewMode::Months);
    cal.CycleViewMode(store);
    CHECK(cal.Mode() == model::ViewMode::Years);
    cal.PickYear(2027);
    CHECK(cal.Mode() == model::ViewMode::Months && cal.ViewYear() == 2027);
    cal.PickMonth(2, store);
    CHECK(cal.Mode() == model::ViewMode::Days && cal.ViewMonth() == 2);
    CHECK(!cal.IsViewingCurrentMonth());

    int tet2027 = model::lunar::Jdn(6, 2, 2027);
    cal.JumpToJdn(tet2027, store);
    CHECK(cal.SelectedIndex() >= 0);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == tet2027);

    wchar_t fmt[128]{};
    cal.FormatLongDate(2026, 11, 27, true, fmt, 128);
    CHECK(std::wcscmp(fmt, L"Thứ Sáu, 27 tháng 11, 2026") == 0);
    cal.FormatMonthYearTitle(2026, 11, true, fmt, 128);
    CHECK(std::wcscmp(fmt, L"Tháng 11, 2026") == 0);

    model::AppSettings cfg;
    cfg.remindersEnabled = true;
    cfg.remindLunarDays = true;
    cfg.reminderLeadDays = 1;
    core::Str title, body;
    CHECK(cal.BuildDailyReminder(store, cfg, title, body));
    CHECK(std::wcsstr(title.s, L"19/10 Bính Ngọ") != nullptr);
    CHECK(std::wcsstr(body.s, L"Hôm nay: Kỷ niệm gia đình") != nullptr);
    CHECK(std::wcsstr(body.s, L"Ngày mai: Họp mặt ngày mai") != nullptr);
}

void TestUpcomingEventsAndSmartReminders() {
    using namespace model::lunar;

    model::AppSettings cfg;
    CHECK(cfg.reminderLeadDays == 1);
    cfg.CycleReminderLeadDays(); CHECK(cfg.reminderLeadDays == 3);
    cfg.CycleReminderLeadDays(); CHECK(cfg.reminderLeadDays == 7);
    cfg.CycleReminderLeadDays(); CHECK(cfg.reminderLeadDays == 1);
    CHECK(model::AppSettings::NormalizeLeadDays(99) == 1);
    CHECK(model::AppSettings::NormalizeLeadDays(3) == 3);
    CHECK(model::AppSettings::NormalizeLeadDays(7) == 7);

    model::EventStore store;
    wchar_t sample[] =
        L"10/1/2025 dương = Sự kiện đã qua xa\n"
        L"29/2 dương = Sinh nhật 29/2\n"
        L"1/1 âm = Mùng 1 Tết\n"
        L"30/12 âm = Tất niên tháng thiếu\n"
        L"22/1/2025 dương = Gần nhất\n"
        L"15/1/2025 dương = Sự kiện đã qua gần\n";
    store.ParseBufferForTest(sample);
    CHECK(store.Count() == 6);

    model::CalendarModel cal;
    int fromJdn = Jdn(20, 1, 2025);
    model::UpcomingEvent list[16]{};
    int n = cal.ComputeUpcomingEvents(store, fromJdn, list, 16);
    CHECK(n == 6);

    CHECK(!list[0].isPast && list[0].daysUntil == 2 && list[0].targetJdn == Jdn(22, 1, 2025));
    CHECK(!list[1].isPast && list[1].daysUntil == 8 && list[1].targetJdn == Jdn(28, 1, 2025));
    CHECK(!list[2].isPast && list[2].daysUntil == 9 && list[2].targetJdn == Jdn(29, 1, 2025));
    CHECK(!list[3].isPast && list[3].targetJdn == Jdn(29, 2, 2028));
    CHECK(list[4].isPast && list[4].daysUntil == -1 && list[4].targetJdn == Jdn(15, 1, 2025));
    CHECK(list[5].isPast && list[5].daysUntil == -1 && list[5].targetJdn == Jdn(10, 1, 2025));

    model::EventStore remStore;
    wchar_t remSample[] =
        L"20/10 âm = Sự kiện 1 ngày\n"
        L"22/10 âm = Sự kiện 3 ngày\n"
        L"26/10 âm = Sự kiện 7 ngày\n"
        L"27/10 âm = Sự kiện 8 ngày\n";
    remStore.ParseBufferForTest(remSample);
    cal.SetTodayDate(2026, 11, 27);

    core::Str title, body;
    cfg.remindersEnabled = true;
    cfg.remindLunarDays = false;

    cfg.reminderLeadDays = 1;
    CHECK(cal.BuildDailyReminder(remStore, cfg, title, body));
    CHECK(std::wcsstr(body.s, L"Ngày mai: Sự kiện 1 ngày") != nullptr);
    CHECK(std::wcsstr(body.s, L"Sự kiện 3 ngày") == nullptr);
    CHECK(std::wcsstr(body.s, L"Sự kiện 7 ngày") == nullptr);

    cfg.reminderLeadDays = 3;
    CHECK(cal.BuildDailyReminder(remStore, cfg, title, body));
    CHECK(std::wcsstr(body.s, L"Ngày mai: Sự kiện 1 ngày") != nullptr);
    CHECK(std::wcsstr(body.s, L"Còn 3 ngày: Sự kiện 3 ngày") != nullptr);
    CHECK(std::wcsstr(body.s, L"Sự kiện 7 ngày") == nullptr);

    cfg.reminderLeadDays = 7;
    CHECK(cal.BuildDailyReminder(remStore, cfg, title, body));
    CHECK(std::wcsstr(body.s, L"Ngày mai: Sự kiện 1 ngày") != nullptr);
    CHECK(std::wcsstr(body.s, L"Còn 3 ngày: Sự kiện 3 ngày") != nullptr);
    CHECK(std::wcsstr(body.s, L"Còn 7 ngày: Sự kiện 7 ngày") != nullptr);
    CHECK(std::wcsstr(body.s, L"Sự kiện 8 ngày") == nullptr);

    int ramJdn = FromLunarToJdn(15, 11, 2026, false);
    int ry = 0, rm = 0, rd = 0;
    JdnToDate(ramJdn, ry, rm, rd);
    model::EventStore ramStore;
    wchar_t ramSample[] = L"15/11 âm = Giỗ ngày Rằm\n";
    ramStore.ParseBufferForTest(ramSample);
    cal.SetTodayDate(ry, rm, rd);
    CHECK(cal.TodayLunar().day == 15 && cal.TodayLunar().month == 11);

    cfg.remindersEnabled = false;
    cfg.remindLunarDays = true;
    CHECK(cal.BuildDailyReminder(ramStore, cfg, title, body));
    CHECK(std::wcsstr(body.s, L"Ngày Rằm (Vọng)") != nullptr);
    CHECK(std::wcsstr(body.s, L"Giỗ ngày Rằm") == nullptr);

    cfg.remindersEnabled = true;
    cfg.remindLunarDays = false;
    CHECK(cal.BuildDailyReminder(ramStore, cfg, title, body));
    CHECK(std::wcsstr(body.s, L"Giỗ ngày Rằm") != nullptr);
    CHECK(std::wcsstr(body.s, L"Ngày Rằm (Vọng)") == nullptr);

    cfg.remindersEnabled = false;
    cfg.remindLunarDays = false;
    CHECK(!cal.BuildDailyReminder(ramStore, cfg, title, body));
}

void TestMoveSelectionByDays() {
    using namespace model::lunar;
    model::EventStore store;
    model::CalendarModel cal;
    cal.SetFirstDaySun0(1);
    cal.SetTodayDate(2026, 11, 15);
    cal.GoToToday(store);
    CHECK(cal.SelectedIndex() == -1);

    CHECK(cal.MoveSelectionByDays(1, store));
    CHECK(cal.SelectedIndex() >= 0);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(16, 11, 2026));
    CHECK(cal.ViewYear() == 2026 && cal.ViewMonth() == 11);

    CHECK(cal.MoveSelectionByDays(-1, store));
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(15, 11, 2026));
    CHECK(cal.MoveSelectionByDays(7, store));
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(22, 11, 2026));
    CHECK(cal.MoveSelectionByDays(-7, store));
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(15, 11, 2026));

    cal.JumpToJdn(Jdn(30, 11, 2026), store);
    CHECK(cal.MoveSelectionByDays(1, store));
    CHECK(cal.ViewYear() == 2026 && cal.ViewMonth() == 12);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(1, 12, 2026));

    CHECK(cal.MoveSelectionByDays(-1, store));
    CHECK(cal.ViewYear() == 2026 && cal.ViewMonth() == 11);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(30, 11, 2026));

    cal.JumpToJdn(Jdn(31, 12, 2026), store);
    CHECK(cal.MoveSelectionByDays(1, store));
    CHECK(cal.ViewYear() == 2027 && cal.ViewMonth() == 1);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(1, 1, 2027));

    CHECK(cal.MoveSelectionByDays(-1, store));
    CHECK(cal.ViewYear() == 2026 && cal.ViewMonth() == 12);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(31, 12, 2026));

    CHECK(cal.MoveSelectionByDays(7, store));
    CHECK(cal.ViewYear() == 2027 && cal.ViewMonth() == 1);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(7, 1, 2027));

    CHECK(cal.MoveSelectionByDays(-7, store));
    CHECK(cal.ViewYear() == 2026 && cal.ViewMonth() == 12);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(31, 12, 2026));

    cal.ChangeMonth(1, store);
    CHECK(cal.SelectedIndex() == -1);
    CHECK(cal.MoveSelectionByDays(1, store));
    CHECK(cal.ViewYear() == 2027 && cal.ViewMonth() == 1);
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(2, 1, 2027));

    cal.CycleViewMode(store);
    CHECK(cal.Mode() == model::ViewMode::Months);
    CHECK(!cal.MoveSelectionByDays(1, store));

    cal.JumpToJdn(Jdn(1, 1, model::CalendarModel::kMinYear), store);
    CHECK(!cal.MoveSelectionByDays(-1, store));
    CHECK(!cal.MoveSelectionByDays(-7, store));
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(1, 1, model::CalendarModel::kMinYear));

    cal.JumpToJdn(Jdn(31, 12, model::CalendarModel::kMaxYear), store);
    CHECK(!cal.MoveSelectionByDays(1, store));
    CHECK(!cal.MoveSelectionByDays(7, store));
    CHECK(cal.CellAt(cal.SelectedIndex()).jdn == Jdn(31, 12, model::CalendarModel::kMaxYear));
}

void TestSettingsResetDefaults() {
    model::AppSettings cfg;
    cfg.replaceFlyout = false;
    cfg.trayEnabled = false;
    cfg.dynamicTrayIcon = false;
    cfg.remindersEnabled = false;
    cfg.remindLunarDays = false;
    cfg.reminderLeadDays = 7;
    cfg.vnDates = false;
    cfg.compactLunar = false;
    cfg.showHoangDao = false;
    cfg.hotkeyMode = 3;

    cfg.ResetDefaults<false>();

    CHECK(cfg.replaceFlyout == true);
    CHECK(cfg.trayEnabled == true);
    CHECK(cfg.dynamicTrayIcon == true);
    CHECK(cfg.remindersEnabled == true);
    CHECK(cfg.remindLunarDays == true);
    CHECK(cfg.reminderLeadDays == 1);
    CHECK(cfg.vnDates == true);
    CHECK(cfg.compactLunar == true);
    CHECK(cfg.showHoangDao == true);
    CHECK(cfg.hotkeyMode == 0);
}

void TestConsistencyAndRoundTrip() {
    using namespace model::lunar;
    CHECK(IsValidSolarDate(2024, 2, 29));
    CHECK(!IsValidSolarDate(2026, 2, 29));

    LunarDate l25 = ToLunar(2025, 7, 25);
    CHECK(l25.day == 1 && l25.month == 6 && l25.year == 2025 && l25.leap);
    CHECK(FromLunarToJdn(1, 6, 2025, true) == Jdn(25, 7, 2025));

    int start = Jdn(1, 1, 1950), end = Jdn(31, 12, 2150), prevDay = -1;
    for (int j = start; j <= end; ++j) {
        int y, m, d;
        JdnToDate(j, y, m, d);
        LunarDate l = ToLunar(y, m, d);
        CHECK(l.day >= 1 && l.day <= 30 && l.month >= 1 && l.month <= 12);
        if (prevDay != -1) {
            bool okStep = (l.day == prevDay + 1) || (l.day == 1 && (prevDay == 29 || prevDay == 30));
            if (!(y == 1968 && m == 1 && d == 1)) CHECK(okStep);
        }
        prevDay = l.day;
        if (l.day == 1 || l.day == 15 || (j % 7 == 0)) {
            int rt = FromLunarToJdn(l.day, l.month, l.year, l.leap);
            if (!(y == 1967 && m == 12) && !(y == 1968 && m == 1)) CHECK(rt == j);
        }
    }
}

}

int main() {
    TestCoreStr();
    TestKnownTetDates();
    TestNewYearsEve29And30();
    TestSolarTermsAndHoangDao();
    TestEventStore();
    TestEventStoreMaxLimit();
    TestEventStoreCrudAndBackupImport();
    TestFromLunarEdgeCases();
    TestCalendarModelNavigationAndReminders();
    TestUpcomingEventsAndSmartReminders();
    TestMoveSelectionByDays();
    TestSettingsResetDefaults();
    TestConsistencyAndRoundTrip();
    if (g_failures == 0) {
        std::printf("ALL MVC CORE & MODEL TESTS PASSED.\n");
        return 0;
    }
    std::printf("%d TEST(S) FAILED.\n", g_failures);
    return 1;
}
