#include "CompetitiveClient.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include <GameUi.h>
#include <competitive16/auth.h>
#include <competitive16/session_store.h>

#include "launcher_app.h"
#include "local_previews.h"
#include "strings.h"
#include "web_browser.h"

namespace competitive16
{
    namespace
    {
        constexpr std::chrono::seconds kSocialPollInterval{2};
        constexpr std::chrono::seconds kLauncherCheckInterval{1};

        constexpr char kSocketPath[] = "/matchmaking/ws";

        constexpr std::chrono::seconds kPingInterval{20};
        constexpr std::chrono::seconds kReconnectDelay{5};
        constexpr std::chrono::seconds kRetryDelay{10};

        // A map tile is drawn smaller than this.
        constexpr int kImageMaxSide = 480;
        constexpr size_t kMaxImages = 64;
        constexpr size_t kMaxNoticeLength = 160;

        // Presence is not always announced, so the friends are also asked for now and then.
        constexpr std::chrono::seconds kFriendsRefreshInterval{60};
        constexpr size_t kMaxQueuedActions = 8;

        // The rail's line for a refused friends or party request.
        constexpr std::pair<std::string_view, const char*> kRailErrors[] = {
            {"PLAYER_NOT_FOUND", "Competitive16_RailErrorNotFound"},
            {"CANNOT_INVITE_SELF", "Competitive16_RailErrorSelf"},
            {"CANNOT_ADD_SELF", "Competitive16_RailErrorSelf"},
            {"PARTY_FULL", "Competitive16_RailErrorPartyFull"},
            {"PLAYER_ALREADY_IN_PARTY", "Competitive16_RailErrorInParty"},
            {"INVITATION_ALREADY_PENDING", "Competitive16_RailErrorPending"},
            {"INVITATION_NOT_FOUND", "Competitive16_RailErrorGone"},
            {"PARTY_IN_MATCH", "Competitive16_RailErrorInMatch"},
        };

        std::wstring Progress(const char* token, int have, int need)
        {
            return std::wstring(Text(token)) + L" " + std::to_wstring(have) + L" / " + std::to_wstring(need);
        }
    } // namespace

    CompetitiveClient::CompetitiveClient() :
        connection_(kBackendHost)
    {
        std::string token = LoadSessionToken();

        if (!token.empty())
        {
            StartSession(token);
        }

        UpdateStatus();
    }

    void CompetitiveClient::Tick()
    {
        if (std::optional<HttpResult> result = connection_.TakeHttpResult())
        {
            HandleHttpResult(*result);
        }

        HandleSocketEvents();
        PollSocial(Clock::now());

        for (const std::string& message : session_.TakeOutgoing())
        {
            connection_.SendText(message);
        }

        if (session_.TakeSessionRejected())
        {
            EndSession("Competitive16_ErrorSession");
            UpdateStatus();

            return;
        }

        if (Clock::now() >= next_launcher_check_)
        {
            next_launcher_check_ = Clock::now() + kLauncherCheckInterval;
            launcher_running_ = IsLauncherAppRunning();
        }

        // The desktop app joins the server itself when it is open; two joins would collide.
        if (std::optional<MatchConnect> connect = session_.TakeConnect(); connect && !launcher_running_)
        {
            join_match_id_ = connect->match_id;
        }

        bool new_notice = false;

        if (std::optional<ServerError> notice = session_.TakeNotice())
        {
            // The backend's own wording, when it is plain text that fits the line.
            bool plain = !notice->message.empty() && notice->message.size() <= kMaxNoticeLength &&
                         std::all_of(notice->message.begin(), notice->message.end(),
                             [](char c) { return c >= ' ' && c <= '~'; });

            notice_ = plain ? std::wstring(notice->message.begin(), notice->message.end())
                            : std::wstring(Text("Competitive16_ErrorServer"));
            new_notice = true;
        }

        Clock::time_point now = Clock::now();

        if (socket_open_ && now >= next_ping_)
        {
            connection_.SendText(EncodePing());
            next_ping_ = now + kPingInterval;
        }

        if (!token_.empty() && !socket_open_ && !socket_opening_ && now >= next_reconnect_)
        {
            OpenSocket();
        }

        SendPendingRequests(now);

        QueuePhase phase = session_.phase();

        if (phase != QueuePhase::ReadyCheck)
        {
            ready_deadline_.clear();
        }
        else if (session_.ready().deadline != ready_deadline_)
        {
            ready_deadline_ = session_.ready().deadline;
            ready_until_ = Clock::now() + std::chrono::seconds(std::max(session_.ready().seconds_allowed, 0));
            decline_from_ = Clock::now() + std::chrono::seconds(session_.ready().decline_after_seconds);
        }

        if (phase != last_phase_)
        {
            // The phase moved on, so an earlier message has been read.
            if (!new_notice)
            {
                notice_.clear();
            }

            if (phase != QueuePhase::Queued && phase != QueuePhase::ReadyCheck)
            {
                queued_mode_ = -1;
            }

            last_phase_ = phase;
        }

        UpdateStatus();
    }

    bool CompetitiveClient::SignIn(const std::string& username, const std::string& password)
    {
        if (request_ != Request::None || !token_.empty())
        {
            return false;
        }

        if (!IsValidUsername(username))
        {
            SetNotice("Competitive16_ErrorUsername");

            return false;
        }

        if (!IsValidPassword(password))
        {
            SetNotice("Competitive16_ErrorPassword");

            return false;
        }

        if (!connection_.Send(HttpRequest{"POST", kSignInPath, EncodeSignIn(username, password), {}}))
        {
            return false;
        }

        request_ = Request::SignIn;
        notice_.clear();
        UpdateStatus();

        return true;
    }

    bool CompetitiveClient::Register(const std::string& username, const std::string& email,
        const std::string& password)
    {
        if (request_ != Request::None || !token_.empty() || social_step_ != SocialStep::None)
        {
            return false;
        }

        const char* slip = !IsValidUsername(username) ? "Competitive16_ErrorUsername"
                           : !IsValidEmail(email)     ? "Competitive16_ErrorEmail"
                           : !IsValidPassword(password) ? "Competitive16_ErrorPassword"
                                                        : nullptr;

        if (slip != nullptr)
        {
            SetNotice(slip);

            return false;
        }

        // The answer to a registration is a session, like the answer to a sign-in.
        if (!connection_.Send(HttpRequest{"POST", kRegisterPath, EncodeRegistration(username, email, password), {}}))
        {
            return false;
        }

        request_ = Request::SignIn;
        notice_.clear();
        UpdateStatus();

        return true;
    }

    bool CompetitiveClient::SignInWith(const char* provider)
    {
        if (request_ != Request::None || !token_.empty() || social_step_ != SocialStep::None ||
            !connection_.Send(HttpRequest{"POST", kSocialStartPath, EncodeSocialStart(provider), {}}))
        {
            return false;
        }

        request_ = Request::SocialStart;
        social_step_ = SocialStep::Starting;
        notice_ = Text("Competitive16_StatusSocialStarting");
        UpdateStatus();

        return true;
    }

    bool CompetitiveClient::SubmitSocialEmail(const std::string& email)
    {
        if (social_step_ != SocialStep::NeedEmail || request_ != Request::None)
        {
            return false;
        }

        if (!IsValidEmail(email))
        {
            SetNotice("Competitive16_ErrorEmail");

            return false;
        }

        if (!connection_.Send(HttpRequest{"POST", kSocialEmailPath, EncodeSocialEmail(poll_token_, email), {}}))
        {
            return false;
        }

        request_ = Request::SocialEmail;

        return true;
    }

    bool CompetitiveClient::SubmitSocialPassword(const std::string& password)
    {
        if (social_step_ != SocialStep::NeedPassword || request_ != Request::None)
        {
            return false;
        }

        if (!IsValidPassword(password))
        {
            SetNotice("Competitive16_ErrorPassword");

            return false;
        }

        if (!connection_.Send(
                HttpRequest{"POST", kSocialPasswordPath, EncodeSocialPassword(poll_token_, password), {}}))
        {
            return false;
        }

        request_ = Request::SocialPassword;

        return true;
    }

    void CompetitiveClient::CancelSocial()
    {
        // An answer still on its way is dropped when it arrives.
        social_step_ = SocialStep::None;
        poll_token_.clear();
        notice_.clear();
        UpdateStatus();
    }

    CompetitiveClient::SocialStep CompetitiveClient::social_step() const
    {
        return social_step_;
    }

    void CompetitiveClient::PollSocial(Clock::time_point now)
    {
        if (social_step_ != SocialStep::Browser || request_ != Request::None || connection_.is_requesting() ||
            now < next_poll_)
        {
            return;
        }

        if (connection_.Send(HttpRequest{"POST", kSocialPollPath, EncodeSocialPoll(poll_token_), {}}))
        {
            request_ = Request::SocialPoll;
        }
    }

    void CompetitiveClient::HandleSocialResult(Request request, const HttpResult& result)
    {
        // Cancelled, or signed in another way, while the request was on its way.
        if (social_step_ == SocialStep::None || !token_.empty())
        {
            return;
        }

        auto fail = [this](const char* token) {
            social_step_ = SocialStep::None;
            poll_token_.clear();
            notice_ = Text(token);
        };

        next_poll_ = Clock::now() + kSocialPollInterval;

        if (request == Request::SocialStart)
        {
            SocialStart start = result.completed ? DecodeSocialStart(result.status, result.body) : SocialStart{};

            if (!start.ok)
            {
                fail(result.completed ? "Competitive16_ErrorSocial" : "Competitive16_ErrorUnreachable");

                return;
            }

            poll_token_ = start.poll_token;
            social_step_ = SocialStep::Browser;
            notice_ = Text("Competitive16_StatusSocialBrowser");
            OpenInBrowser(start.authorization_url);

            return;
        }

        // A request that did not get through is simply asked again.
        if (!result.completed)
        {
            if (request != Request::SocialPoll)
            {
                notice_ = Text("Competitive16_ErrorUnreachable");
            }

            return;
        }

        if (request == Request::SocialEmail)
        {
            if (result.status == 200)
            {
                social_step_ = SocialStep::Browser;
                notice_ = Text("Competitive16_StatusSigningIn");
            }
            else
            {
                notice_ = Text("Competitive16_ErrorEmailTaken");
            }

            return;
        }

        SocialPoll poll = request == Request::SocialPoll ? DecodeSocialPoll(result.status, result.body) : SocialPoll{};

        if (request == Request::SocialPassword)
        {
            poll.session = DecodeSignInResponse(result.status, result.body);
            poll.state = poll.session.ok ? SocialState::SignedIn : SocialState::Failed;

            // A wrong password can be entered again.
            if (!poll.session.ok && poll.session.error_code == "INVALID_CREDENTIALS")
            {
                notice_ = Text("Competitive16_ErrorCredentials");

                return;
            }
        }

        if (poll.state == SocialState::NeedEmail)
        {
            social_step_ = SocialStep::NeedEmail;
            notice_ = Text("Competitive16_SocialNeedEmail");
        }
        else if (poll.state == SocialState::NeedPassword)
        {
            social_step_ = SocialStep::NeedPassword;
            notice_ = Text("Competitive16_SocialNeedPassword");
        }
        else if (poll.state == SocialState::SignedIn)
        {
            social_step_ = SocialStep::None;
            poll_token_.clear();
            notice_.clear();
            SaveSessionToken(poll.session.token);
            StartSession(poll.session.token);
        }
        else if (poll.state == SocialState::Failed)
        {
            fail("Competitive16_ErrorSocial");
        }
    }

    void CompetitiveClient::SignOut()
    {
        // Ends the session on the backend too when the connection is free; the saved token is
        // dropped either way.
        if (!token_.empty() && request_ == Request::None &&
            connection_.Send(HttpRequest{"POST", kSignOutPath, {}, token_}))
        {
            request_ = Request::SignOut;
        }

        EndSession(nullptr);
        UpdateStatus();
    }

    bool CompetitiveClient::FindGame(size_t mode_index, std::vector<std::string> map_ids)
    {
        if (mode_index >= modes_.size())
        {
            return false;
        }

        if (map_ids.empty())
        {
            SetNotice("Competitive16_ErrorNoMaps");

            return false;
        }

        JoinQueueRequest request;

        request.mode = modes_[mode_index].id;
        request.map_ids = std::move(map_ids);

        if (region_row_ >= 1 && region_row_ <= regions_.size())
        {
            request.preferred_region = regions_[region_row_ - 1];
        }

        if (!session_.JoinQueue(request))
        {
            return false;
        }

        queued_mode_ = (int)mode_index;
        notice_ = Text("Competitive16_StatusJoining");
        UpdateStatus();

        return true;
    }

    void CompetitiveClient::CancelSearch()
    {
        session_.LeaveQueue();
    }

    void CompetitiveClient::RespondReady(bool accepted)
    {
        session_.RespondReady(accepted);
    }

    CompetitiveClient::Account CompetitiveClient::account() const
    {
        if (request_ == Request::SignIn)
        {
            return Account::SigningIn;
        }

        // A sign-in in the browser shows its own messages.
        if (social_step_ != SocialStep::None && token_.empty())
        {
            return Account::SignedOut;
        }

        if (token_.empty())
        {
            return Account::SignedOut;
        }

        QueuePhase phase = session_.phase();

        return phase == QueuePhase::Offline || phase == QueuePhase::Authenticating ? Account::Connecting
                                                                                    : Account::Online;
    }

    QueuePhase CompetitiveClient::phase() const
    {
        return session_.phase();
    }

    bool CompetitiveClient::launcher_handles_match() const
    {
        return launcher_running_;
    }

    const MatchFound& CompetitiveClient::match() const
    {
        return session_.match();
    }

    const ReadyCheck& CompetitiveClient::ready() const
    {
        return session_.ready();
    }

    int CompetitiveClient::ready_seconds_left() const
    {
        if (ready_deadline_.empty() || session_.ready().seconds_allowed < 0)
        {
            return -1;
        }

        auto left = std::chrono::ceil<std::chrono::seconds>(ready_until_ - Clock::now()).count();

        return (int)std::max<long long>(left, 0);
    }

    bool CompetitiveClient::can_decline() const
    {
        return !ready_deadline_.empty() && Clock::now() >= decline_from_;
    }

    QueueMap CompetitiveClient::FindMap(const std::string& map_id) const
    {
        for (const QueueMode& mode : modes_)
        {
            for (const QueueMap& map : mode.maps)
            {
                if (map.id == map_id)
                {
                    return map;
                }
            }
        }

        return QueueMap{map_id, map_id, {}, false};
    }

    bool CompetitiveClient::has_accepted() const
    {
        return session_.has_accepted();
    }

    int CompetitiveClient::queued_mode() const
    {
        return queued_mode_;
    }

    const std::string& CompetitiveClient::username() const
    {
        return session_.player().username;
    }

    const Profile& CompetitiveClient::profile() const
    {
        return profile_;
    }

    const std::vector<QueueMode>& CompetitiveClient::modes() const
    {
        return modes_;
    }

    int CompetitiveClient::catalog_revision() const
    {
        return catalog_revision_;
    }

    const std::vector<std::string>& CompetitiveClient::regions() const
    {
        return regions_;
    }

    int CompetitiveClient::regions_revision() const
    {
        return regions_revision_;
    }

    size_t CompetitiveClient::region_row() const
    {
        return region_row_;
    }

    void CompetitiveClient::set_region_row(size_t row)
    {
        region_row_ = row <= regions_.size() ? row : 0;
    }

    const std::wstring& CompetitiveClient::status() const
    {
        return status_;
    }

    void CompetitiveClient::SetNotice(const char* token)
    {
        notice_ = Text(token);
        UpdateStatus();
    }

    const Image* CompetitiveClient::FindImage(const QueueMap& map)
    {
        if (!map.preview_path.empty())
        {
            auto found = images_.find(map.preview_path);

            return found != images_.end() && !found->second.rgba.empty() ? &found->second : nullptr;
        }

        auto [found, added] = local_images_.try_emplace(map.id);

        if (added)
        {
            LoadLocalPreview(map.id, kImageMaxSide, found->second);
        }

        return !found->second.rgba.empty() ? &found->second : nullptr;
    }

    void CompetitiveClient::StartSession(const std::string& token)
    {
        token_ = token;
        session_.SetToken(token);

        OpenSocket();
    }

    void CompetitiveClient::EndSession(const char* notice_token)
    {
        ClearSessionToken();

        token_.clear();
        socket_open_ = false;
        socket_opening_ = false;
        profile_ = Profile{};
        profile_loaded_ = false;
        friends_ = FriendList{};
        party_ = Party{};
        invitations_.clear();
        found_players_.clear();
        search_.clear();
        search_loaded_ = true;
        actions_.clear();
        rail_notice_.clear();
        RefreshRail();
        rail_revision_++;
        catalog_loaded_ = false;
        modes_.clear();
        catalog_revision_++;
        queued_mode_ = -1;
        join_match_id_.clear();
        notice_.clear();
        session_.SetToken({});
        connection_.CloseSocket();

        if (notice_token != nullptr)
        {
            notice_ = Text(notice_token);
        }
    }

    void CompetitiveClient::OpenSocket()
    {
        socket_opening_ = true;
        connection_.OpenSocket(kSocketPath);
    }

    void CompetitiveClient::HandleHttpResult(HttpResult& result)
    {
        Request request = request_;
        bool ok = result.completed && result.status == 200;

        request_ = Request::None;

        if (request == Request::SocialStart || request == Request::SocialPoll || request == Request::SocialEmail ||
            request == Request::SocialPassword)
        {
            HandleSocialResult(request, result);
        }
        else if (request == Request::SignIn)
        {
            HandleSignInResult(result);
        }
        else if (request == Request::Regions)
        {
            // Without the list the picker keeps "Automatic", which lets the backend choose.
            if (ok && DecodeRegions(result.body, regions_))
            {
                regions_loaded_ = true;
                regions_revision_++;
                region_row_ = 0;
            }
            else
            {
                next_regions_ = Clock::now() + kRetryDelay;
            }
        }
        else if (request == Request::Image)
        {
            // A picture that failed is remembered as empty and not asked for again.
            images_[image_path_] = std::move(result.image);
        }
        else if (token_.empty())
        {
            // An answer for the account that has since signed out.
        }
        else if (request == Request::Profile)
        {
            if (ok && DecodeProfile(result.body, profile_))
            {
                profile_loaded_ = true;

                // The rail shows this account's own rank.
                rail_revision_++;
            }
            else
            {
                next_profile_ = Clock::now() + kRetryDelay;
            }
        }
        else if (request == Request::Catalog)
        {
            if (ok && DecodeCatalog(result.body, modes_))
            {
                catalog_loaded_ = true;
                catalog_revision_++;
            }
            else
            {
                next_catalog_ = Clock::now() + kRetryDelay;
                notice_ = Text("Competitive16_ErrorModes");
            }
        }
        else if (request == Request::MatchServer)
        {
            HandleMatchServerResult(result);
        }
        else
        {
            HandleRailResult(request, ok, result);
        }
    }

    void CompetitiveClient::HandleRailResult(Request request, bool ok, const HttpResult& result)
    {
        Clock::time_point retry = Clock::now() + kRetryDelay;

        if (request == Request::Friends)
        {
            // A change announced before the next look asks sooner.
            next_friends_ = ok && DecodeFriendList(result.body, friends_) ? Clock::now() + kFriendsRefreshInterval : retry;
        }
        else if (request == Request::Party)
        {
            party_loaded_ = ok && DecodeParty(result.body, party_);
            next_party_ = retry;
        }
        else if (request == Request::Invitations)
        {
            invitations_loaded_ = ok && DecodePartyInvitations(result.body, invitations_);
            next_invitations_ = retry;
        }
        else if (request == Request::Search)
        {
            search_loaded_ = true;

            if (!ok || !DecodeFoundPlayers(result.body, found_players_))
            {
                found_players_.clear();
                rail_notice_ = Text("Competitive16_RailErrorServer");
            }
        }
        else if (request == Request::RailAction)
        {
            if (ok)
            {
                rail_notice_ = action_done_token_ != nullptr ? Text(action_done_token_) : L"";
            }
            else
            {
                std::string code = result.completed ? DecodeErrorCode(result.body) : std::string();
                const auto* known = std::find_if(std::begin(kRailErrors), std::end(kRailErrors),
                    [&code](const auto& entry) { return entry.first == code; });

                rail_notice_ = Text(known != std::end(kRailErrors) ? known->second : "Competitive16_RailErrorServer");
            }

            RefreshRail();
        }

        rail_revision_++;
    }

    void CompetitiveClient::RefreshRail()
    {
        Clock::time_point now = Clock::now();

        party_loaded_ = false;
        invitations_loaded_ = false;
        next_friends_ = now;
        next_party_ = now;
        next_invitations_ = now;

        // The results carry each player's relationship, which the action may have changed.
        search_loaded_ = search_.empty();
    }

    void CompetitiveClient::SetRailNotice(const char* token)
    {
        rail_notice_ = Text(token);
        rail_revision_++;
    }

    void CompetitiveClient::QueueAction(const char* method, std::string path, std::string body, const char* done_token)
    {
        if (path.empty() || account() != Account::Online)
        {
            return;
        }

        if (actions_.size() >= kMaxQueuedActions)
        {
            SetRailNotice("Competitive16_RailErrorBusy");

            return;
        }

        actions_.push_back(RailAction{method, std::move(path), std::move(body), done_token});
    }

    bool CompetitiveClient::SendRailRequest(Clock::time_point now)
    {
        if (!actions_.empty())
        {
            RailAction action = std::move(actions_.front());

            actions_.pop_front();

            if (connection_.Send(HttpRequest{action.method, action.path, action.body, token_}))
            {
                action_done_token_ = action.done_token;
                request_ = Request::RailAction;
            }

            return true;
        }

        struct Refresh
        {
            bool due;
            const char* path;
            Request request;
        };

        const Refresh refreshes[] = {
            {!party_loaded_ && now >= next_party_, kPartyPath, Request::Party},
            {!invitations_loaded_ && now >= next_invitations_, kPartyInvitationsPath, Request::Invitations},
            {now >= next_friends_, kFriendsPath, Request::Friends},
        };

        for (const Refresh& refresh : refreshes)
        {
            if (refresh.due)
            {
                if (connection_.Send(HttpRequest{"GET", refresh.path, {}, token_}))
                {
                    request_ = refresh.request;
                }

                return true;
            }
        }

        if (!search_loaded_)
        {
            std::string path = FriendSearchPath(search_);

            if (path.empty())
            {
                search_loaded_ = true;
            }
            else if (connection_.Send(HttpRequest{"GET", path, {}, token_}))
            {
                request_ = Request::Search;
            }

            return true;
        }

        return false;
    }

    const std::string& CompetitiveClient::player_id() const
    {
        return session_.player().player_id;
    }

    const FriendList& CompetitiveClient::friends() const
    {
        return friends_;
    }

    const Party& CompetitiveClient::party() const
    {
        return party_;
    }

    const std::vector<PartyInvitation>& CompetitiveClient::invitations() const
    {
        return invitations_;
    }

    int CompetitiveClient::rail_revision() const
    {
        return rail_revision_;
    }

    const std::wstring& CompetitiveClient::rail_notice() const
    {
        return rail_notice_;
    }

    bool CompetitiveClient::is_searching() const
    {
        return !search_.empty();
    }

    const std::vector<FoundPlayer>& CompetitiveClient::found_players() const
    {
        return found_players_;
    }

    void CompetitiveClient::SearchPlayers(const std::string& name)
    {
        if (FriendSearchPath(name).empty())
        {
            SetRailNotice("Competitive16_RailErrorSearch");

            return;
        }

        search_ = name;
        search_loaded_ = false;
        found_players_.clear();
        rail_notice_.clear();
        rail_revision_++;
    }

    void CompetitiveClient::ClearSearch()
    {
        search_.clear();
        search_loaded_ = true;
        found_players_.clear();
        rail_notice_.clear();
        rail_revision_++;
    }

    void CompetitiveClient::InviteToParty(const std::string& username)
    {
        if (!IsValidUsername(username))
        {
            return;
        }

        QueueAction("POST", kPartyInvitationsPath, EncodePartyInvite(username), "Competitive16_RailInvited");
    }

    void CompetitiveClient::AnswerPartyInvitation(const std::string& invitation_id, bool accept)
    {
        QueueAction("POST", PartyInvitationPath(invitation_id, accept), {}, nullptr);
    }

    void CompetitiveClient::LeaveParty()
    {
        QueueAction("POST", kPartyLeavePath, {}, nullptr);
    }

    void CompetitiveClient::RequestFriend(const std::string& player_id)
    {
        // The path check doubles as the id check for the body.
        if (!FriendPath(player_id).empty())
        {
            QueueAction("POST", kFriendRequestsPath, EncodeFriendRequest(player_id), "Competitive16_RailRequested");
        }
    }

    void CompetitiveClient::AnswerFriendRequest(const std::string& request_id, bool accept)
    {
        if (accept)
        {
            QueueAction("POST", FriendRequestAcceptPath(request_id), {}, nullptr);
        }
        else
        {
            QueueAction("DELETE", FriendRequestPath(request_id), {}, nullptr);
        }
    }

    void CompetitiveClient::RemoveFriend(const std::string& player_id)
    {
        QueueAction("DELETE", FriendPath(player_id), {}, nullptr);
    }

    void CompetitiveClient::HandleSignInResult(const HttpResult& result)
    {
        if (!result.completed)
        {
            notice_ = Text("Competitive16_ErrorUnreachable");

            return;
        }

        SignInResponse response = DecodeSignInResponse(result.status, result.body);

        if (!response.ok)
        {
            notice_ = Text(response.error_code == "INVALID_CREDENTIALS" ? "Competitive16_ErrorCredentials"
                           : response.error_code == "USERNAME_TAKEN"    ? "Competitive16_ErrorUsernameTaken"
                           : response.error_code == "EMAIL_TAKEN"       ? "Competitive16_ErrorEmailTaken"
                                                                        : "Competitive16_ErrorServer");

            return;
        }

        // A session that cannot be saved still works until the game closes.
        SaveSessionToken(response.token);
        StartSession(response.token);
    }

    void CompetitiveClient::HandleMatchServerResult(const HttpResult& result)
    {
        ManualConnection connection;

        if (result.completed && result.status == 403)
        {
            notice_ = Text("Competitive16_ErrorLauncherOnly");

            return;
        }

        if (!result.completed || result.status != 200 || !DecodeManualConnection(result.body, connection))
        {
            notice_ = Text("Competitive16_ErrorJoinServer");

            return;
        }

        // Every part of the command has passed DecodeManualConnection's exact-form checks. The
        // command carries the server password and the join token: it is never logged or shown.
        engine->pfnClientCmd(ConnectCommand(connection).c_str());
    }

    void CompetitiveClient::HandleSocketEvents()
    {
        for (const SocketEvent& event : connection_.TakeSocketEvents())
        {
            if (event.kind == SocketEvent::Kind::Opened)
            {
                socket_open_ = true;
                socket_opening_ = false;
                next_ping_ = Clock::now() + kPingInterval;

                // The party may have changed while the socket was away.
                RefreshRail();
            }
            else if (event.kind == SocketEvent::Kind::Closed)
            {
                socket_open_ = false;
                socket_opening_ = false;
                next_reconnect_ = Clock::now() + kReconnectDelay;
                session_.OnSocketClosed();
            }
            else
            {
                ServerMessage message;

                if (!DecodeServerMessage(event.text, message))
                {
                    continue;
                }

                if (const PresencePing* ping = std::get_if<PresencePing>(&message))
                {
                    connection_.SendText(EncodePresencePong(ping->nonce));
                }
                else if (const SocialChanged* changed = std::get_if<SocialChanged>(&message))
                {
                    Clock::time_point now = Clock::now();

                    if (changed->what == SocialChanged::What::Friends)
                    {
                        next_friends_ = now;
                    }
                    else if (changed->what == SocialChanged::What::Party)
                    {
                        party_loaded_ = false;
                        next_party_ = now;
                    }
                    else
                    {
                        invitations_loaded_ = false;
                        next_invitations_ = now;
                    }
                }
                else
                {
                    session_.Handle(message);
                }
            }
        }
    }

    void CompetitiveClient::SendPendingRequests(Clock::time_point now)
    {
        if (request_ != Request::None || connection_.is_requesting() || account() != Account::Online)
        {
            return;
        }

        // Joining a ready server comes before refreshing anything.
        if (!join_match_id_.empty())
        {
            std::string path = ManualConnectionPath(join_match_id_);

            join_match_id_.clear();

            if (path.empty())
            {
                notice_ = Text("Competitive16_ErrorJoinServer");
            }
            else if (connection_.Send(HttpRequest{"POST", path, {}, token_}))
            {
                request_ = Request::MatchServer;
            }

            return;
        }

        if (!catalog_loaded_ && now >= next_catalog_)
        {
            if (connection_.Send(HttpRequest{"GET", kCatalogPath, {}, token_}))
            {
                request_ = Request::Catalog;
            }

            return;
        }

        if (!profile_loaded_ && now >= next_profile_)
        {
            std::string path = ProfilePath(session_.player().player_id);

            if (path.empty())
            {
                profile_loaded_ = true;
            }
            else if (connection_.Send(HttpRequest{"GET", path, {}, token_}))
            {
                request_ = Request::Profile;
            }

            return;
        }

        if (SendRailRequest(now))
        {
            return;
        }

        // The region list and the map pictures are public; no token goes with them.
        if (!regions_loaded_ && now >= next_regions_)
        {
            if (connection_.Send(HttpRequest{"GET", kRegionsPath, {}, {}}))
            {
                request_ = Request::Regions;
            }

            return;
        }

        std::string path = NextImagePath();

        if (!path.empty() && connection_.Send(HttpRequest{"GET", path, {}, {}, kImageMaxSide}))
        {
            image_path_ = path;
            request_ = Request::Image;
        }
    }

    std::string CompetitiveClient::NextImagePath() const
    {
        if (images_.size() >= kMaxImages)
        {
            return {};
        }

        for (const QueueMode& mode : modes_)
        {
            for (const QueueMap& map : mode.maps)
            {
                if (!map.preview_path.empty() && !images_.contains(map.preview_path))
                {
                    return map.preview_path;
                }
            }
        }

        return {};
    }

    void CompetitiveClient::UpdateStatus()
    {
        QueuePhase phase = session_.phase();
        Account state = account();

        if (state == Account::SigningIn)
        {
            status_ = Text("Competitive16_StatusSigningIn");
        }
        else if (request_ == Request::MatchServer || !join_match_id_.empty())
        {
            status_ = Text("Competitive16_StatusJoiningServer");
        }
        else if (!notice_.empty())
        {
            status_ = notice_;
        }
        else if (state == Account::SignedOut)
        {
            status_ = Text("Competitive16_StatusSignedOut");
        }
        else if (state == Account::Connecting)
        {
            status_ = Text("Competitive16_StatusConnecting");
        }
        else if (phase == QueuePhase::Queued)
        {
            status_ = Progress("Competitive16_StatusQueued", session_.queue().queued_players,
                session_.queue().players_required);
        }
        else if (phase == QueuePhase::ReadyCheck)
        {
            status_ = session_.has_accepted()
                          ? Progress("Competitive16_StatusAccepted", (int)session_.ready().accepted_player_ids.size(),
                                session_.ready().players_required)
                          : std::wstring(Text(launcher_running_ ? "Competitive16_StatusReadyCheckInApp"
                                                                : "Competitive16_StatusReadyCheck"));
        }
        else if (phase == QueuePhase::Starting || phase == QueuePhase::Connecting)
        {
            status_ = Text("Competitive16_StatusStarting");
        }
        else if (!catalog_loaded_)
        {
            status_ = Text("Competitive16_StatusLoadingModes");
        }
        else if (modes_.empty())
        {
            status_ = Text("Competitive16_StatusNoModes");
        }
        else
        {
            status_ = Text("Competitive16_StatusOnline");
        }
    }
} // namespace competitive16
