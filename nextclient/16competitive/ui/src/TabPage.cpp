#include "TabPage.h"

namespace competitive16
{
    TabPage::TabPage(vgui2::Panel* parent, const char* name) :
        PropertyPage(parent, name)
    {
    }

    bool TabPage::SupportsItem(InterfaceItem)
    {
        return false;
    }

    void TabPage::StartRefresh()
    {
    }

    void TabPage::GetNewServerList()
    {
    }

    void TabPage::StopRefresh(CancelQueryReason)
    {
    }

    bool TabPage::IsRefreshing()
    {
        return false;
    }

    serveritem_t& TabPage::GetServer(int)
    {
        static serveritem_t no_server;

        return no_server;
    }

    void TabPage::ApplyFilters()
    {
    }

    int TabPage::GetInvalidServerListID()
    {
        return -1;
    }
} // namespace competitive16
