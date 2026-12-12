#pragma once

#include <chrono>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include <competitive16/BackendConnection.h>
#include <competitive16/QueueSession.h>
#include <competitive16/catalog.h>
#include <competitive16/social.h>

namespace competitive16
{
    // The account, the queue and the lists the tabs show. One instance serves every tab; the
    // profile tab owns it and calls Tick. Main thread only.
    class CompetitiveClient
    {
    public:
        enum class Account
        {
            SignedOut,
            SigningIn,
            Connecting,
            Online,
        };

        // Where a sign-in with Steam or Discord stands.
        enum class SocialStep
        {
            None,
            Starting,

            // The player is signing in in the browser.
            Browser,
            NeedEmail,
            NeedPassword,
        };

    private:
        using Clock = std::chrono::steady_clock;

        // The connection carries one request at a time.
        enum class Request
        {
            None,
            SignIn,
            SignOut,
            SocialStart,
            SocialPoll,
            SocialEmail,
            SocialPassword,
            Profile,
            Catalog,
            Regions,
            MatchServer,
            Image,
            Friends,
            Party,
            Invitations,
            Search,
            RailAction,
        };

        // A friends or party request the player asked for, sent when the connection is free.
        struct RailAction
        {
            const char* method{};
            std::string path;
            std::string body;

            // The rail's line once the backend has taken it; null for none.
            const char* done_token{};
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

        SocialStep social_step_ = SocialStep::None;
        std::string poll_token_;
        Clock::time_point next_poll_{};

        Profile profile_;
        bool profile_loaded_{};
        Clock::time_point next_profile_{};

        std::vector<QueueMode> modes_;
        bool catalog_loaded_{};
        int catalog_revision_{};
        Clock::time_point next_catalog_{};

        // The region picker's rows after "Automatic", in its order.
        std::vector<std::string> regions_;
        bool regions_loaded_{};
        int regions_revision_{};
        Clock::time_point next_regions_{};
        size_t region_row_{};

        FriendList friends_;
        Clock::time_point next_friends_{};

        Party party_;
        bool party_loaded_{};
        Clock::time_point next_party_{};

        std::vector<PartyInvitation> invitations_;
        bool invitations_loaded_{};
        Clock::time_point next_invitations_{};

        // The name searched for and its results; the results show while the name is not empty.
        std::string search_;
        bool search_loaded_{};
        std::vector<FoundPlayer> found_players_;

        std::deque<RailAction> actions_;
        const char* action_done_token_{};

        // Changes whenever anything the rail shows does.
        int rail_revision_{};
        std::wstring rail_notice_;

        // Map pictures by path; an empty picture marks one that could not be loaded.
        std::map<std::string, Image> images_;

        // The carried pictures by map id, decoded on first use.
        std::map<std::string, Image> local_images_;
        std::string image_path_;

        // The mode searched for, or -1.
        int queued_mode_ = -1;

        // The match whose server is to be joined once the connection is free.
        std::string join_match_id_;

        // A message that stays on the status line until the queue's phase changes.
        // When the open ready check runs out, and the deadline that time was taken from.
        // Whether the desktop app is running, looked up now and then.
        bool launcher_running_{};
        Clock::time_point next_launcher_check_{};

        Clock::time_point ready_until_{};
        Clock::time_point decline_from_{};
        std::string ready_deadline_;

        std::wstring notice_;
        std::wstring status_;
        QueuePhase last_phase_ = QueuePhase::Offline;

    public:
        CompetitiveClient();

        void Tick();

        // False, with the reason on the status line, for an entry the backend would refuse.
        bool SignIn(const std::string& username, const std::string& password);
        bool Register(const std::string& username, const std::string& email, const std::string& password);
        void SignOut();

        // Signs in with "steam" or "discord": the player's browser opens and this client waits.
        bool SignInWith(const char* provider);
        bool SubmitSocialEmail(const std::string& email);
        bool SubmitSocialPassword(const std::string& password);
        void CancelSocial();
        SocialStep social_step() const;

        bool FindGame(size_t mode_index, std::vector<std::string> map_ids);
        void CancelSearch();
        void RespondReady(bool accepted);

        Account account() const;
        QueuePhase phase() const;
        bool has_accepted() const;

        // True while the desktop app is open: it answers a found match and joins the server, so this
        // client offers neither.
        bool launcher_handles_match() const;

        // The match found and its ready check; meaningful during QueuePhase::ReadyCheck.
        const MatchFound& match() const;
        const ReadyCheck& ready() const;

        // Seconds left to accept, or -1 when the backend did not say.
        int ready_seconds_left() const;

        // False while the backend would still refuse a decline of the open ready check.
        bool can_decline() const;

        // The map as the catalog lists it, or one with only the id.
        QueueMap FindMap(const std::string& map_id) const;
        int queued_mode() const;

        // The signed-in account's name, known as soon as the socket has authenticated.
        const std::string& username() const;

        // The username is empty until the profile has arrived.
        const Profile& profile() const;

        // The revision changes whenever the list does.
        const std::vector<QueueMode>& modes() const;
        int catalog_revision() const;
        const std::vector<std::string>& regions() const;
        int regions_revision() const;

        // 0 is "Automatic".
        size_t region_row() const;
        void set_region_row(size_t row);

        // The friends, the party and what is waiting for an answer. The revision changes whenever
        // any of them or the rail's line does.
        const std::string& player_id() const;
        const FriendList& friends() const;
        const Party& party() const;
        const std::vector<PartyInvitation>& invitations() const;
        int rail_revision() const;
        const std::wstring& rail_notice() const;

        // The players found by name, shown instead of the friends while a search is open.
        bool is_searching() const;
        const std::vector<FoundPlayer>& found_players() const;
        void SearchPlayers(const std::string& name);
        void ClearSearch();

        void InviteToParty(const std::string& username);
        void AnswerPartyInvitation(const std::string& invitation_id, bool accept);
        void LeaveParty();
        void RequestFriend(const std::string& player_id);
        void AnswerFriendRequest(const std::string& request_id, bool accept);
        void RemoveFriend(const std::string& player_id);

        // The text of the status line.
        const std::wstring& status() const;
        void SetNotice(const char* token);

        // The map's picture: the backend's, or the one this module carries for a stock map. Null
        // until it has arrived, and for a map without one.
        const Image* FindImage(const QueueMap& map);

    private:
        void StartSession(const std::string& token);
        void EndSession(const char* notice_token);
        void OpenSocket();
        void HandleHttpResult(HttpResult& result);
        void HandleSignInResult(const HttpResult& result);
        void HandleSocialResult(Request request, const HttpResult& result);
        void PollSocial(Clock::time_point now);
        void HandleMatchServerResult(const HttpResult& result);
        void HandleRailResult(Request request, bool ok, const HttpResult& result);
        void QueueAction(const char* method, std::string path, std::string body, const char* done_token);
        void RefreshRail();
        void SetRailNotice(const char* token);
        bool SendRailRequest(Clock::time_point now);
        void HandleSocketEvents();
        void SendPendingRequests(Clock::time_point now);
        std::string NextImagePath() const;
        void UpdateStatus();
    };
} // namespace competitive16
