#include <competitive16/server_browser_tab.h>

#ifdef _WIN32
#include <vgui_controls/PropertySheet.h>

#include "CompetitivePage.h"
#include "strings.h"
#endif

namespace competitive16
{
    void AddServerBrowserTab(vgui2::PropertySheet* tabs, vgui2::Panel* parent)
    {
#ifdef _WIN32
        RegisterStrings();

        tabs->AddPage(new CompetitivePage(parent), "#Competitive16_Tab");
#endif
    }
} // namespace competitive16
