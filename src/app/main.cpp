#include "app/Application.hpp"
#include <Windows.h>
#include <DbgHelp.h>
#include <cstring>

namespace {
LONG WINAPI CrashMinidumpFilter(EXCEPTION_POINTERS* ex) {
    HANDLE hFile = CreateFileW(L"MAHDI_BOARD_DIAG_crash.dmp", GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{};
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = ex;
        mei.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile,
                          MiniDumpWithDataSegs, &mei, nullptr, nullptr);
        CloseHandle(hFile);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pCmdLine, int nCmdShow) {
    SetProcessDPIAware();
    SetUnhandledExceptionFilter(CrashMinidumpFilter);

    const bool smoke_test = (pCmdLine && wcsstr(pCmdLine, L"--smoke-test") != nullptr);

    HANDLE single_mutex = nullptr;
    if (!smoke_test) {
        single_mutex = CreateMutexW(nullptr, TRUE, L"Global\\MAHDI_BOARD_DIAG_SINGLE_INSTANCE");
        if (single_mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            MessageBoxW(nullptr, L"MAHDI BOARD DIAG is already running.", L"MAHDI BOARD DIAG",
                        MB_OK | MB_ICONINFORMATION);
            CloseHandle(single_mutex);
            return 0;
        }
    }

    mahdi::app::Application app;
    const int rc = app.Run(hInstance, nCmdShow, smoke_test);

    if (single_mutex) {
        ReleaseMutex(single_mutex);
        CloseHandle(single_mutex);
    }
    return rc;
}
