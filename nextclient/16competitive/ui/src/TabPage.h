#pragma once

#include <vgui_controls/PropertyPage.h>

#include <ServerBrowser/IGameList.h>

namespace competitive16
{
    // A server browser tab without a server list. The browser treats every tab as a server list,
    // so the page answers that interface with an empty one.
    class TabPage : public vgui2::PropertyPage, public IGameList
    {
        DECLARE_CLASS_SIMPLE(TabPage, vgui2::PropertyPage);

    public:
        TabPage(vgui2::Panel* parent, const char* name);

        bool SupportsItem(InterfaceItem item) override;
        void StartRefresh() override;
        void GetNewServerList() override;
        void StopRefresh(CancelQueryReason reason) override;
        bool IsRefreshing() override;
        serveritem_t& GetServer(int serverID) override;
        void ApplyFilters() override;
        int GetInvalidServerListID() override;
    };
} // namespace competitive16
