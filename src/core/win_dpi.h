#pragma once
#include <windows.h>
#include <commdlg.h>
#include "str.h"

#ifndef LOCALE_RETURN_NUMBER
#define LOCALE_RETURN_NUMBER 0x20000000
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef WM_DWMCOLORIZATIONCOLORCHANGED
#define WM_DWMCOLORIZATIONCOLORCHANGED 0x0320
#endif
#ifndef LOCALE_SSHORTESTDAYNAME1
#define LOCALE_SSHORTESTDAYNAME1 0x00000031
#endif

namespace core {

using PfnMonitorDpi = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
using PfnDwmSetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
using PfnSetDpiContext = BOOL(WINAPI*)(HANDLE);
using PfnSysMetricsDpi = int(WINAPI*)(int, UINT);

inline UINT DpiOfMonitor(HMONITOR mon) {
    static HMODULE sh = nullptr;
    static PfnMonitorDpi fn = nullptr;
    static bool init = false;
    if (!init) {
        init = true;
        sh = LoadLibraryW(L"shcore.dll");
        if (sh) fn = reinterpret_cast<PfnMonitorDpi>(GetProcAddress(sh, "GetDpiForMonitor"));
    }
    UINT dx = 96, dy = 96;
    if (fn && mon) fn(mon, 0, &dx, &dy);
    return dx ? dx : 96;
}

inline UINT DpiOfRect(const RECT* r) {
    return DpiOfMonitor(MonitorFromRect(r, MONITOR_DEFAULTTONEAREST));
}

inline int SmallIconSizeForDpi(UINT dpi) {
    static PfnSysMetricsDpi fn = nullptr;
    static bool init = false;
    if (!init) {
        init = true;
        HMODULE u = GetModuleHandleW(L"user32.dll");
        if (u) fn = reinterpret_cast<PfnSysMetricsDpi>(GetProcAddress(u, "GetSystemMetricsForDpi"));
    }
    int sz = fn ? fn(SM_CXSMICON, dpi ? dpi : 96) : GetSystemMetrics(SM_CXSMICON);
    return sz < 16 ? 16 : sz;
}

inline void ApplyDwmStyle(HWND hwnd, bool dark, COLORREF borderColor) {
    static HMODULE dwm = nullptr;
    static PfnDwmSetAttr fn = nullptr;
    static bool init = false;
    if (!init) {
        init = true;
        dwm = LoadLibraryW(L"dwmapi.dll");
        if (dwm) fn = reinterpret_cast<PfnDwmSetAttr>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    }
    if (!fn || !hwnd) return;
    DWORD corner = 2;
    fn(hwnd, 33, &corner, sizeof(corner));
    BOOL darkVal = dark ? TRUE : FALSE;
    if (FAILED(fn(hwnd, 20, &darkVal, sizeof(darkVal)))) {
        fn(hwnd, 19, &darkVal, sizeof(darkVal));
    }
    fn(hwnd, 34, &borderColor, sizeof(borderColor));
}

inline void EnableDpiAwareness() {
    HMODULE u = GetModuleHandleW(L"user32.dll");
    auto fn = u ? reinterpret_cast<PfnSetDpiContext>(GetProcAddress(u, "SetProcessDpiAwarenessContext")) : nullptr;
    if (fn && fn(reinterpret_cast<HANDLE>(-4))) return;
    SetProcessDPIAware();
}

struct FontPrefs {
    wchar_t ui[64] = L"Segoe UI";
    wchar_t display[64] = L"Segoe UI Light";

    static int CALLBACK EnumProc(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) {
        *reinterpret_cast<bool*>(lp) = true;
        return 0;
    }

    static bool HasFont(const wchar_t* face) {
        HDC dc = GetDC(nullptr);
        if (!dc) return false;
        LOGFONTW lf{};
        lf.lfCharSet = DEFAULT_CHARSET;
        CopyWStr(lf.lfFaceName, LF_FACESIZE, face);
        bool found = false;
        EnumFontFamiliesExW(dc, &lf, EnumProc, reinterpret_cast<LPARAM>(&found), 0);
        ReleaseDC(nullptr, dc);
        return found;
    }

    void Detect() {
        CopyWStr(ui, 64, HasFont(L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI");
        CopyWStr(display, 64, HasFont(L"Segoe UI Variable Display") ? L"Segoe UI Variable Display" : L"Segoe UI Light");
    }
};

inline void CopyTextToClipboard(HWND owner, const wchar_t* text) {
    if (!text || !text[0]) return;
    if (OpenClipboard(owner)) {
        EmptyClipboard();
        size_t bytes = (wcslen(text) + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem) {
            void* dst = GlobalLock(hMem);
            if (dst) {
                memcpy(dst, text, bytes);
                GlobalUnlock(hMem);
                if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
                    GlobalFree(hMem);
                }
            } else {
                GlobalFree(hMem);
            }
        }
        CloseClipboard();
    }
}

inline void CenterRectOnCursorMonitor(double wDip, double hDip,
                                      int& xOut, int& yOut, int& wOut, int& hOut, double& scaleOut) {
    POINT pt{};
    GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    scaleOut = DpiOfMonitor(mon) / 96.0;
    wOut = static_cast<int>(wDip * scaleOut + 0.5);
    hOut = static_cast<int>(hDip * scaleOut + 0.5);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    xOut = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - wOut) / 2;
    yOut = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - hOut) / 2;
}

inline bool PickOpenTxtFile(HWND owner, wchar_t* pathOut, int cap) {
    if (!pathOut || cap < 2) return false;
    pathOut[0] = 0;
    HMODULE mod = LoadLibraryW(L"comdlg32.dll");
    if (!mod) return false;
    using FnOpen = BOOL(WINAPI*)(LPOPENFILENAMEW);
    auto fn = reinterpret_cast<FnOpen>(GetProcAddress(mod, "GetOpenFileNameW"));
    bool ok = false;
    if (fn) {
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = L"File sự kiện (*.txt)\0*.txt\0Tất cả (*.*)\0*.*\0";
        ofn.lpstrFile = pathOut;
        ofn.nMaxFile = static_cast<DWORD>(cap);
        ofn.lpstrDefExt = L"txt";
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        ok = fn(&ofn) != FALSE;
    }
    FreeLibrary(mod);
    return ok;
}

inline bool PickSaveTxtFile(HWND owner, const wchar_t* defaultName, wchar_t* pathOut, int cap) {
    if (!pathOut || cap < 2) return false;
    CopyWStr(pathOut, static_cast<size_t>(cap), defaultName ? defaultName : L"events_backup.txt");
    HMODULE mod = LoadLibraryW(L"comdlg32.dll");
    if (!mod) return false;
    using FnSave = BOOL(WINAPI*)(LPOPENFILENAMEW);
    auto fn = reinterpret_cast<FnSave>(GetProcAddress(mod, "GetSaveFileNameW"));
    bool ok = false;
    if (fn) {
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = L"File sự kiện (*.txt)\0*.txt\0Tất cả (*.*)\0*.*\0";
        ofn.lpstrFile = pathOut;
        ofn.nMaxFile = static_cast<DWORD>(cap);
        ofn.lpstrDefExt = L"txt";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
        ok = fn(&ofn) != FALSE;
    }
    FreeLibrary(mod);
    return ok;
}

}
