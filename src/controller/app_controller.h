#pragma once
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include "../core/str.h"
#include "../core/win_dpi.h"
#include "../core/gfx.h"
#include "../model/vn_lunar.h"
#include "../model/event_store.h"
#include "../model/settings_model.h"
#include "../model/calendar_model.h"
#include "../view/actions.h"
#include "../view/theme.h"
#include "../view/tray_icon_view.h"
#include "../view/calendar_view.h"
#include "../view/settings_view.h"
#include "../view/add_event_view.h"
#include "../view/events_manager_view.h"
#include "../view/converter_view.h"
#include "../view/about_view.h"
#include "taskbar_hook.h"

#ifndef WM_WTSSESSION_CHANGE
#define WM_WTSSESSION_CHANGE 0x02B1
#endif
#ifndef WTS_SESSION_LOCK
#define WTS_SESSION_LOCK 0x7
#endif
#ifndef WTS_SESSION_UNLOCK
#define WTS_SESSION_UNLOCK 0x8
#endif
#ifndef NOTIFY_FOR_THIS_SESSION
#define NOTIFY_FOR_THIS_SESSION 0
#endif

namespace controller {

class AppController final : public view::IAppActions, public ITaskbarListener {
public:
    static constexpr const wchar_t* kMainClassName = L"VN_LunarCalendarWnd";
    static constexpr const wchar_t* kMutexName = L"Local\\VN_LunarCalendar_SingleInstance";
    static constexpr int kAppIconResId = 1;

    static constexpr UINT WM_APP_TRAY = WM_APP + 1;
    static constexpr UINT WM_APP_CLOCK_CLICK = WM_APP + 2;
    static constexpr UINT WM_APP_SHOW_SETTINGS = WM_APP + 3;

    static constexpr UINT_PTR TIMER_CLOCK = 1;
    static constexpr UINT_PTR TIMER_MIDNIGHT = 2;
    static constexpr UINT_PTR TIMER_TOAST = 3;
    static constexpr UINT_PTR TIMER_FADE = 4;
    static constexpr UINT_PTR TIMER_STARTUP_REMINDER = 5;

    static constexpr int ID_HOTKEY_TOGGLE = 1;

    static constexpr int ID_MENU_OPEN = 1001;
    static constexpr int ID_MENU_REPLACE = 1002;
    static constexpr int ID_MENU_AUTORUN = 1003;
    static constexpr int ID_MENU_EXIT = 1004;
    static constexpr int ID_MENU_ABOUT = 1005;
    static constexpr int ID_MENU_SETTINGS = 1006;
    static constexpr int ID_MENU_EVENTS = 1007;
    static constexpr int ID_MENU_CONVERTER = 1008;

    static constexpr int ID_CTX_ADD_EVENT = 1100;
    static constexpr int ID_CTX_COPY = 1101;
    static constexpr int ID_CTX_TODAY = 1102;
    static constexpr int ID_CTX_CONVERTER = 1103;
    static constexpr int ID_CTX_EVENTS = 1104;
    static constexpr int ID_CTX_SETTINGS = 1105;
    static constexpr int ID_CTX_ABOUT = 1106;

    bool Init(HINSTANCE inst, bool autoStart) {
        inst_ = inst;
        core::EnableDpiAwareness();
        gfx::Api().Init();
        fonts_.Detect();

        events_.InitPath();
        events_.ReloadIfChanged();
        settings_.Load();
        theme_.LoadFromSystem();
        calendar_.LoadLocaleFirstDay();
        calendar_.SyncTodayFromSystem();

        if (!RegisterClasses()) {
            gfx::Api().Shutdown();
            return false;
        }

        mainHwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, kMainClassName,
                                    L"VN Lunar Calendar", WS_POPUP, 0, 0, 100, 100,
                                    nullptr, nullptr, inst_, this);
        if (!mainHwnd_) {
            gfx::Api().Shutdown();
            return false;
        }
        SetLayeredWindowAttributes(mainHwnd_, 0, 255, LWA_ALPHA);

        calendarView_.Bind(mainHwnd_, &fonts_, this);
        trayView_.Init(inst_, mainHwnd_, WM_APP_TRAY);
        settingsView_.Bind(inst_, mainHwnd_, &settings_, &events_, &theme_, &fonts_, this);
        addEventView_.Bind(inst_, mainHwnd_, &theme_, &fonts_, this);
        eventsManagerView_.Bind(inst_, mainHwnd_, &calendar_, &events_, &theme_, &fonts_, this);
        converterView_.Bind(inst_, mainHwnd_, &calendar_, &settings_, &events_, &theme_, &fonts_, this);
        aboutView_.Bind(inst_, mainHwnd_, &theme_, &fonts_, this);
        taskbarHook_.SetListener(this);

        taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");
        if (settings_.trayEnabled) trayView_.Update(calendar_, settings_, theme_, fonts_, true);

        ArmMidnightTimer();
        ApplyHotkey();
        RegisterSessionNotification();
        if (settings_.replaceFlyout) SetReplaceFlyout(true, nullptr);

        SetTimer(mainHwnd_, TIMER_STARTUP_REMINDER, 3000, nullptr);
        if (!autoStart) OnOpenSettings();
        return true;
    }

    int RunMessageLoop() {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Shutdown();
        return 0;
    }

    bool ShouldIgnoreForegroundShift(HWND fgHwnd) const override {
        if (fgHwnd == mainHwnd_ || inContextMenu_) return true;
        if (fgHwnd == addEventView_.Hwnd() || fgHwnd == eventsManagerView_.Hwnd() ||
            fgHwnd == converterView_.Hwnd() || fgHwnd == aboutView_.Hwnd()) {
            return true;
        }
        return false;
    }

    bool IsCalendarVisibleAndSettled() const override {
        return calendarView_.IsVisible() && (GetTickCount64() - shownTick_ > 300);
    }

    void OnForeignForegroundActivated() override {
        HideCalendar(true);
    }

    void OnTaskbarClockFlyoutIntercepted(const RECT& clockRect) override {
        pendingClock_ = clockRect;
        PostMessageW(mainHwnd_, WM_APP_CLOCK_CLICK, 0, 0);
    }

    void OnCalendarNavigate(int delta) override {
        calendar_.NavigateStep(delta, events_);
        RedrawCalendar();
    }

    void OnCalendarGoToday() override {
        calendar_.GoToToday(events_);
        RedrawCalendar();
    }

    void OnCalendarCycleViewMode() override {
        calendar_.CycleViewMode(events_);
        RedrawCalendar();
    }

    void OnCalendarPickMonth(int month1To12) override {
        calendar_.PickMonth(month1To12, events_);
        RedrawCalendar();
    }

    void OnCalendarPickYear(int year) override {
        calendar_.PickYear(year);
        RedrawCalendar();
    }

    void OnCalendarBackOrHide() override {
        if (calendar_.BackFromPicker(events_)) RedrawCalendar();
        else HideCalendar(false);
    }

    void OnCalendarSelectCell(int idx) override {
        calendar_.SelectCell(idx);
        RedrawCalendar();
    }

    void OnCalendarMoveSelection(int deltaDays) override {
        if (calendar_.MoveSelectionByDays(deltaDays, events_)) {
            RedrawCalendar();
        }
    }

    void OnCalendarActivateSelected() override {
        if (calendar_.Mode() == model::ViewMode::Days) {
            model::DayCell active = calendar_.ActiveInfoCell(calendarView_.HoverHit(), events_);
            OnOpenAddEventDialog(&active, -1);
        } else if (calendar_.Mode() == model::ViewMode::Months) {
            calendar_.PickMonth(calendar_.ViewMonth(), events_);
            RedrawCalendar();
        } else {
            calendar_.PickYear(calendar_.ViewYear());
            RedrawCalendar();
        }
    }

    void OnCalendarCopyActive() override {
        model::DayCell active = calendar_.ActiveInfoCell(calendarView_.HoverHit(), events_);
        core::LongStr out;
        calendar_.FormatFullCopyText(active, settings_, events_, out);
        core::CopyTextToClipboard(mainHwnd_, out.s);
        calendarView_.SetCopiedToast(true);
        SetTimer(mainHwnd_, TIMER_TOAST, 1500, nullptr);
        RedrawCalendar();
    }

    void OnCalendarOpenDateTimeSettings() override {
        HideCalendar(false);
        ShellExecuteW(nullptr, L"open", L"ms-settings:dateandtime", nullptr, nullptr, SW_SHOWNORMAL);
    }

    void OnCalendarContextMenu(const model::DayCell& activeCell) override {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, ID_CTX_ADD_EVENT, L"Thêm sự kiện cho ngày này...");
        AppendMenuW(menu, MF_STRING, ID_CTX_COPY, L"Sao chép thông tin ngày\tCtrl+C");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, ID_CTX_CONVERTER, L"Đổi ngày Âm \u2194 Dương...");
        AppendMenuW(menu, MF_STRING, ID_CTX_TODAY, L"Về hôm nay\tHome");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, ID_CTX_EVENTS, L"Quản lý sự kiện cá nhân...");
        AppendMenuW(menu, MF_STRING, ID_CTX_SETTINGS, L"Cấu hình...");
        AppendMenuW(menu, MF_STRING, ID_CTX_ABOUT, L"Giới thiệu...");

        POINT pt;
        GetCursorPos(&pt);
        inContextMenu_ = true;
        UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, mainHwnd_, nullptr);
        inContextMenu_ = false;
        DestroyMenu(menu);

        if (cmd == ID_CTX_ADD_EVENT) {
            OnOpenAddEventDialog(&activeCell, -1);
        } else if (cmd == ID_CTX_COPY) {
            OnCalendarCopyActive();
        } else if (cmd == ID_CTX_CONVERTER) {
            OnOpenConverter(&activeCell);
        } else if (cmd == ID_CTX_TODAY) {
            OnCalendarGoToday();
        } else if (cmd == ID_CTX_EVENTS) {
            OnOpenEventsManager();
        } else if (cmd == ID_CTX_SETTINGS) {
            OnOpenSettings();
        } else if (cmd == ID_CTX_ABOUT) {
            OnOpenAbout();
        }
    }

    void OnToggleSetting(view::SettingToggle toggle, HWND parentWnd) override {
        using T = view::SettingToggle;
        if (toggle == T::ReplaceFlyout) {
            SetReplaceFlyout(!settings_.replaceFlyout, parentWnd);
        } else if (toggle == T::Autorun) {
            if (!settings_.SetAutorun(!settings_.autorun)) {
                MessageBoxW(parentWnd, L"Không thể cập nhật Khởi động cùng Windows. Hãy kiểm tra quyền Registry.",
                            L"VN Lunar Calendar", MB_OK | MB_ICONWARNING);
            }
        } else if (toggle == T::TrayEnabled) {
            settings_.trayEnabled = !settings_.trayEnabled;
            settings_.Save();
            if (settings_.trayEnabled) trayView_.Update(calendar_, settings_, theme_, fonts_, true);
            else trayView_.Remove();
        } else if (toggle == T::DynamicTrayIcon && settings_.trayEnabled) {
            settings_.dynamicTrayIcon = !settings_.dynamicTrayIcon;
            settings_.Save();
            trayView_.Update(calendar_, settings_, theme_, fonts_, false);
        } else if (toggle == T::RemindersEnabled && settings_.trayEnabled) {
            settings_.remindersEnabled = !settings_.remindersEnabled;
            settings_.Save();
        } else if (toggle == T::RemindLunarDays && settings_.trayEnabled) {
            settings_.remindLunarDays = !settings_.remindLunarDays;
            settings_.Save();
        } else if (toggle == T::ReminderLeadCycle && settings_.trayEnabled && settings_.remindersEnabled) {
            settings_.CycleReminderLeadDays();
            settings_.Save();
        } else if (toggle == T::HotkeyCycle) {
            settings_.hotkeyMode = (settings_.hotkeyMode + 1) % model::kHotkeyCount;
            settings_.Save();
            ApplyHotkey();
        } else if (toggle == T::VnDates) {
            settings_.vnDates = !settings_.vnDates;
            settings_.Save();
            RedrawCalendar();
        } else if (toggle == T::CompactLunar) {
            settings_.compactLunar = !settings_.compactLunar;
            settings_.Save();
            RedrawCalendar();
        } else if (toggle == T::ShowHoangDao) {
            settings_.showHoangDao = !settings_.showHoangDao;
            settings_.Save();
            ResizeCalendarIfVisible();
        }
        settingsView_.Refresh();
    }

    void OnResetSettings(HWND parentWnd) override {
        HWND owner = parentWnd ? parentWnd : (settingsView_.Hwnd() ? settingsView_.Hwnd() : mainHwnd_);
        if (MessageBoxW(owner,
                        L"Khôi phục toàn bộ cấu hình về mặc định?\n(Sự kiện cá nhân trong events.txt sẽ được giữ nguyên.)",
                        L"VN Lunar Calendar",
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            return;
        }
        settings_.ResetDefaults();
        SetReplaceFlyout(settings_.replaceFlyout, owner);
        ApplyHotkey();
        if (settings_.trayEnabled) trayView_.Update(calendar_, settings_, theme_, fonts_, false);
        else trayView_.Remove();
        ResizeCalendarIfVisible();
        RedrawCalendar();
        settingsView_.Refresh();
    }

    void OnOpenUrl(const wchar_t* url) override {
        if (!url || (wcsncmp(url, L"https://", 8) != 0 && wcsncmp(url, L"http://", 7) != 0)) return;
        ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
    }

    void OnOpenCalendar(int targetJdn = 0) override {
        if (targetJdn > 0 && eventsManagerView_.Hwnd() && IsWindowVisible(eventsManagerView_.Hwnd())) {
            ShowWindow(eventsManagerView_.Hwnd(), SW_HIDE);
        }
        ShowCalendar(nullptr, targetJdn);
    }

    void OnOpenSettings() override {
        HideCalendar(false);
        theme_.LoadFromSystem();
        events_.ReloadIfChanged();
        settings_.autorun = model::AppSettings::QueryAutorun();
        settingsView_.Show();
    }

    void OnOpenEventsManager() override {
        HideCalendar(false);
        theme_.LoadFromSystem();
        calendar_.SyncTodayFromSystem();
        events_.ReloadIfChanged();
        eventsManagerView_.Show();
    }

    void OnOpenEventsFile() override {
        events_.EnsureTemplateExists();
        ShellExecuteW(nullptr, L"open", events_.Path(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void OnOpenConverter(const model::DayCell* initial = nullptr) override {
        HideCalendar(false);
        theme_.LoadFromSystem();
        calendar_.SyncTodayFromSystem();
        events_.ReloadIfChanged();
        model::DayCell cell = (initial && initial->jdn > 0)
            ? *initial
            : calendar_.ComputeCell(calendar_.TodayJdn(), 0, 0, events_);
        converterView_.Show(cell);
    }

    void OnOpenAbout() override {
        HideCalendar(false);
        theme_.LoadFromSystem();
        aboutView_.Show();
    }

    void OnOpenAddEventDialog(const model::DayCell* initial = nullptr, int editEventIndex = -1) override {
        theme_.LoadFromSystem();
        calendar_.SyncTodayFromSystem();
        events_.ReloadIfChanged();
        if (editEventIndex >= 0 && editEventIndex < events_.Count()) {
            const model::UserEvent& ev = events_.At(editEventIndex);
            int fallbackYear = ev.isLunar ? calendar_.TodayLunar().year : calendar_.TodayYear();
            addEventView_.ShowEdit(editEventIndex, ev, fallbackYear);
            return;
        }
        model::DayCell cell = (initial && initial->jdn > 0)
            ? *initial
            : calendar_.ComputeCell(calendar_.TodayJdn(), 0, 0, events_);
        addEventView_.ShowAdd(cell);
    }

    bool OnSubmitNewEvent(int day, int month, int year, bool isLunar, bool leap,
                          const wchar_t* name, wchar_t* errOut, int errCap) override {
        wchar_t trimmed[96]{};
        core::CopyWStr(trimmed, 96, name);
        core::TrimWStr(trimmed);
        if (!trimmed[0]) {
            core::CopyWStr(errOut, errCap, L"Vui lòng nhập tên sự kiện.");
            return false;
        }
        events_.ReloadIfChanged();
        if (events_.IsFull()) {
            core::Str msg;
            msg.A(L"Đã đạt giới hạn tối đa ").N(model::kMaxEvents).A(L" sự kiện cá nhân.");
            core::CopyWStr(errOut, errCap, msg.s);
            return false;
        }
        if (!events_.AppendEvent(day, month, year, isLunar, leap, trimmed)) {
            core::CopyWStr(errOut, errCap, L"Không thể ghi vào events.txt.");
            return false;
        }
        calendar_.RebuildCells(events_);
        RedrawCalendar();
        settingsView_.Refresh();
        eventsManagerView_.Refresh();
        eventsManagerView_.ShowStatus(L"Đã thêm sự kiện mới.", false);
        return true;
    }

    bool OnUpdateEvent(int index, int day, int month, int year, bool isLunar, bool leap,
                       const wchar_t* name, wchar_t* errOut, int errCap) override {
        wchar_t trimmed[96]{};
        core::CopyWStr(trimmed, 96, name);
        core::TrimWStr(trimmed);
        if (!trimmed[0]) {
            core::CopyWStr(errOut, errCap, L"Vui lòng nhập tên sự kiện.");
            return false;
        }
        events_.ReloadIfChanged();
        if (index < 0 || index >= events_.Count()) {
            core::CopyWStr(errOut, errCap, L"Sự kiện không còn tồn tại trong danh sách.");
            return false;
        }
        if (!events_.UpdateEvent(index, day, month, year, isLunar, leap, trimmed)) {
            core::CopyWStr(errOut, errCap, L"Không thể cập nhật events.txt.");
            return false;
        }
        calendar_.RebuildCells(events_);
        RedrawCalendar();
        settingsView_.Refresh();
        eventsManagerView_.Refresh();
        eventsManagerView_.ShowStatus(L"Đã cập nhật sự kiện.", false);
        return true;
    }

    void OnDeleteEvent(int index) override {
        events_.ReloadIfChanged();
        if (index < 0 || index >= events_.Count()) return;
        const model::UserEvent& ev = events_.At(index);
        core::Str prompt;
        prompt.A(L"Bạn có chắc muốn xóa sự kiện \"").A(ev.name).A(L"\" không?");
        HWND parent = eventsManagerView_.Hwnd() ? eventsManagerView_.Hwnd() : mainHwnd_;
        if (MessageBoxW(parent, prompt.s, L"Xác nhận xóa sự kiện",
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            return;
        }
        if (!events_.DeleteEvent(index)) {
            eventsManagerView_.ShowStatus(L"Không thể cập nhật events.txt khi xóa.", true);
            return;
        }
        if (addEventView_.IsEditing()) {
            addEventView_.Destroy();
        }
        calendar_.RebuildCells(events_);
        RedrawCalendar();
        settingsView_.Refresh();
        eventsManagerView_.Refresh();
        eventsManagerView_.ShowStatus(L"Đã xóa sự kiện.", false);
    }

    void OnExportEvents(HWND parentWnd) override {
        events_.ReloadIfChanged();
        wchar_t destPath[MAX_PATH]{};
        if (!core::PickSaveTxtFile(parentWnd, L"events_backup.txt", destPath, MAX_PATH)) return;
        if (!events_.ExportToFile(destPath)) {
            eventsManagerView_.ShowStatus(L"Không thể sao lưu sự kiện ra file đã chọn.", true);
            return;
        }
        core::Str msg;
        msg.A(L"Đã sao lưu ").N(events_.Count()).A(L" sự kiện thành công.");
        eventsManagerView_.ShowStatus(msg.s, false);
    }

    void OnImportEvents(HWND parentWnd) override {
        events_.ReloadIfChanged();
        wchar_t srcPath[MAX_PATH]{};
        if (!core::PickOpenTxtFile(parentWnd, srcPath, MAX_PATH)) return;
        int added = events_.ImportFromFile(srcPath);
        if (added < 0) {
            eventsManagerView_.ShowStatus(L"Không thể đọc hoặc nhập file sự kiện đã chọn.", true);
            return;
        }
        calendar_.RebuildCells(events_);
        RedrawCalendar();
        settingsView_.Refresh();
        eventsManagerView_.Refresh();
        core::Str msg;
        if (added == 0) msg.A(L"Không có sự kiện mới (tất cả đã tồn tại hoặc đã đầy).");
        else msg.A(L"Đã nhập thêm ").N(added).A(L" sự kiện mới.");
        eventsManagerView_.ShowStatus(msg.s, false);
    }

    void OnExitApp() override {
        if (mainHwnd_ && IsWindow(mainHwnd_)) DestroyWindow(mainHwnd_);
    }

private:
    bool RegisterClasses() {
        HICON appIcon = LoadIconW(inst_, MAKEINTRESOURCEW(kAppIconResId));
        HCURSOR arrow = LoadCursorW(nullptr, IDC_ARROW);

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW | CS_DBLCLKS;
        wc.lpfnWndProc = StaticMainProc;
        wc.hInstance = inst_;
        wc.hIcon = appIcon;
        wc.hCursor = arrow;
        wc.lpszClassName = kMainClassName;
        bool okMain = RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;

        return okMain &&
               view::SettingsView::RegisterWindowClass(inst_, appIcon, arrow) &&
               view::AddEventDialogView::RegisterWindowClass(inst_, appIcon, arrow) &&
               view::EventsManagerView::RegisterWindowClass(inst_, appIcon, arrow) &&
               view::ConverterDialogView::RegisterWindowClass(inst_, appIcon, arrow) &&
               view::AboutDialogView::RegisterWindowClass(inst_, appIcon, arrow);
    }

    void ApplyHotkey() {
        if (!mainHwnd_) return;
        UnregisterHotKey(mainHwnd_, ID_HOTKEY_TOGGLE);
        const auto& hk = settings_.ActiveHotkey();
        if (hk.vk == 0) {
            settings_.hotkeyRegistered = true;
            return;
        }
        settings_.hotkeyRegistered = RegisterHotKey(mainHwnd_, ID_HOTKEY_TOGGLE, hk.mod, hk.vk) != FALSE;
    }

    bool SetReplaceFlyout(bool enable, HWND parentForMsg) {
        if (enable) {
            if (!taskbarHook_.Install()) {
                MessageBoxW(parentForMsg, L"Không thể kích hoạt chức năng thay lịch Windows.",
                            L"VN Lunar Calendar", MB_OK | MB_ICONWARNING);
                enable = false;
            }
        } else {
            taskbarHook_.Uninstall();
        }
        settings_.replaceFlyout = enable;
        settings_.Save();
        return enable;
    }

    static void FormatCurrentClock(wchar_t* buf, int cap) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        buf[0] = 0;
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, nullptr, buf, cap);
    }

    void ArmMidnightTimer() {
        SYSTEMTIME st;
        GetLocalTime(&st);
        int ms = ((23 - static_cast<int>(st.wHour)) * 60 + (59 - static_cast<int>(st.wMinute))) * 60 * 1000 +
                 (60 - static_cast<int>(st.wSecond)) * 1000 - static_cast<int>(st.wMilliseconds) + 500;
        SetTimer(mainHwnd_, TIMER_MIDNIGHT, static_cast<UINT>(core::MaxI(500, ms)), nullptr);
    }

    void CheckAndNotifyReminders() {
        if (sessionLocked_) return;
        if (!settings_.trayEnabled || (!settings_.remindersEnabled && !settings_.remindLunarDays)) return;
        calendar_.SyncTodayFromSystem();
        if (settings_.LastReminderJdn() == calendar_.TodayJdn()) return;
        events_.ReloadIfChanged();

        core::Str title, body;
        if (!calendar_.BuildDailyReminder(events_, settings_, title, body)) return;
        settings_.SetLastReminderJdn(calendar_.TodayJdn());
        trayView_.ShowBalloon(title.s, body.s);
    }

    void RegisterSessionNotification() {
        if (wtsRegistered_ || !mainHwnd_) return;
        wtsMod_ = LoadLibraryW(L"wtsapi32.dll");
        if (!wtsMod_) return;
        using PfnReg = BOOL(WINAPI*)(HWND, DWORD);
        auto pReg = reinterpret_cast<PfnReg>(GetProcAddress(wtsMod_, "WTSRegisterSessionNotification"));
        pWtsUnreg_ = reinterpret_cast<PfnWtsUnreg>(GetProcAddress(wtsMod_, "WTSUnRegisterSessionNotification"));
        if (pReg && pWtsUnreg_ && pReg(mainHwnd_, NOTIFY_FOR_THIS_SESSION)) {
            wtsRegistered_ = true;
        } else {
            pWtsUnreg_ = nullptr;
            FreeLibrary(wtsMod_);
            wtsMod_ = nullptr;
        }
    }

    void UnregisterSessionNotification() {
        if (wtsRegistered_ && pWtsUnreg_ && mainHwnd_) {
            pWtsUnreg_(mainHwnd_);
            wtsRegistered_ = false;
        }
        pWtsUnreg_ = nullptr;
        if (wtsMod_) {
            FreeLibrary(wtsMod_);
            wtsMod_ = nullptr;
        }
    }

    void RedrawCalendar() {
        if (!calendarView_.IsVisible()) return;
        if (!lastClockText_[0]) FormatCurrentClock(lastClockText_, 64);
        calendarView_.Render(calendar_, settings_, events_, theme_, lastClockText_);
        calendarView_.Invalidate();
    }

    void ResizeCalendarIfVisible() {
        if (!calendarView_.IsVisible()) return;
        int w = 0, h = 0, x = 0, y = 0;
        if (!calendarView_.PrepareSurface(calendarView_.Scale(), settings_, w, h)) return;
        TaskbarHook::PlacePopup(hasLastAnchor_ ? &lastAnchor_ : nullptr, w, h, calendarView_.Scale(), x, y);
        core::ApplyDwmStyle(mainHwnd_, theme_.dark, theme_.border);
        FormatCurrentClock(lastClockText_, 64);
        calendarView_.Render(calendar_, settings_, events_, theme_, lastClockText_);
        SetWindowPos(mainHwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
        calendarView_.Invalidate();
    }

    void ShowCalendar(const RECT* anchor, int initialJdn = 0) {
        if (calendarView_.IsVisible()) {
            if (initialJdn > 0) {
                calendar_.JumpToJdn(initialJdn, events_);
                RedrawCalendar();
            }
            SetWindowPos(mainHwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            SetForegroundWindow(mainHwnd_);
            SetFocus(mainHwnd_);
            shownTick_ = GetTickCount64();
            return;
        }
        if (anchor) {
            lastAnchor_ = *anchor;
            hasLastAnchor_ = true;
        } else {
            hasLastAnchor_ = false;
        }
        theme_.LoadFromSystem();
        calendar_.LoadLocaleFirstDay();
        events_.ReloadIfChanged();
        calendar_.SyncTodayFromSystem();
        if (initialJdn > 0) calendar_.JumpToJdn(initialJdn, events_);
        else calendar_.GoToToday(events_);
        calendarView_.ResetTransientState();

        RECT probe{};
        if (anchor) {
            probe = *anchor;
        } else {
            HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
            if (!tray || !GetWindowRect(tray, &probe)) {
                POINT pt; GetCursorPos(&pt);
                probe = {pt.x, pt.y, pt.x, pt.y};
            }
        }
        double scale = core::DpiOfRect(&probe) / 96.0;
        int w = 0, h = 0, x = 0, y = 0;
        if (!calendarView_.PrepareSurface(scale, settings_, w, h)) return;
        TaskbarHook::PlacePopup(anchor, w, h, scale, x, y);

        core::ApplyDwmStyle(mainHwnd_, theme_.dark, theme_.border);
        FormatCurrentClock(lastClockText_, 64);
        calendarView_.Render(calendar_, settings_, events_, theme_, lastClockText_);

        fadeAlpha_ = 135;
        SetLayeredWindowAttributes(mainHwnd_, 0, fadeAlpha_, LWA_ALPHA);
        SetWindowPos(mainHwnd_, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW);

        HWND fg = GetForegroundWindow();
        DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        DWORD me = GetCurrentThreadId();
        bool attached = false;
        if (fg && !IsHungAppWindow(fg) && fgThread && fgThread != me) {
            attached = AttachThreadInput(me, fgThread, TRUE) != FALSE;
        }
        SetForegroundWindow(mainHwnd_);
        SetFocus(mainHwnd_);
        if (attached) AttachThreadInput(me, fgThread, FALSE);

        shownTick_ = GetTickCount64();
        SetTimer(mainHwnd_, TIMER_CLOCK, 1000, nullptr);
        SetTimer(mainHwnd_, TIMER_FADE, 15, nullptr);
    }

    void HideCalendar(bool byFocusLoss) {
        if (!calendarView_.IsVisible()) return;
        KillTimer(mainHwnd_, TIMER_CLOCK);
        KillTimer(mainHwnd_, TIMER_TOAST);
        KillTimer(mainHwnd_, TIMER_FADE);
        fadeAlpha_ = 255;
        ShowWindow(mainHwnd_, SW_HIDE);
        calendarView_.ReleaseResources();
        calendarView_.ResetTransientState();
        if (byFocusLoss) focusLossTick_ = GetTickCount64();
    }

    void ToggleCalendar(const RECT* anchor) {
        if (calendarView_.IsVisible()) HideCalendar(false);
        else if (GetTickCount64() - focusLossTick_ > 320) ShowCalendar(anchor, 0);
    }

    void ShowTrayMenu() {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, ID_MENU_OPEN, L"Mở lịch");
        AppendMenuW(menu, MF_STRING, ID_MENU_CONVERTER, L"Đổi ngày Âm \u2194 Dương...");
        AppendMenuW(menu, MF_STRING, ID_MENU_EVENTS, L"Quản lý sự kiện cá nhân...");
        AppendMenuW(menu, MF_STRING, ID_MENU_SETTINGS, L"Cấu hình...");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (settings_.replaceFlyout ? MF_CHECKED : 0), ID_MENU_REPLACE,
                    L"Thay lịch Windows khi bấm đồng hồ");
        AppendMenuW(menu, MF_STRING | (model::AppSettings::QueryAutorun() ? MF_CHECKED : 0), ID_MENU_AUTORUN,
                    L"Chạy cùng Windows");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, ID_MENU_ABOUT, L"Giới thiệu");
        AppendMenuW(menu, MF_STRING, ID_MENU_EXIT, L"Thoát");

        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(mainHwnd_);
        inContextMenu_ = true;
        UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, mainHwnd_, nullptr);
        inContextMenu_ = false;
        PostMessageW(mainHwnd_, WM_NULL, 0, 0);
        DestroyMenu(menu);

        if (cmd == ID_MENU_OPEN) ShowCalendar(nullptr, 0);
        else if (cmd == ID_MENU_CONVERTER) OnOpenConverter(nullptr);
        else if (cmd == ID_MENU_SETTINGS) PostMessageW(mainHwnd_, WM_APP_SHOW_SETTINGS, 0, 0);
        else if (cmd == ID_MENU_EVENTS) OnOpenEventsManager();
        else if (cmd == ID_MENU_REPLACE) OnToggleSetting(view::SettingToggle::ReplaceFlyout, mainHwnd_);
        else if (cmd == ID_MENU_AUTORUN) OnToggleSetting(view::SettingToggle::Autorun, mainHwnd_);
        else if (cmd == ID_MENU_ABOUT) OnOpenAbout();
        else if (cmd == ID_MENU_EXIT) OnExitApp();
    }

    void OnSystemThemeOrLocaleChanged(bool forceLocaleRefresh) {
        bool oldDark = theme_.dark;
        COLORREF oldAccent = theme_.accent;
        int oldFirstDay = calendar_.FirstDaySun0();

        theme_.LoadFromSystem();
        calendar_.LoadLocaleFirstDay();

        bool themeChanged = (theme_.dark != oldDark || theme_.accent != oldAccent);
        bool localeChanged = (calendar_.FirstDaySun0() != oldFirstDay) || forceLocaleRefresh;

        if (themeChanged) {
            trayView_.Update(calendar_, settings_, theme_, fonts_, false);
            settingsView_.Refresh();
            addEventView_.RefreshTheme();
            eventsManagerView_.RefreshTheme();
            converterView_.RefreshTheme();
            aboutView_.RefreshTheme();
        } else if (localeChanged) {
            converterView_.RefreshTheme();
        }
        if (calendarView_.IsVisible() && (themeChanged || localeChanged)) {
            if (themeChanged) core::ApplyDwmStyle(mainHwnd_, theme_.dark, theme_.border);
            calendar_.RebuildCells(events_);
            FormatCurrentClock(lastClockText_, 64);
            RedrawCalendar();
        }
    }

    void Shutdown() {
        UnregisterSessionNotification();
        UnregisterHotKey(mainHwnd_, ID_HOTKEY_TOGGLE);
        taskbarHook_.Uninstall();
        trayView_.Destroy();
        gfx::Api().Shutdown();
    }

    LRESULT HandleMainMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_APP_SHOW_SETTINGS:
                OnOpenSettings();
                return 0;
            case WM_APP_CLOCK_CLICK:
                ToggleCalendar(&pendingClock_);
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(hwnd, &ps);
                calendarView_.PaintTo(dc);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_MOUSEMOVE:
                if (calendarView_.HandleMouseMove(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), calendar_, settings_)) {
                    RedrawCalendar();
                }
                return 0;
            case WM_MOUSELEAVE:
                if (calendarView_.HandleMouseLeave()) RedrawCalendar();
                return 0;
            case WM_SETCURSOR:
                if (LOWORD(lp) == HTCLIENT && calendarView_.HoverHit() != view::CalendarView::HIT_NONE) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
                break;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
                calendarView_.HandleLeftClick(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), calendar_, settings_, events_);
                return 0;
            case WM_RBUTTONUP:
                calendarView_.HandleRightClick(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), calendar_, settings_, events_);
                return 0;
            case WM_MOUSEWHEEL:
                OnCalendarNavigate(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1);
                return 0;
            case WM_KEYDOWN:
                calendarView_.HandleKeyDown(wp, calendar_.Mode());
                return 0;
            case WM_ACTIVATE:
                if (LOWORD(wp) == WA_INACTIVE && !inContextMenu_) {
                    HWND next = reinterpret_cast<HWND>(lp);
                    if (next != addEventView_.Hwnd() && next != eventsManagerView_.Hwnd() &&
                        next != converterView_.Hwnd() && next != aboutView_.Hwnd()) {
                        HideCalendar(true);
                    }
                }
                return 0;
            case WM_DPICHANGED: {
                UINT dpi = HIWORD(wp);
                double newScale = (dpi ? dpi : 96) / 96.0;
                if (calendarView_.IsVisible()) {
                    int w = 0, h = 0, x = 0, y = 0;
                    if (calendarView_.PrepareSurface(newScale, settings_, w, h)) {
                        const RECT* sug = reinterpret_cast<const RECT*>(lp);
                        if (hasLastAnchor_) {
                            TaskbarHook::PlacePopup(&lastAnchor_, w, h, newScale, x, y);
                        } else if (sug) {
                            x = sug->left;
                            y = sug->top;
                        } else {
                            TaskbarHook::PlacePopup(nullptr, w, h, newScale, x, y);
                        }
                        core::ApplyDwmStyle(hwnd, theme_.dark, theme_.border);
                        FormatCurrentClock(lastClockText_, 64);
                        calendarView_.Render(calendar_, settings_, events_, theme_, lastClockText_);
                        SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
                        calendarView_.Invalidate();
                    }
                }
                return 0;
            }
            case WM_WTSSESSION_CHANGE:
                if (wp == WTS_SESSION_LOCK) {
                    sessionLocked_ = true;
                } else if (wp == WTS_SESSION_UNLOCK) {
                    sessionLocked_ = false;
                    KillTimer(hwnd, TIMER_MIDNIGHT);
                    bool dateChanged = calendar_.SyncTodayFromSystem();
                    if (dateChanged) {
                        calendar_.RebuildCells(events_);
                        trayView_.Update(calendar_, settings_, theme_, fonts_, false);
                        eventsManagerView_.Refresh();
                        RedrawCalendar();
                    }
                    CheckAndNotifyReminders();
                    ArmMidnightTimer();
                }
                return 0;
            case WM_SETTINGCHANGE: {
                const wchar_t* section = reinterpret_cast<const wchar_t*>(lp);
                bool isTheme = !section || _wcsicmp(section, L"ImmersiveColorSet") == 0;
                bool isIntl = !section || _wcsicmp(section, L"intl") == 0;
                if (isTheme || isIntl) {
                    OnSystemThemeOrLocaleChanged(isIntl);
                }
                return 0;
            }
            case WM_DWMCOLORIZATIONCOLORCHANGED:
                OnSystemThemeOrLocaleChanged(false);
                return 0;
            case WM_TIMER:
                if (wp == TIMER_CLOCK) {
                    bool dateChanged = calendar_.SyncTodayFromSystem();
                    wchar_t curClock[64]{};
                    FormatCurrentClock(curClock, 64);
                    if (dateChanged) {
                        calendar_.RebuildCells(events_);
                        eventsManagerView_.Refresh();
                    }
                    if (dateChanged || wcscmp(curClock, lastClockText_) != 0) {
                        core::CopyWStr(lastClockText_, 64, curClock);
                        RedrawCalendar();
                    }
                } else if (wp == TIMER_FADE) {
                    if (fadeAlpha_ >= 235) {
                        fadeAlpha_ = 255;
                        SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
                        KillTimer(hwnd, TIMER_FADE);
                    } else {
                        fadeAlpha_ = static_cast<BYTE>(fadeAlpha_ + 24);
                        SetLayeredWindowAttributes(hwnd, 0, fadeAlpha_, LWA_ALPHA);
                    }
                } else if (wp == TIMER_MIDNIGHT) {
                    KillTimer(hwnd, TIMER_MIDNIGHT);
                    calendar_.SyncTodayFromSystem();
                    trayView_.Update(calendar_, settings_, theme_, fonts_, false);
                    eventsManagerView_.Refresh();
                    CheckAndNotifyReminders();
                    ArmMidnightTimer();
                } else if (wp == TIMER_STARTUP_REMINDER) {
                    KillTimer(hwnd, TIMER_STARTUP_REMINDER);
                    CheckAndNotifyReminders();
                } else if (wp == TIMER_TOAST) {
                    KillTimer(hwnd, TIMER_TOAST);
                    calendarView_.SetCopiedToast(false);
                    RedrawCalendar();
                }
                return 0;
            case WM_TIMECHANGE:
                KillTimer(hwnd, TIMER_MIDNIGHT);
                calendar_.SyncTodayFromSystem();
                trayView_.Update(calendar_, settings_, theme_, fonts_, false);
                eventsManagerView_.Refresh();
                ArmMidnightTimer();
                return 0;
            case WM_POWERBROADCAST:
                if (wp == PBT_APMRESUMEAUTOMATIC) {
                    KillTimer(hwnd, TIMER_MIDNIGHT);
                    calendar_.SyncTodayFromSystem();
                    trayView_.Update(calendar_, settings_, theme_, fonts_, false);
                    eventsManagerView_.Refresh();
                    CheckAndNotifyReminders();
                    ArmMidnightTimer();
                }
                return TRUE;
            case WM_HOTKEY:
                ToggleCalendar(nullptr);
                return 0;
            case WM_APP_TRAY:
                if (LOWORD(lp) == WM_LBUTTONUP) ToggleCalendar(nullptr);
                else if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) ShowTrayMenu();
                return 0;
            case WM_DESTROY:
                UnregisterSessionNotification();
                settingsView_.Destroy();
                addEventView_.Destroy();
                eventsManagerView_.Destroy();
                converterView_.Destroy();
                aboutView_.Destroy();
                trayView_.Destroy();
                calendarView_.ReleaseResources();
                PostQuitMessage(0);
                return 0;
            default:
                if (taskbarCreatedMsg_ && msg == taskbarCreatedMsg_) {
                    trayView_.Update(calendar_, settings_, theme_, fonts_, true);
                    return 0;
                }
                break;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK StaticMainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        }
        auto* self = reinterpret_cast<AppController*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return self ? self->HandleMainMsg(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    }

    HINSTANCE inst_ = nullptr;
    HWND mainHwnd_ = nullptr;
    UINT taskbarCreatedMsg_ = 0;

    core::FontPrefs fonts_{};

    model::AppSettings settings_{};
    model::EventStore events_{};
    model::CalendarModel calendar_{};

    view::Theme theme_{};
    view::TrayIconView trayView_{};
    view::CalendarView calendarView_{};
    view::SettingsView settingsView_{};
    view::AddEventDialogView addEventView_{};
    view::EventsManagerView eventsManagerView_{};
    view::ConverterDialogView converterView_{};
    view::AboutDialogView aboutView_{};

    TaskbarHook taskbarHook_{};

    using PfnWtsUnreg = BOOL(WINAPI*)(HWND);
    HMODULE wtsMod_ = nullptr;
    PfnWtsUnreg pWtsUnreg_ = nullptr;
    bool wtsRegistered_ = false;
    bool sessionLocked_ = false;

    ULONGLONG shownTick_ = 0;
    ULONGLONG focusLossTick_ = 0;
    RECT pendingClock_{};
    RECT lastAnchor_{};
    bool hasLastAnchor_ = false;
    bool inContextMenu_ = false;
    BYTE fadeAlpha_ = 255;
    wchar_t lastClockText_[64]{};
};

}
