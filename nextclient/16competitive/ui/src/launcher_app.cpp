#include "launcher_app.h"

#include <windows.h>

#include <cwchar>
#include <tlhelp32.h>

namespace competitive16
{
    namespace
    {
        constexpr wchar_t kLauncherProgram[] = L"16competitive-client.exe";
    } // namespace

    bool IsLauncherAppRunning()
    {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);

        if (snapshot == INVALID_HANDLE_VALUE)
        {
            return false;
        }

        PROCESSENTRY32W process{};
        bool found = false;

        process.dwSize = sizeof(process);

        for (BOOL more = Process32FirstW(snapshot, &process); more && !found; more = Process32NextW(snapshot, &process))
        {
            found = _wcsicmp(process.szExeFile, kLauncherProgram) == 0;
        }

        CloseHandle(snapshot);

        return found;
    }
} // namespace competitive16
