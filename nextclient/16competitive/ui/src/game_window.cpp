#include "game_window.h"

#include <windows.h>

namespace competitive16
{
    namespace
    {
        constexpr UINT kFlashCount = 5;

        // Stops at the first visible top-level window of this process that no other window owns.
        BOOL CALLBACK FindGameWindow(HWND window, LPARAM result)
        {
            DWORD process = 0;

            GetWindowThreadProcessId(window, &process);

            if (process != GetCurrentProcessId() || !IsWindowVisible(window) || GetWindow(window, GW_OWNER) != nullptr)
            {
                return TRUE;
            }

            *(HWND*)result = window;

            return FALSE;
        }
    } // namespace

    void BringGameWindowToFront()
    {
        HWND window = nullptr;

        EnumWindows(FindGameWindow, (LPARAM)&window);

        if (window == nullptr || GetForegroundWindow() == window)
        {
            return;
        }

        if (IsIconic(window))
        {
            ShowWindow(window, SW_RESTORE);
        }

        // Windows lets a thread take the foreground only while it shares input with the thread
        // that has it.
        DWORD foreground_thread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        DWORD this_thread = GetCurrentThreadId();
        bool attached = foreground_thread != 0 && foreground_thread != this_thread &&
                        AttachThreadInput(foreground_thread, this_thread, TRUE);

        BringWindowToTop(window);
        SetForegroundWindow(window);

        if (attached)
        {
            AttachThreadInput(foreground_thread, this_thread, FALSE);
        }

        if (GetForegroundWindow() != window)
        {
            FLASHWINFO flash{sizeof(flash), window, FLASHW_ALL | FLASHW_TIMERNOFG, kFlashCount, 0};

            FlashWindowEx(&flash);
        }
    }
} // namespace competitive16
