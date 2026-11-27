#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include "controller/app_controller.h"

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
    bool autoStart = cmdLine && wcsstr(cmdLine, L"--auto") != nullptr;
    HANDLE mutex = CreateMutexW(nullptr, TRUE, controller::AppController::kMutexName);
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(controller::AppController::kMainClassName, nullptr);
        if (existing && !autoStart) {
            PostMessageW(existing, controller::AppController::WM_APP_SHOW_SETTINGS, 0, 0);
        }
        CloseHandle(mutex);
        return 0;
    }

    controller::AppController app;
    int code = 1;
    if (app.Init(inst, autoStart)) {
        code = app.RunMessageLoop();
    }

    CloseHandle(mutex);
    return code;
}
