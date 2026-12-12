#pragma once

#include <chrono>
#include <string>
#include <vector>

#include <vgui_controls/PropertyPage.h>

#include <ServerBrowser/IGameList.h>
#include <competitive16/BackendConnection.h>
#include <competitive16/QueueSession.h>
#include <competitive16/catalog.h>

namespace vgui2
{
    class Button;
    class CheckButton;
    class ComboBox;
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

        // The connection carries one request at a time.
        enum class Request
        {
            None,
            SignIn,
            Catalog,
            Regions,
            MatchServer,
        };

        BackendConnection connection_;
        QueueSession session_;

        // The saved session token; the socket is kept open while there is one.
        std::string token_;
        Request request_ = Request::None;
        bool socket_open_{};
        bool socket_opening_{};
        Clock::time_point next_ping_{};
        Clock::time_point next_reconnect_{};

        std::vector<QueueMode> modes_;
        bool catalog_loaded_{};
        Clock::time_point next_catalog_{};
        size_t mode_index_{};

        // The picker's rows after "Automatic", in its order.
        std::vector<std::string> regions_;
        bool regions_loaded_{};
        Clock::time_point next_regions_{};

        // The match whose server is to be joined once the connection is free.
        std::string join_match_id_;

        // A message that stays on the status line until the queue's phase changes.
        std::wstring notice_;
        std::wstring shown_status_;
        QueuePhase shown_phase_ = QueuePhase::Offline;
        int shown_selected_ = -1;

        vgui2::Label* title_{};
        vgui2::Label* status_{};
        vgui2::Label* username_label_{};
        vgui2::TextEntry* username_{};
        vgui2::Label* password_label_{};
        vgui2::TextEntry* password_{};
        vgui2::Button* sign_in_{};
        vgui2::Label* account_{};
        vgui2::Button* sign_out_{};
        vgui2::Label* pool_label_{};
        vgui2::Label* selected_label_{};
        vgui2::Label* region_label_{};
        vgui2::ComboBox* region_{};
        vgui2::Button* find_{};
        vgui2::Button* accept_{};
        vgui2::Button* decline_{};
        std::vector<vgui2::Button*> mode_buttons_;
        std::vector<vgui2::CheckButton*> map_checks_;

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
        MESSAGE_FUNC(OnTextNewLine, "TextNewLine");

        void SignIn();
        void StartSession(const std::string& token);
        void EndSession(const char* notice_token);
        void OpenSocket();
        void HandleHttpResult(const HttpResult& result);
        void HandleSignInResult(const HttpResult& result);
        void HandleCatalogResult(const HttpResult& result);
        void HandleRegionsResult(const HttpResult& result);
        void HandleMatchServerResult(const HttpResult& result);
        void HandleSocketEvents();
        void SendPendingRequests(Clock::time_point now);
        void SelectMode(size_t index);
        void RebuildModeButtons();
        void RebuildMapChecks();
        void RebuildRegions();
        void ToggleQueue();
        int CountSelectedMaps() const;
        void UpdateView();
        void UpdateStatus();
        void SetNotice(const char* token);
    };
} // namespace competitive16
