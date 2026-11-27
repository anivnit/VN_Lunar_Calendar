#pragma once
#include <windows.h>
#include <strsafe.h>
#include "../core/str.h"

namespace model {

constexpr const wchar_t* kAppVersion = L"1.0.0.0";
constexpr const wchar_t* kAppVersionShort = L"v1.0";
constexpr const wchar_t* kRunKeyName = L"VN_LunarCalendar";
constexpr const wchar_t* kSettingsKey = L"Software\\VN_LunarCalendar";

constexpr const wchar_t* kHomepageUrl = L"https://muasimsodep.com";
constexpr const wchar_t* kReleasesUrl = L"https://github.com/anivnit/lichamvn";

constexpr int kHotkeyCount = 4;
struct HotkeyPreset {
    UINT mod;
    UINT vk;
    const wchar_t* label;
};
constexpr HotkeyPreset kHotkeys[kHotkeyCount] = {
    {MOD_WIN | MOD_ALT,     'L', L"Win+Alt+L"},
    {MOD_CONTROL | MOD_ALT, 'L', L"Ctrl+Alt+L"},
    {MOD_WIN,               'N', L"Win+N"},
    {0,                      0,  L"Tắt"},
};

struct AppSettings {
    bool replaceFlyout = true;
    bool trayEnabled = true;
    bool dynamicTrayIcon = true;
    bool remindersEnabled = true;
    bool remindLunarDays = true;
    int reminderLeadDays = 1;
    bool vnDates = true;
    bool compactLunar = true;
    bool showHoangDao = true;
    int hotkeyMode = 0;
    bool autorun = false;
    bool hotkeyRegistered = true;

    static int NormalizeLeadDays(int v) {
        return (v == 3 || v == 7) ? v : 1;
    }

    void CycleReminderLeadDays() {
        if (reminderLeadDays == 1) reminderLeadDays = 3;
        else if (reminderLeadDays == 3) reminderLeadDays = 7;
        else reminderLeadDays = 1;
    }

    template <bool Persist = true>
    void ResetDefaults() {
        replaceFlyout = true;
        trayEnabled = true;
        dynamicTrayIcon = true;
        remindersEnabled = true;
        remindLunarDays = true;
        reminderLeadDays = 1;
        vnDates = true;
        compactLunar = true;
        showHoangDao = true;
        hotkeyMode = 0;
        if constexpr (Persist) Save();
    }

    const HotkeyPreset& ActiveHotkey() const {
        return kHotkeys[core::ClampI(hotkeyMode, 0, kHotkeyCount - 1)];
    }

    static DWORD ReadDword(const wchar_t* name, DWORD def) {
        DWORD v = def, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, name, RRF_RT_REG_DWORD, nullptr, &v, &size);
        return v;
    }

    static void WriteDword(const wchar_t* name, DWORD value) {
        HKEY key = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) ==
            ERROR_SUCCESS) {
            RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
            RegCloseKey(key);
        }
    }

    static bool QueryAutorun() {
        DWORD type = 0, bytes = 0;
        LONG r = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", kRunKeyName,
                              RRF_RT_REG_SZ, &type, nullptr, &bytes);
        return r == ERROR_SUCCESS && bytes > sizeof(wchar_t);
    }

    bool SetAutorun(bool on) {
        HKEY key = nullptr;
        LONG r = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0,
                                 KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr);
        if (r != ERROR_SUCCESS) return false;
        if (on) {
            constexpr DWORD kStackCap = 2048;
            wchar_t stackExe[kStackCap]{};
            wchar_t* exeBuf = stackExe;
            DWORD cap = kStackCap;
            DWORD n = GetModuleFileNameW(nullptr, exeBuf, cap);
            while (n >= cap && cap < 32768) {
                if (exeBuf != stackExe) HeapFree(GetProcessHeap(), 0, exeBuf);
                cap *= 2;
                if (cap > 32768) cap = 32768;
                exeBuf = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cap * sizeof(wchar_t)));
                if (!exeBuf) { RegCloseKey(key); return false; }
                n = GetModuleFileNameW(nullptr, exeBuf, cap);
            }
            if (!n || n >= cap) {
                if (exeBuf != stackExe) HeapFree(GetProcessHeap(), 0, exeBuf);
                RegCloseKey(key);
                return false;
            }
            size_t valCap = static_cast<size_t>(n) + 16;
            wchar_t stackVal[kStackCap + 16]{};
            wchar_t* valBuf = (valCap <= kStackCap + 16)
                ? stackVal
                : static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, valCap * sizeof(wchar_t)));
            if (!valBuf) {
                if (exeBuf != stackExe) HeapFree(GetProcessHeap(), 0, exeBuf);
                RegCloseKey(key);
                return false;
            }
            if (FAILED(StringCchPrintfW(valBuf, valCap, L"\"%s\" --auto", exeBuf))) {
                if (valBuf != stackVal) HeapFree(GetProcessHeap(), 0, valBuf);
                if (exeBuf != stackExe) HeapFree(GetProcessHeap(), 0, exeBuf);
                RegCloseKey(key);
                return false;
            }
            r = RegSetValueExW(key, kRunKeyName, 0, REG_SZ, reinterpret_cast<const BYTE*>(valBuf),
                               static_cast<DWORD>((wcslen(valBuf) + 1) * sizeof(wchar_t)));
            if (valBuf != stackVal) HeapFree(GetProcessHeap(), 0, valBuf);
            if (exeBuf != stackExe) HeapFree(GetProcessHeap(), 0, exeBuf);
        } else {
            r = RegDeleteValueW(key, kRunKeyName);
            if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
        }
        RegCloseKey(key);
        bool ok = (r == ERROR_SUCCESS) && (on ? QueryAutorun() : !QueryAutorun());
        if (ok) autorun = on;
        return ok;
    }

    void Load() {
        replaceFlyout = ReadDword(L"ReplaceFlyout", 1) != 0;
        trayEnabled = ReadDword(L"TrayEnabled", 1) != 0;
        dynamicTrayIcon = ReadDword(L"DynamicTrayIcon", 1) != 0;
        remindersEnabled = ReadDword(L"RemindersEnabled", 1) != 0;
        remindLunarDays = ReadDword(L"RemindLunarDays", 1) != 0;
        reminderLeadDays = NormalizeLeadDays(static_cast<int>(ReadDword(L"ReminderLeadDays", 1)));
        vnDates = ReadDword(L"VietnameseDates", 1) != 0;
        compactLunar = ReadDword(L"CompactLunar", 1) != 0;
        showHoangDao = ReadDword(L"ShowHoangDao", 1) != 0;
        hotkeyMode = core::ClampI(static_cast<int>(ReadDword(L"HotkeyMode", 0)), 0, kHotkeyCount - 1);
        autorun = QueryAutorun();
    }

    void Save() const {
        WriteDword(L"ReplaceFlyout", replaceFlyout ? 1 : 0);
        WriteDword(L"TrayEnabled", trayEnabled ? 1 : 0);
        WriteDword(L"DynamicTrayIcon", dynamicTrayIcon ? 1 : 0);
        WriteDword(L"RemindersEnabled", remindersEnabled ? 1 : 0);
        WriteDword(L"RemindLunarDays", remindLunarDays ? 1 : 0);
        WriteDword(L"ReminderLeadDays", static_cast<DWORD>(NormalizeLeadDays(reminderLeadDays)));
        WriteDword(L"VietnameseDates", vnDates ? 1 : 0);
        WriteDword(L"CompactLunar", compactLunar ? 1 : 0);
        WriteDword(L"ShowHoangDao", showHoangDao ? 1 : 0);
        WriteDword(L"HotkeyMode", static_cast<DWORD>(hotkeyMode));
    }

    int LastReminderJdn() const { return static_cast<int>(ReadDword(L"LastReminderJdn", 0)); }
    void SetLastReminderJdn(int jdn) const { WriteDword(L"LastReminderJdn", static_cast<DWORD>(jdn)); }
};

}
