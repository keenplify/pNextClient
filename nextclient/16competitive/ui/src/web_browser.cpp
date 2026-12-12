#include "web_browser.h"

#include <windows.h>

#include <shellapi.h>

namespace competitive16
{
    void OpenInBrowser(const std::string& url)
    {
        // The shell runs whatever it is handed, so only a web address reaches it.
        if (!url.starts_with("https://"))
        {
            return;
        }

        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
} // namespace competitive16
