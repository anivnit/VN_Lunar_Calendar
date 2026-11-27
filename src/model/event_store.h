#pragma once
#include <windows.h>
#include "../core/str.h"

namespace model {

constexpr int kMaxEvents = 256;

struct UserEvent {
    int day = 0;
    int month = 0;
    int year = 0;
    bool isLunar = true;
    bool leap = false;
    wchar_t name[96]{};
};

class EventStore {
public:
    static bool IsDirWritable(const wchar_t* dirWithSlash) {
        if (!dirWithSlash || !dirWithSlash[0]) return false;
        wchar_t probe[MAX_PATH]{};
        size_t len = wcslen(dirWithSlash);
        if (len + 24 >= MAX_PATH) return false;
        core::CopyWStr(probe, MAX_PATH, dirWithSlash);
        core::CopyWStr(probe + len, MAX_PATH - len, L".vnl_write_test.tmp");
        HANDLE h = CreateFileW(probe, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        CloseHandle(h);
        return true;
    }

    static bool BuildAppDataPath(wchar_t* outPath, size_t cap) {
        wchar_t appData[MAX_PATH]{};
        DWORD n = GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH);
        if (!n || n >= MAX_PATH - 34) return false;
        wchar_t dir[MAX_PATH]{};
        core::CopyWStr(dir, MAX_PATH, appData);
        size_t len = wcslen(dir);
        if (len > 0 && dir[len - 1] != L'\\') { dir[len++] = L'\\'; dir[len] = 0; }
        core::CopyWStr(dir + len, MAX_PATH - len, L"VN_LunarCalendar");
        if (!CreateDirectoryW(dir, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
        len = wcslen(dir);
        if (len + 12 >= cap) return false;
        core::CopyWStr(outPath, cap, dir);
        core::CopyWStr(outPath + len, cap - len, L"\\events.txt");
        return true;
    }

    void InitPath() {
        wchar_t exe[MAX_PATH]{};
        DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (n && n < MAX_PATH) {
            wchar_t* slash = wcsrchr(exe, L'\\');
            if (slash) *(slash + 1) = 0;
            else exe[0] = 0;
            size_t len = wcslen(exe);
            if (len > 0 && len + 12 < MAX_PATH && IsDirWritable(exe)) {
                core::CopyWStr(path_, MAX_PATH, exe);
                core::CopyWStr(path_ + len, MAX_PATH - len, L"events.txt");
                return;
            }
        }
        if (BuildAppDataPath(path_, MAX_PATH)) return;
        core::CopyWStr(path_, MAX_PATH, L"events.txt");
    }

    void SetPathForTest(const wchar_t* customPath) {
        core::CopyWStr(path_, MAX_PATH, customPath ? customPath : L"");
        loaded_ = false;
        lastWrite_ = {};
        lastSizeLow_ = lastSizeHigh_ = 0;
        count_ = 0;
    }

    const wchar_t* Path() const { return path_; }
    int Count() const { return count_; }
    bool IsFull() const { return count_ >= kMaxEvents; }

    const UserEvent& At(int idx) const {
        static const UserEvent kEmpty{};
        return (idx >= 0 && idx < count_) ? events_[idx] : kEmpty;
    }

    void ReloadIfChanged() {
        if (!path_[0]) InitPath();
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (!GetFileAttributesExW(path_, GetFileExInfoStandard, &data)) {
            if (loaded_ || count_ > 0) {
                count_ = 0;
                loaded_ = false;
                lastWrite_ = {};
                lastSizeLow_ = lastSizeHigh_ = 0;
            }
            return;
        }
        if (loaded_ &&
            data.ftLastWriteTime.dwLowDateTime == lastWrite_.dwLowDateTime &&
            data.ftLastWriteTime.dwHighDateTime == lastWrite_.dwHighDateTime &&
            data.nFileSizeLow == lastSizeLow_ &&
            data.nFileSizeHigh == lastSizeHigh_) {
            return;
        }
        lastWrite_ = data.ftLastWriteTime;
        lastSizeLow_ = data.nFileSizeLow;
        lastSizeHigh_ = data.nFileSizeHigh;
        loaded_ = true;
        count_ = 0;

        wchar_t* wbuf = ReadUtf8FileAsWide(path_);
        if (wbuf) {
            ParseText(wbuf);
            HeapFree(GetProcessHeap(), 0, wbuf);
        }
    }

    bool EnsureTemplateExists() {
        if (!path_[0]) InitPath();
        if (GetFileAttributesW(path_) != INVALID_FILE_ATTRIBUTES) return true;
        HANDLE h = CreateFileW(path_, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                               CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        const char* tpl = DefaultHeaderUtf8();
        DWORD written = 0;
        WriteFile(h, tpl, static_cast<DWORD>(strlen(tpl)), &written, nullptr);
        CloseHandle(h);
        return true;
    }

    bool AppendEvent(int day, int month, int year, bool isLunar, bool leap, const wchar_t* rawName) {
        if (loaded_) ReloadIfChanged();
        if (count_ >= kMaxEvents) return false;
        UserEvent ev{};
        if (!BuildCleanEvent(day, month, year, isLunar, leap, rawName, ev)) return false;
        if (!EnsureTemplateExists()) return false;

        core::FixedStr<220> line;
        FormatEventLine(ev, line);

        int u8Len = WideCharToMultiByte(CP_UTF8, 0, line.s, line.n, nullptr, 0, nullptr, nullptr);
        if (u8Len <= 0) return false;
        char* u8 = static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, u8Len + 4));
        if (!u8) return false;
        WideCharToMultiByte(CP_UTF8, 0, line.s, line.n, u8, u8Len, nullptr, nullptr);

        HANDLE h = CreateFileW(path_, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            HeapFree(GetProcessHeap(), 0, u8);
            return false;
        }
        LARGE_INTEGER sz{};
        bool needLeadingNewline = false;
        if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0) {
            LARGE_INTEGER tailPos{};
            tailPos.QuadPart = sz.QuadPart - 1;
            if (SetFilePointerEx(h, tailPos, nullptr, FILE_BEGIN)) {
                char lastCh = 0;
                DWORD rd = 0;
                if (ReadFile(h, &lastCh, 1, &rd, nullptr) && rd == 1 && lastCh != '\n') {
                    needLeadingNewline = true;
                }
            }
        }
        SetFilePointer(h, 0, nullptr, FILE_END);
        DWORD wr = 0;
        bool ok = true;
        if (needLeadingNewline) ok = WriteFile(h, "\r\n", 2, &wr, nullptr) != FALSE;
        if (ok) ok = WriteFile(h, u8, static_cast<DWORD>(u8Len), &wr, nullptr) != FALSE;
        CloseHandle(h);
        HeapFree(GetProcessHeap(), 0, u8);

        if (ok) {
            loaded_ = false;
            ReloadIfChanged();
        }
        return ok;
    }

    bool UpdateEvent(int index, int day, int month, int year, bool isLunar, bool leap, const wchar_t* rawName) {
        if (index < 0 || index >= count_) return false;
        UserEvent updated{};
        if (!BuildCleanEvent(day, month, year, isLunar, leap, rawName, updated)) return false;
        UserEvent backup = events_[index];
        events_[index] = updated;
        if (!path_[0]) InitPath();
        if (!SaveToFilePreservingComments(path_, path_)) {
            events_[index] = backup;
            return false;
        }
        loaded_ = false;
        ReloadIfChanged();
        return true;
    }

    bool DeleteEvent(int index) {
        if (index < 0 || index >= count_) return false;
        UserEvent removed = events_[index];
        for (int i = index; i + 1 < count_; ++i) events_[i] = events_[i + 1];
        --count_;
        if (!path_[0]) InitPath();
        if (!SaveToFilePreservingComments(path_, path_)) {
            for (int i = count_; i > index; --i) events_[i] = events_[i - 1];
            events_[index] = removed;
            ++count_;
            return false;
        }
        loaded_ = false;
        ReloadIfChanged();
        return true;
    }

    bool ExportToFile(const wchar_t* destPath) const {
        if (!destPath || !destPath[0]) return false;
        return SaveToFilePreservingComments(path_, destPath);
    }

    int ImportFromFile(const wchar_t* srcPath) {
        if (!srcPath || !srcPath[0]) return -1;
        if (loaded_) ReloadIfChanged();
        wchar_t* wbuf = ReadUtf8FileAsWide(srcPath);
        if (!wbuf) return -1;

        int added = 0;
        wchar_t* p = wbuf;
        while (*p) {
            wchar_t* line = p;
            while (*p && *p != L'\n' && *p != L'\r') ++p;
            wchar_t saved = *p;
            *p = 0;
            UserEvent parsed{};
            if (ParseLineInto(line, parsed)) {
                if (!ContainsDuplicate(parsed) && count_ < kMaxEvents) {
                    events_[count_++] = parsed;
                    ++added;
                }
            }
            if (!saved) break;
            ++p;
        }
        HeapFree(GetProcessHeap(), 0, wbuf);

        if (added > 0) {
            if (!path_[0]) InitPath();
            if (!SaveToFilePreservingComments(path_, path_)) {
                count_ -= added;
                return -1;
            }
            loaded_ = false;
            ReloadIfChanged();
        }
        return added;
    }

    int FindMatches(int sDay, int sMonth, int sYear,
                    int lDay, int lMonth, int lYear, bool lLeap,
                    wchar_t* outBuf, int outCap) const {
        if (outBuf && outCap > 0) outBuf[0] = 0;
        int matches = 0;
        int pos = 0;
        for (int i = 0; i < count_; ++i) {
            const UserEvent& e = events_[i];
            bool hit = e.isLunar
                ? (e.day == lDay && e.month == lMonth && e.leap == lLeap && (e.year == 0 || e.year == lYear))
                : (e.day == sDay && e.month == sMonth && (e.year == 0 || e.year == sYear));
            if (!hit) continue;
            if (outBuf && outCap > 1) {
                if (matches > 0 && pos + 3 < outCap) {
                    outBuf[pos++] = L' ';
                    outBuf[pos++] = L'\u2022';
                    outBuf[pos++] = L' ';
                }
                const wchar_t* p = e.name;
                while (*p && pos < outCap - 1) outBuf[pos++] = *p++;
                outBuf[pos] = 0;
            }
            matches++;
        }
        return matches;
    }

    void ParseBufferForTest(wchar_t* text) {
        count_ = 0;
        ParseText(text);
    }

private:
    static const char* DefaultHeaderUtf8() {
        return
            "\xEF\xBB\xBF"
            "# VN Lunar Calendar - Sự kiện cá nhân (ngày giỗ, sinh nhật âm/dương lịch)\r\n"
            "# Lưu file ở dạng UTF-8; lịch tự động đọc lại mỗi khi bạn mở.\r\n"
            "#\r\n"
            "# Cú pháp lặp hằng năm:   ngày/tháng [âm|dương] = Tên sự kiện\r\n"
            "# Cú pháp 1 lần theo năm: ngày/tháng/năm [âm|dương] = Tên sự kiện\r\n"
            "# (Nếu bỏ trống 'âm'/'dương', mặc định là Âm lịch. Thêm 'n' sau tháng nếu là tháng nhuận.)\r\n"
            "#\r\n"
            "# Ví dụ (bỏ dấu # ở đầu dòng để kích hoạt):\r\n"
            "# 15/7 âm = Giỗ ông nội\r\n"
            "# 20/10 dương = Kỷ niệm ngày cưới\r\n"
            "# 1/6n âm = Sự kiện tháng 6 nhuận\r\n"
            "# 25/12/2026 dương = Họp mặt cuối năm\r\n";
    }

    static bool BuildCleanEvent(int day, int month, int year, bool isLunar, bool leap,
                                const wchar_t* rawName, UserEvent& out) {
        if (!rawName || day < 1 || day > 31 || month < 1 || month > 12) return false;
        if (year != 0 && (year < 1900 || year > 2200)) return false;
        wchar_t clean[96]{};
        core::CopyWStr(clean, 96, rawName);
        core::TrimWStr(clean);
        if (!clean[0]) return false;

        out.day = day;
        out.month = month;
        out.year = year;
        out.isLunar = isLunar;
        out.leap = isLunar && leap;
        int pos = 0;
        for (const wchar_t* p = clean; *p && pos < 95; ++p) {
            if (*p != L'\r' && *p != L'\n') out.name[pos++] = *p;
        }
        out.name[pos] = 0;
        return pos > 0;
    }

    static void FormatEventLine(const UserEvent& ev, core::FixedStr<220>& line) {
        line.Clear();
        line.N(ev.day).C(L'/').N(ev.month);
        if (ev.isLunar && ev.leap) line.C(L'n');
        if (ev.year > 0) line.C(L'/').N(ev.year);
        line.A(ev.isLunar ? L" âm = " : L" dương = ");
        line.A(ev.name).A(L"\r\n");
    }

    bool ContainsDuplicate(const UserEvent& cand) const {
        for (int i = 0; i < count_; ++i) {
            const UserEvent& e = events_[i];
            if (e.day == cand.day && e.month == cand.month && e.year == cand.year &&
                e.isLunar == cand.isLunar && e.leap == cand.leap &&
                CompareStringOrdinal(e.name, -1, cand.name, -1, TRUE) == CSTR_EQUAL) {
                return true;
            }
        }
        return false;
    }

    static wchar_t* ReadUtf8FileAsWide(const wchar_t* filePath) {
        if (!filePath || !filePath[0]) return nullptr;
        HANDLE h = CreateFileW(filePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return nullptr;
        LARGE_INTEGER sz{};
        if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 512 * 1024) {
            CloseHandle(h);
            return nullptr;
        }
        DWORD bytes = static_cast<DWORD>(sz.QuadPart);
        if (bytes == 0) {
            CloseHandle(h);
            wchar_t* empty = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(wchar_t)));
            return empty;
        }
        char* raw = static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, bytes + 2));
        if (!raw) { CloseHandle(h); return nullptr; }
        DWORD read = 0;
        bool ok = ReadFile(h, raw, bytes, &read, nullptr) != FALSE;
        CloseHandle(h);
        if (!ok) { HeapFree(GetProcessHeap(), 0, raw); return nullptr; }
        raw[read] = 0;
        raw[read + 1] = 0;

        const char* utf8 = raw;
        DWORD utf8Len = read;
        if (read >= 3 &&
            static_cast<unsigned char>(raw[0]) == 0xEF &&
            static_cast<unsigned char>(raw[1]) == 0xBB &&
            static_cast<unsigned char>(raw[2]) == 0xBF) {
            utf8 += 3;
            utf8Len -= 3;
        }
        wchar_t* wbuf = nullptr;
        if (utf8Len == 0) {
            wbuf = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(wchar_t)));
        } else {
            int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, static_cast<int>(utf8Len), nullptr, 0);
            if (wlen > 0) {
                wbuf = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), 0, (wlen + 1) * sizeof(wchar_t)));
                if (wbuf) {
                    MultiByteToWideChar(CP_UTF8, 0, utf8, static_cast<int>(utf8Len), wbuf, wlen);
                    wbuf[wlen] = 0;
                }
            }
        }
        HeapFree(GetProcessHeap(), 0, raw);
        return wbuf;
    }

    static bool WriteWideAsUtf8(HANDLE h, const wchar_t* text, int len) {
        if (len <= 0) return true;
        int u8Len = WideCharToMultiByte(CP_UTF8, 0, text, len, nullptr, 0, nullptr, nullptr);
        if (u8Len <= 0) return false;
        char* u8 = static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, u8Len + 2));
        if (!u8) return false;
        WideCharToMultiByte(CP_UTF8, 0, text, len, u8, u8Len, nullptr, nullptr);
        DWORD wr = 0;
        bool ok = WriteFile(h, u8, static_cast<DWORD>(u8Len), &wr, nullptr) != FALSE;
        HeapFree(GetProcessHeap(), 0, u8);
        return ok;
    }

    bool SaveToFilePreservingComments(const wchar_t* sourcePath, const wchar_t* destPath) const {
        wchar_t* existingWide = (sourcePath && sourcePath[0]) ? ReadUtf8FileAsWide(sourcePath) : nullptr;

        HANDLE h = CreateFileW(destPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            if (existingWide) HeapFree(GetProcessHeap(), 0, existingWide);
            return false;
        }

        bool ok = true;
        bool wroteComments = false;
        if (existingWide && existingWide[0]) {
            DWORD wr = 0;
            ok = WriteFile(h, "\xEF\xBB\xBF", 3, &wr, nullptr) != FALSE;
            wchar_t* p = existingWide;
            while (ok && *p) {
                wchar_t* line = p;
                while (*p && *p != L'\n' && *p != L'\r') ++p;
                int lineLen = static_cast<int>(p - line);
                const wchar_t* scan = line;
                while (scan < line + lineLen && core::IsWideSpace(*scan)) ++scan;
                if (scan < line + lineLen && (*scan == L'#' || *scan == L';')) {
                    ok = WriteWideAsUtf8(h, line, lineLen) &&
                         WriteFile(h, "\r\n", 2, &wr, nullptr) != FALSE;
                    wroteComments = true;
                }
                if (*p == L'\r') ++p;
                if (*p == L'\n') ++p;
            }
            if (ok && !wroteComments) {
            }
        } else {
            const char* tpl = DefaultHeaderUtf8();
            DWORD wr = 0;
            ok = WriteFile(h, tpl, static_cast<DWORD>(strlen(tpl)), &wr, nullptr) != FALSE;
        }

        if (existingWide) HeapFree(GetProcessHeap(), 0, existingWide);

        core::FixedStr<220> line;
        for (int i = 0; ok && i < count_; ++i) {
            FormatEventLine(events_[i], line);
            ok = WriteWideAsUtf8(h, line.s, line.n);
        }

        CloseHandle(h);
        return ok;
    }

    static int ParseInt(const wchar_t*& p) {
        int v = 0;
        bool any = false;
        while (*p >= L'0' && *p <= L'9') { v = v * 10 + (*p - L'0'); ++p; any = true; }
        return any ? v : -1;
    }

    static bool StartsWithCI(const wchar_t* s, const wchar_t* prefix) {
        if (!s || !prefix) return false;
        int plen = static_cast<int>(wcslen(prefix));
        int slen = 0;
        while (slen < plen && s[slen]) ++slen;
        if (slen < plen) return false;
        return CompareStringOrdinal(s, plen, prefix, plen, TRUE) == CSTR_EQUAL;
    }

    static bool ParseLineInto(const wchar_t* line, UserEvent& ev) {
        const wchar_t* p = line;
        while (*p && core::IsWideSpace(*p)) ++p;
        if (!*p || *p == L'#' || *p == L';') return false;

        int day = ParseInt(p);
        if (day < 1 || day > 31) return false;
        if (*p != L'/' && *p != L'-') return false;
        ++p;
        int month = ParseInt(p);
        if (month < 1 || month > 12) return false;

        bool leap = false;
        if (*p == L'n' || *p == L'N') { leap = true; ++p; }

        int year = 0;
        if (*p == L'/' || *p == L'-') {
            ++p;
            int y = ParseInt(p);
            if (y < 1900 || y > 2200) return false;
            year = y;
        }

        while (*p && core::IsWideSpace(*p)) ++p;
        bool isLunar = true;
        if (*p != L'=') {
            if (StartsWithCI(p, L"dương") || StartsWithCI(p, L"duong") ||
                StartsWithCI(p, L"dl") || StartsWithCI(p, L"solar") ||
                ((*p == L'd' || *p == L'D') && (core::IsWideSpace(p[1]) || p[1] == L'='))) {
                isLunar = false;
            }
            while (*p && *p != L'=') ++p;
        }
        if (*p != L'=') return false;
        ++p;
        while (*p && core::IsWideSpace(*p)) ++p;
        if (!*p) return false;

        const wchar_t* end = p + wcslen(p);
        while (end > p && core::IsWideSpace(end[-1])) --end;
        if (end <= p) return false;

        ev.day = day;
        ev.month = month;
        ev.year = year;
        ev.isLunar = isLunar;
        ev.leap = isLunar && leap;
        int len = static_cast<int>(end - p);
        if (len > 95) len = 95;
        for (int i = 0; i < len; ++i) ev.name[i] = p[i];
        ev.name[len] = 0;
        return true;
    }

    void ParseText(wchar_t* text) {
        wchar_t* p = text;
        while (*p) {
            wchar_t* line = p;
            while (*p && *p != L'\n' && *p != L'\r') ++p;
            wchar_t saved = *p;
            *p = 0;
            if (count_ < kMaxEvents) {
                UserEvent parsed{};
                if (ParseLineInto(line, parsed)) events_[count_++] = parsed;
            }
            if (!saved) break;
            ++p;
        }
    }

    wchar_t path_[MAX_PATH]{};
    FILETIME lastWrite_{};
    DWORD lastSizeLow_ = 0;
    DWORD lastSizeHigh_ = 0;
    bool loaded_ = false;
    UserEvent events_[kMaxEvents]{};
    int count_ = 0;
};

}
