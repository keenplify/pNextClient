#pragma once

#include <chrono>

#include <vgui_controls/PropertyPage.h>

#include <ServerBrowser/IGameList.h>
#include <competitive16/BackendConnection.h>
#include <competitive16/QueueSession.h>

namespace vgui2
{
    class Button;
    class Label;
    class TextEntry;
} // namespace vgui2

namespace competitive16
{
    // The server browser's 1.6 Competitive tab. The browser treats every tab as a server list, so
    // the page answers that interface with an empty one.
    class CompetitivePage : public vgui2::PropertyPage, public IGameList
    {
        DECLARE_CLASS_SIMPLE(CompetitivePage, vgui2::PropertyPage);

        using Clock = std::chrono::steady_clock;

        BackendConnection connection_;
        QueueSession session_;

        // A session token is saved; the socket is kept open while this holds.
        bool has_session_{};
        bool signing_in_{};
        bool socket_open_{};
        bool socket_opening_{};
        Clock::time_point next_ping_{};
        Clock::time_point next_reconnect_{};
        QueuePhase shown_phase_ = QueuePhase::Offline;

        vgui2::Label* title_{};
        vgui2::Label* status_{};
        vgui2::Label* username_label_{};
        vgui2::TextEntry* username_{};
        vgui2::Label* password_label_{};
        vgui2::TextEntry* password_{};
        vgui2::Button* sign_in_{};
        vgui2::Label* account_{};
        vgui2::Button* sign_out_{};

    public:
        explicit CompetitivePage(vgui2::Panel* parent);

        void PerformLayout() override;
        void OnCommand(const char* command) override;
        void OnTick() override;

        bool SupportsItem(InterfaceItem item) override;
        void StartRefresh() override;
        void GetNewServerList() override;
        void StopRefresh(CancelQueryReason reason) override;
        bool IsRefreshing() override;
        serveritem_t& GetServer(int serverID) override;
        void ApplyFilters() override;
        int GetInvalidServerListID() override;

    private:
        void SignIn();
        void SignOut();
        void StartSession(const std::string& token);
        void EndSession(const char* status_token);
        void OpenSocket();
        void HandleSignInResult(const HttpResult& result);
        void HandleSocketEvents();
        void UpdateView();
        void SetStatus(const char* token);
    };
} // namespace competitive16
