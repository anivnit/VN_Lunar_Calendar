#pragma once
#include <windows.h>
#include <shellapi.h>
#include "../core/str.h"
#include "../core/win_dpi.h"

#if defined(_MSC_VER)
#pragma warning(push, 3)
#include <uiautomationclient.h>
#pragma warning(pop)
#define VNL_HAS_UIA_HEADER 1
#elif defined(__has_include)
#if __has_include(<uiautomationclient.h>)
#include <uiautomationclient.h>
#define VNL_HAS_UIA_HEADER 1
#else
#define VNL_HAS_UIA_HEADER 0
#endif
#else
#define VNL_HAS_UIA_HEADER 0
#endif

namespace controller {

struct ITaskbarListener {
    virtual ~ITaskbarListener() = default;
    virtual bool ShouldIgnoreForegroundShift(HWND fgHwnd) const = 0;
    virtual bool IsCalendarVisibleAndSettled() const = 0;
    virtual void OnForeignForegroundActivated() = 0;
    virtual void OnTaskbarClockFlyoutIntercepted(const RECT& clockRect) = 0;
};

class TaskbarHook {
public:
    ~TaskbarHook() { Uninstall(); }

    void SetListener(ITaskbarListener* listener) { listener_ = listener; }

    bool Install() {
        if (hook_) return true;
        s_active_ = this;
        hook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                StaticProc, 0, 0,
                                WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        if (!hook_) {
            s_active_ = nullptr;
            return false;
        }
        return true;
    }

    void Uninstall() {
        if (hook_) {
            UnhookWinEvent(hook_);
            hook_ = nullptr;
        }
        if (s_active_ == this) s_active_ = nullptr;
        ReleaseUia();
    }

    bool IsInstalled() const { return hook_ != nullptr; }

    static bool FindTaskbarForMonitor(HMONITOR mon, RECT& outRect) {
        auto checkClass = [&](const wchar_t* cls) {
            HWND tb = nullptr;
            while ((tb = FindWindowExW(nullptr, tb, cls, nullptr)) != nullptr) {
                if (MonitorFromWindow(tb, MONITOR_DEFAULTTONEAREST) == mon && GetWindowRect(tb, &outRect)) {
                    return true;
                }
            }
            return false;
        };
        return checkClass(L"Shell_TrayWnd") || checkClass(L"Shell_SecondaryTrayWnd");
    }

    static void PlacePopup(const RECT* anchor, int w, int h, double scale, int& x, int& y) {
        RECT a{};
        if (anchor) {
            a = *anchor;
        } else {
            HWND primaryTb = FindWindowW(L"Shell_TrayWnd", nullptr);
            if (!primaryTb || !GetWindowRect(primaryTb, &a)) {
                POINT pt;
                GetCursorPos(&pt);
                a = {pt.x, pt.y, pt.x, pt.y};
            }
        }

        HMONITOR mon = MonitorFromRect(&a, MONITOR_DEFAULTTONEAREST);
        RECT tbRect{};
        bool haveTaskbarRect = FindTaskbarForMonitor(mon, tbRect);

        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);
        RECT wa = mi.rcWork;
        const RECT& mr = mi.rcMonitor;

        APPBARDATA abd{};
        abd.cbSize = sizeof(abd);
        bool autoHide = (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0;

        int edge = 0;
        if (wa.top > mr.top) edge = 1;
        else if (wa.left > mr.left) edge = 2;
        else if (wa.right < mr.right) edge = 3;
        else if (autoHide && haveTaskbarRect) {
            int tbW = tbRect.right - tbRect.left;
            int tbH = tbRect.bottom - tbRect.top;
            if (tbW >= tbH) {
                if (tbRect.top <= mr.top + 8) { edge = 1; wa.top = core::MaxI(wa.top, tbRect.bottom); }
                else { edge = 0; wa.bottom = (tbRect.top < wa.bottom) ? tbRect.top : wa.bottom; }
            } else {
                if (tbRect.left <= mr.left + 8) { edge = 2; wa.left = core::MaxI(wa.left, tbRect.right); }
                else { edge = 3; wa.right = (tbRect.left < wa.right) ? tbRect.left : wa.right; }
            }
        }

        int gap = static_cast<int>(10.0 * scale + 0.5);
        if (edge == 1) {
            x = core::ClampI(a.right - w - gap, wa.left + gap, wa.right - w - gap);
            y = wa.top + gap;
        } else if (edge == 2) {
            x = wa.left + gap;
            y = core::ClampI(a.bottom - h - gap, wa.top + gap, wa.bottom - h - gap);
        } else if (edge == 3) {
            x = wa.right - w - gap;
            y = core::ClampI(a.bottom - h - gap, wa.top + gap, wa.bottom - h - gap);
        } else {
            x = core::ClampI(a.right - w - gap, wa.left + gap, wa.right - w - gap);
            y = wa.bottom - h - gap;
        }
        if (y < wa.top + gap) y = wa.top + gap;
    }

private:
    enum class UiaClockVerdict { Unknown = 0, IsClock = 1, NotClock = 2 };

    struct ClockSearch {
        POINT pt;
        RECT rect;
        bool found;
    };

    static bool ContainsCI(const wchar_t* haystack, const wchar_t* needle) {
        if (!haystack || !haystack[0] || !needle || !needle[0]) return false;
        int nlen = static_cast<int>(wcslen(needle));
        int hlen = static_cast<int>(wcslen(haystack));
        if (nlen > hlen) return false;
        for (int i = 0; i <= hlen - nlen; ++i) {
            if (CompareStringOrdinal(haystack + i, nlen, needle, nlen, TRUE) == CSTR_EQUAL) return true;
        }
        return false;
    }

#if VNL_HAS_UIA_HEADER
    using PfnCoInitEx = HRESULT(WINAPI*)(LPVOID, DWORD);
    using PfnCoUninit = void(WINAPI*)();
    using PfnCoCreateInst = HRESULT(WINAPI*)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
    using PfnSysFreeStr = void(WINAPI*)(BSTR);

    static constexpr GUID kClsidCUIAutomation = {
        0xff48dba4, 0x60ef, 0x4201, {0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e}
    };
    static constexpr GUID kIidIUIAutomation = {
        0x30cbe57d, 0xd9d0, 0x452a, {0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee}
    };

    bool EnsureUiaReady() {
        if (uia_) return true;
        if (uiaTried_) return false;
        uiaTried_ = true;

        ole32Mod_ = LoadLibraryW(L"ole32.dll");
        oleAutMod_ = LoadLibraryW(L"oleaut32.dll");
        if (!ole32Mod_ || !oleAutMod_) {
            ReleaseUia();
            uiaTried_ = true;
            return false;
        }
        auto pCoInit = reinterpret_cast<PfnCoInitEx>(GetProcAddress(ole32Mod_, "CoInitializeEx"));
        pCoUninit_ = reinterpret_cast<PfnCoUninit>(GetProcAddress(ole32Mod_, "CoUninitialize"));
        auto pCoCreate = reinterpret_cast<PfnCoCreateInst>(GetProcAddress(ole32Mod_, "CoCreateInstance"));
        pSysFreeStr_ = reinterpret_cast<PfnSysFreeStr>(GetProcAddress(oleAutMod_, "SysFreeString"));
        if (!pCoInit || !pCoUninit_ || !pCoCreate || !pSysFreeStr_) {
            ReleaseUia();
            uiaTried_ = true;
            return false;
        }

        HRESULT hr = pCoInit(nullptr, 0x2);
        if (hr == S_OK || hr == S_FALSE) {
            comInit_ = true;
        } else if (hr != static_cast<HRESULT>(0x80010106)) {
            ReleaseUia();
            uiaTried_ = true;
            return false;
        }

        void* raw = nullptr;
        hr = pCoCreate(kClsidCUIAutomation, nullptr, 0x1, kIidIUIAutomation, &raw);
        if (FAILED(hr) || !raw) {
            ReleaseUia();
            uiaTried_ = true;
            return false;
        }
        uia_ = static_cast<IUIAutomation*>(raw);
        uia_->get_RawViewWalker(&walker_);
        return true;
    }

    void ReleaseUia() {
        if (walker_) {
            walker_->Release();
            walker_ = nullptr;
        }
        if (uia_) {
            uia_->Release();
            uia_ = nullptr;
        }
        if (comInit_ && pCoUninit_) {
            pCoUninit_();
            comInit_ = false;
        }
        pCoUninit_ = nullptr;
        pSysFreeStr_ = nullptr;
        if (oleAutMod_) {
            FreeLibrary(oleAutMod_);
            oleAutMod_ = nullptr;
        }
        if (ole32Mod_) {
            FreeLibrary(ole32Mod_);
            ole32Mod_ = nullptr;
        }
        uiaTried_ = false;
    }

    static bool IsExplicitNonClock(const wchar_t* aid, const wchar_t* cls) {
        static const wchar_t* kRejectIds[] = {
            L"ControlCenter", L"QuickSettings", L"ShowDesktop", L"ShowHiddenIcons",
            L"Chevron", L"InputIndicator", L"TouchKeyboard", L"PenMenu",
            L"Widgets", L"Copilot", L"SearchButton", L"StartButton",
            L"TaskListButton", L"NotifyIconGeneratedAumid",
        };
        for (const wchar_t* k : kRejectIds) {
            if (ContainsCI(aid, k) || ContainsCI(cls, k)) return true;
        }
        return ContainsCI(cls, L"TrayShowDesktop");
    }

    static bool IsExplicitClockId(const wchar_t* aid, const wchar_t* cls) {
        static const wchar_t* kClockIds[] = {
            L"ClockButton", L"ClockSystemTray", L"DateTimeIconContent",
            L"DateAndTime", L"TrayClock",
        };
        for (const wchar_t* k : kClockIds) {
            if (ContainsCI(aid, k) || ContainsCI(cls, k)) return true;
        }
        return false;
    }

    static bool IsValidClockRect(const RECT& r, const RECT& tb, double tbScale) {
        int rw = r.right - r.left;
        int rh = r.bottom - r.top;
        int tbW = tb.right - tb.left;
        int tbH = tb.bottom - tb.top;
        if (rw <= 0 || rh <= 0) return false;
        if (tbW >= tbH) {
            if (rw < static_cast<int>(20.0 * tbScale) || rw > tbW / 2) return false;
            if (rh > tbH + static_cast<int>(12.0 * tbScale)) return false;
        } else {
            if (rh < static_cast<int>(20.0 * tbScale) || rh > tbH / 2) return false;
            if (rw > tbW + static_cast<int>(12.0 * tbScale)) return false;
        }
        return true;
    }

    UiaClockVerdict DetectClockViaUia(const RECT& tr, double tbScale, POINT pt, RECT* out) {
        if (!EnsureUiaReady() || !uia_ || !pSysFreeStr_) return UiaClockVerdict::Unknown;

        IUIAutomationElement* cur = nullptr;
        if (FAILED(uia_->ElementFromPoint(pt, &cur)) || !cur) {
            return UiaClockVerdict::Unknown;
        }

        UiaClockVerdict verdict = UiaClockVerdict::Unknown;
        RECT matchedRect{};
        bool haveRect = false;

        for (int depth = 0; depth < 4 && cur; ++depth) {
            BSTR bAid = nullptr, bCls = nullptr, bName = nullptr;
            cur->get_CurrentAutomationId(&bAid);
            cur->get_CurrentClassName(&bCls);
            cur->get_CurrentName(&bName);

            RECT br{};
            bool okRect = SUCCEEDED(cur->get_CurrentBoundingRectangle(&br)) && IsValidClockRect(br, tr, tbScale);

            const wchar_t* aid = bAid ? bAid : L"";
            const wchar_t* cls = bCls ? bCls : L"";
            const wchar_t* name = bName ? bName : L"";

            bool stopAtContainer = ContainsCI(cls, L"TaskbarFrame") ||
                                   ContainsCI(cls, L"Shell_TrayWnd") ||
                                   ContainsCI(cls, L"Shell_SecondaryTrayWnd") ||
                                   ContainsCI(aid, L"TaskbarFrame");

            if (!stopAtContainer) {
                if (IsExplicitNonClock(aid, cls)) {
                    verdict = UiaClockVerdict::NotClock;
                } else if (IsExplicitClockId(aid, cls)) {
                    verdict = UiaClockVerdict::IsClock;
                    if (okRect) { matchedRect = br; haveRect = true; }
                } else if (ContainsCI(aid, L"SystemTrayIcon") ||
                           ContainsCI(cls, L"OmniButton") ||
                           ContainsCI(cls, L"TextIconContent")) {
                    bool nameLooksClock = ContainsCI(name, L"Clock") ||
                                          ContainsCI(name, L"Đồng hồ") ||
                                          ContainsCI(name, L":");
                    bool nearClockEdge = false;
                    if (okRect) {
                        int tbW = tr.right - tr.left;
                        int tbH = tr.bottom - tr.top;
                        if (tbW >= tbH) {
                            nearClockEdge = (br.right >= tr.right - static_cast<int>(180.0 * tbScale));
                        } else {
                            nearClockEdge = (br.bottom >= tr.bottom - static_cast<int>(150.0 * tbScale));
                        }
                    }
                    if (nameLooksClock || (ContainsCI(aid, L"SystemTrayIcon") && nearClockEdge)) {
                        verdict = UiaClockVerdict::IsClock;
                        if (okRect) { matchedRect = br; haveRect = true; }
                    }
                }
            }

            if (bAid) pSysFreeStr_(bAid);
            if (bCls) pSysFreeStr_(bCls);
            if (bName) pSysFreeStr_(bName);

            if (verdict != UiaClockVerdict::Unknown || stopAtContainer || !walker_) {
                cur->Release();
                cur = nullptr;
                break;
            }

            IUIAutomationElement* parent = nullptr;
            HRESULT hrParent = walker_->GetParentElement(cur, &parent);
            cur->Release();
            cur = (SUCCEEDED(hrParent) && parent) ? parent : nullptr;
        }

        if (cur) cur->Release();

        if (verdict == UiaClockVerdict::IsClock && haveRect && out) {
            *out = matchedRect;
        }
        return verdict;
    }
#else
    void ReleaseUia() {}
    UiaClockVerdict DetectClockViaUia(const RECT&, double, POINT, RECT*) { return UiaClockVerdict::Unknown; }
#endif

    static BOOL CALLBACK EnumClockChild(HWND hwnd, LPARAM lp) {
        auto* p = reinterpret_cast<ClockSearch*>(lp);
        wchar_t cls[32]{};
        GetClassNameW(hwnd, cls, 32);
        if (wcscmp(cls, L"TrayClockWClass") == 0 || wcscmp(cls, L"ClockButton") == 0) {
            RECT r;
            if (GetWindowRect(hwnd, &r) && PtInRect(&r, p->pt)) {
                p->rect = r;
                p->found = true;
                return FALSE;
            }
        }
        return TRUE;
    }

    bool ClockAreaInTaskbar(HWND tb, POINT pt, RECT* out) {
        RECT tr;
        if (!GetWindowRect(tb, &tr) || !PtInRect(&tr, pt)) return false;

        ClockSearch s{pt, {}, false};
        EnumChildWindows(tb, EnumClockChild, reinterpret_cast<LPARAM>(&s));
        if (s.found) {
            *out = s.rect;
            return true;
        }

        double tbScale = core::DpiOfRect(&tr) / 96.0;
        RECT uiaRect{};
        UiaClockVerdict uiaVerdict = DetectClockViaUia(tr, tbScale, pt, &uiaRect);
        if (uiaVerdict == UiaClockVerdict::NotClock) return false;
        if (uiaVerdict == UiaClockVerdict::IsClock && (uiaRect.right > uiaRect.left)) {
            *out = uiaRect;
            return true;
        }

        int w = tr.right - tr.left;
        int h = tr.bottom - tr.top;
        if (w >= h) {
            int clockW = static_cast<int>(105.0 * tbScale + 0.5);
            int deskSliver = static_cast<int>(6.0 * tbScale + 0.5);
            RECT est{tr.right - clockW, tr.top, tr.right - deskSliver, tr.bottom};
            if (PtInRect(&est, pt)) { *out = est; return true; }
        } else {
            int clockH = static_cast<int>(96.0 * tbScale + 0.5);
            int deskSliver = static_cast<int>(6.0 * tbScale + 0.5);
            RECT est{tr.left, tr.bottom - clockH, tr.right, tr.bottom - deskSliver};
            if (PtInRect(&est, pt)) { *out = est; return true; }
        }
        return false;
    }

    bool ClockAreaAt(POINT pt, RECT* out) {
        HWND tb = nullptr;
        while ((tb = FindWindowExW(nullptr, tb, L"Shell_TrayWnd", nullptr)) != nullptr) {
            if (ClockAreaInTaskbar(tb, pt, out)) return true;
        }
        tb = nullptr;
        while ((tb = FindWindowExW(nullptr, tb, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
            if (ClockAreaInTaskbar(tb, pt, out)) return true;
        }
        return false;
    }

    static bool IsShellFlyoutProcess(HWND hwnd) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!proc) return false;
        wchar_t path[MAX_PATH]{};
        DWORD len = MAX_PATH;
        bool ok = false;
        if (QueryFullProcessImageNameW(proc, 0, path, &len)) {
            const wchar_t* name = wcsrchr(path, L'\\');
            name = name ? name + 1 : path;
            ok = _wcsicmp(name, L"ShellExperienceHost.exe") == 0 || _wcsicmp(name, L"ShellHost.exe") == 0;
        }
        CloseHandle(proc);
        return ok;
    }

    void OnForegroundEvent(HWND hwnd, LONG idObject) {
        if (idObject != OBJID_WINDOW || !hwnd || !listener_) return;
        if (listener_->ShouldIgnoreForegroundShift(hwnd)) return;

        wchar_t cls[48]{};
        GetClassNameW(hwnd, cls, 48);
        if (wcscmp(cls, L"#32768") == 0) return;

        if (listener_->IsCalendarVisibleAndSettled()) {
            listener_->OnForeignForegroundActivated();
            return;
        }
        if (wcscmp(cls, L"Windows.UI.Core.CoreWindow") != 0) return;

        POINT pt;
        GetCursorPos(&pt);
        RECT clock{};
        if (!ClockAreaAt(pt, &clock)) return;
        if (!IsShellFlyoutProcess(hwnd)) return;

        ShowWindow(hwnd, SW_HIDE);
        listener_->OnTaskbarClockFlyoutIntercepted(clock);
    }

    static void CALLBACK StaticProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG, DWORD, DWORD) {
        if (s_active_) s_active_->OnForegroundEvent(hwnd, idObject);
    }

    inline static TaskbarHook* s_active_ = nullptr;
    HWINEVENTHOOK hook_ = nullptr;
    ITaskbarListener* listener_ = nullptr;

#if VNL_HAS_UIA_HEADER
    HMODULE ole32Mod_ = nullptr;
    HMODULE oleAutMod_ = nullptr;
    PfnCoUninit pCoUninit_ = nullptr;
    PfnSysFreeStr pSysFreeStr_ = nullptr;
    IUIAutomation* uia_ = nullptr;
    IUIAutomationTreeWalker* walker_ = nullptr;
    bool comInit_ = false;
    bool uiaTried_ = false;
#endif
};

}
