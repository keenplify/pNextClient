#include "CompetitiveClient.h"

#include <algorithm>

#include <GameUi.h>
#include <competitive16/auth.h>
#include <competitive16/session_store.h>

#include "local_previews.h"
#include "strings.h"

namespace competitive16
{
    namespace
    {
        constexpr char kSocketPath[] = "/matchmaking/ws";

        constexpr std::chrono::seconds kPingInterval{20};
        constexpr std::chrono::seconds kReconnectDelay{5};
        constexpr std::chrono::seconds kRetryDelay{10};

        // A map tile is drawn smaller than this.
        constexpr int kImageMaxSide = 480;
        constexpr size_t kMaxImages = 64;
        constexpr size_t kMaxNoticeLength = 160;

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

        if (std::optional<MatchConnect> connect = session_.TakeConnect())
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
        if (request_ != Request::None || !token_.empty())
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

        if (request == Request::SignIn)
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

                if (DecodeServerMessage(event.text, message))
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
                          : std::wstring(Text("Competitive16_StatusReadyCheck"));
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
