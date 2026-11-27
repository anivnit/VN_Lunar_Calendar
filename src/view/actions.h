#pragma once
#include <windows.h>
#include "../model/calendar_model.h"

namespace view {

enum class SettingToggle {
    ReplaceFlyout,
    Autorun,
    TrayEnabled,
    DynamicTrayIcon,
    RemindersEnabled,
    RemindLunarDays,
    ReminderLeadCycle,
    HotkeyCycle,
    VnDates,
    CompactLunar,
    ShowHoangDao,
};

struct IAppActions {
    virtual ~IAppActions() = default;

    virtual void OnCalendarNavigate(int delta) = 0;
    virtual void OnCalendarGoToday() = 0;
    virtual void OnCalendarCycleViewMode() = 0;
    virtual void OnCalendarPickMonth(int month1To12) = 0;
    virtual void OnCalendarPickYear(int year) = 0;
    virtual void OnCalendarBackOrHide() = 0;
    virtual void OnCalendarSelectCell(int idx) = 0;
    virtual void OnCalendarMoveSelection(int deltaDays) = 0;
    virtual void OnCalendarActivateSelected() = 0;
    virtual void OnCalendarCopyActive() = 0;
    virtual void OnCalendarOpenDateTimeSettings() = 0;
    virtual void OnCalendarContextMenu(const model::DayCell& activeCell) = 0;

    virtual void OnToggleSetting(SettingToggle toggle, HWND parentWnd) = 0;
    virtual void OnResetSettings(HWND parentWnd) = 0;
    virtual void OnOpenUrl(const wchar_t* url) = 0;
    virtual void OnOpenCalendar(int targetJdn = 0) = 0;
    virtual void OnOpenSettings() = 0;
    virtual void OnOpenEventsManager() = 0;
    virtual void OnOpenEventsFile() = 0;
    virtual void OnOpenConverter(const model::DayCell* initial = nullptr) = 0;
    virtual void OnOpenAbout() = 0;
    virtual void OnOpenAddEventDialog(const model::DayCell* initial = nullptr, int editEventIndex = -1) = 0;
    virtual bool OnSubmitNewEvent(int day, int month, int year, bool isLunar, bool leap,
                                  const wchar_t* name, wchar_t* errOut, int errCap) = 0;
    virtual bool OnUpdateEvent(int index, int day, int month, int year, bool isLunar, bool leap,
                               const wchar_t* name, wchar_t* errOut, int errCap) = 0;
    virtual void OnDeleteEvent(int index) = 0;
    virtual void OnExportEvents(HWND parentWnd) = 0;
    virtual void OnImportEvents(HWND parentWnd) = 0;
    virtual void OnExitApp() = 0;
};

}
