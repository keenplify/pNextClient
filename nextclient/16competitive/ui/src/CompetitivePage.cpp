#include "CompetitivePage.h"

#include <algorithm>
#include <cstdlib>
#include <string_view>

#include <vgui/IVGui.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/CheckButton.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/TextEntry.h>

#include <GameUi.h>
#include <competitive16/auth.h>
#include <competitive16/session_store.h>

#include "strings.h"

namespace competitive16
{
    namespace
    {
        constexpr char kBackendHost[] = "16competitive.papamo.dev";
        constexpr char kSocketPath[] = "/matchmaking/ws";

        constexpr int kTickIntervalMs = 100;
        constexpr std::chrono::seconds kPingInterval{20};
        constexpr std::chrono::seconds kReconnectDelay{5};
        constexpr std::chrono::seconds kRetryDelay{10};

        // One more than the backend's limits, so that an overlong entry is seen and refused.
        constexpr int kUsernameBufferSize = 34;
        constexpr int kPasswordBufferSize = 130;

        constexpr int kMargin = 16;
        constexpr int kRowHeight = 24;
        constexpr int kRowGap = 8;
        constexpr int kLabelWidth = 100;
        constexpr int kFieldWidth = 220;
        constexpr int kButtonWidth = 110;
        constexpr int kModeButtonWidth = 124;
        constexpr int kModeButtonGap = 2;
        constexpr int kMapColumnWidth = 200;
        constexpr int kRegionLabelWidth = 150;
        constexpr int kRegionWidth = 170;
        constexpr int kRegionRows = 8;
        constexpr int kFindButtonWidth = 180;
        constexpr int kFindButtonHeight = 34;
        constexpr size_t kMaxNoticeLength = 160;

        constexpr char kModeCommandPrefix[] = "Mode:";
        constexpr char kModeNameTokenPrefix[] = "Competitive16_Mode_";
        constexpr char kRegionNameTokenPrefix[] = "Competitive16_Region_";

        std::string ReadEntry(vgui2::TextEntry* entry, int buffer_size)
        {
            std::string text(buffer_size, '\0');

            entry->GetText(text.data(), buffer_size);
            text.resize(text.find('\0'));

            return text;
        }

        // The catalog and the backend's usernames are ASCII by the decoders' rules.
        std::wstring Widen(std::string_view text)
        {
            return std::wstring(text.begin(), text.end());
        }

        std::wstring ModeName(const QueueMode& mode)
        {
            std::string token = kModeNameTokenPrefix + mode.id;

            // A community's own name wins over the built-in one.
            if (mode.name == mode.id && HasText(token.c_str()))
            {
                return Text(token.c_str());
            }

            return Widen(mode.name);
        }

        std::wstring MapName(const QueueMap& map)
        {
            if (map.name == map.id)
            {
                return Widen(map.id);
            }

            return Widen(map.name) + L"  (" + Widen(map.id) + L")";
        }

        std::wstring RegionName(const std::string& region)
        {
            std::string token = kRegionNameTokenPrefix + region;

            return HasText(token.c_str()) ? Text(token.c_str()) : Widen(region);
        }

        std::wstring Progress(const char* token, int have, int need)
        {
            return std::wstring(Text(token)) + L" " + std::to_wstring(have) + L" / " + std::to_wstring(need);
        }
    } // namespace

    CompetitivePage::CompetitivePage(vgui2::Panel* parent) :
        PropertyPage(parent, "CompetitivePage"),
        connection_(kBackendHost)
    {
        title_ = new vgui2::Label(this, "Title", "#Competitive16_Title");
        status_ = new vgui2::Label(this, "Status", "");
        username_label_ = new vgui2::Label(this, "UsernameLabel", "#Competitive16_Username");
        username_ = new vgui2::TextEntry(this, "Username");
        password_label_ = new vgui2::Label(this, "PasswordLabel", "#Competitive16_Password");
        password_ = new vgui2::TextEntry(this, "Password");
        sign_in_ = new vgui2::Button(this, "SignIn", "#Competitive16_SignIn", this, "SignIn");
        account_ = new vgui2::Label(this, "Account", "");
        sign_out_ = new vgui2::Button(this, "SignOut", "#Competitive16_SignOut", this, "SignOut");
        pool_label_ = new vgui2::Label(this, "MapPool", "#Competitive16_MapPool");
        selected_label_ = new vgui2::Label(this, "Selected", "");
        region_label_ = new vgui2::Label(this, "RegionLabel", "#Competitive16_Region");
        region_ = new vgui2::ComboBox(this, "Region", kRegionRows, false);
        find_ = new vgui2::Button(this, "FindGame", "#Competitive16_FindGame", this, "FindGame");
        accept_ = new vgui2::Button(this, "Accept", "#Competitive16_Accept", this, "Accept");
        decline_ = new vgui2::Button(this, "Decline", "#Competitive16_Decline", this, "Decline");

        username_->SetMaximumCharCount(kUsernameBufferSize - 2);
        password_->SetMaximumCharCount(kPasswordBufferSize - 2);
        password_->SetTextHidden(true);

        // Tab walks username, password, Sign in; Enter in either field signs in.
        username_->SetTabPosition(1);
        password_->SetTabPosition(2);
        sign_in_->SetTabPosition(3);
        username_->SendNewLine(true);
        password_->SendNewLine(true);
        username_->AddActionSignalTarget(this);
        password_->AddActionSignalTarget(this);

        account_->SetContentAlignment(vgui2::Label::a_east);
        selected_label_->SetContentAlignment(vgui2::Label::a_east);
        region_label_->SetContentAlignment(vgui2::Label::a_east);
        find_->SetContentAlignment(vgui2::Label::a_center);
        accept_->SetContentAlignment(vgui2::Label::a_center);

        RebuildRegions();

        vgui2::ivgui()->AddTickSignal(GetVPanel(), kTickIntervalMs);

        std::string token = LoadSessionToken();

        if (!token.empty())
        {
            StartSession(token);
        }

        UpdateView();
    }

    void CompetitivePage::PerformLayout()
    {
        BaseClass::PerformLayout();

        int wide, tall;
        GetSize(wide, tall);

        int row = kRowHeight + kRowGap;
        int right = wide - kMargin;
        int content_width = std::max(right - kMargin, kMapColumnWidth);
        int y = kMargin;

        title_->SetBounds(kMargin, y, kFieldWidth, kRowHeight);
        sign_out_->SetBounds(right - kButtonWidth, y, kButtonWidth, kRowHeight);
        account_->SetBounds(kMargin + kFieldWidth, y,
            std::max(right - kButtonWidth - kRowGap - kMargin - kFieldWidth, 0), kRowHeight);
        y += row;

        // The sign-in form and the queue share the space below the title; only one is visible.
        int form_y = y + kRowGap;
        int field_x = kMargin + kLabelWidth;

        username_label_->SetBounds(kMargin, form_y, kLabelWidth, kRowHeight);
        username_->SetBounds(field_x, form_y, kFieldWidth, kRowHeight);
        form_y += row;
        password_label_->SetBounds(kMargin, form_y, kLabelWidth, kRowHeight);
        password_->SetBounds(field_x, form_y, kFieldWidth, kRowHeight);
        form_y += row;
        sign_in_->SetBounds(field_x, form_y, kButtonWidth, kRowHeight);

        // Like the launcher: the modes on the left, the region picker on the right.
        int mode_x = kMargin;

        for (vgui2::Button* button : mode_buttons_)
        {
            button->SetBounds(mode_x, y, kModeButtonWidth, kRowHeight);
            mode_x += kModeButtonWidth + kModeButtonGap;
        }

        region_->SetBounds(right - kRegionWidth, y, kRegionWidth, kRowHeight);
        region_label_->SetBounds(right - kRegionWidth - kRowGap - kRegionLabelWidth, y, kRegionLabelWidth,
            kRowHeight);

        y += row + kRowGap;
        pool_label_->SetBounds(kMargin, y, kFieldWidth, kRowHeight);
        selected_label_->SetBounds(right - kFieldWidth, y, kFieldWidth, kRowHeight);
        y += row;

        int columns = std::max(content_width / kMapColumnWidth, 1);

        for (size_t i = 0; i < map_checks_.size(); i++)
        {
            int column = (int)i % columns;
            int line = (int)i / columns;

            map_checks_[i]->SetBounds(kMargin + column * kMapColumnWidth, y + line * kRowHeight, kMapColumnWidth,
                kRowHeight);
        }

        int bottom = tall - kMargin - kFindButtonHeight;
        int status_width = std::max(content_width - kFindButtonWidth - kButtonWidth - 2 * kRowGap, 0);

        // Signed out, the status line sits under the form instead.
        if (token_.empty())
        {
            status_->SetBounds(kMargin, form_y + row, content_width, kRowHeight);
        }
        else
        {
            status_->SetBounds(kMargin, bottom + (kFindButtonHeight - kRowHeight) / 2, status_width, kRowHeight);
        }

        find_->SetBounds(right - kFindButtonWidth, bottom, kFindButtonWidth, kFindButtonHeight);
        accept_->SetBounds(right - kFindButtonWidth, bottom, kFindButtonWidth, kFindButtonHeight);
        decline_->SetBounds(right - kFindButtonWidth - kRowGap - kButtonWidth,
            bottom + (kFindButtonHeight - kRowHeight) / 2, kButtonWidth, kRowHeight);
    }

    void CompetitivePage::OnCommand(const char* command)
    {
        std::string_view name = command;

        if (name == "SignIn")
        {
            SignIn();
        }
        else if (name == "SignOut")
        {
            EndSession(nullptr);
        }
        else if (name == "FindGame")
        {
            ToggleQueue();
        }
        else if (name == "Accept")
        {
            session_.RespondReady(true);
            UpdateView();
        }
        else if (name == "Decline")
        {
            session_.RespondReady(false);
            UpdateView();
        }
        else if (name.starts_with(kModeCommandPrefix))
        {
            SelectMode((size_t)std::atoi(command + sizeof(kModeCommandPrefix) - 1));
        }
        else
        {
            BaseClass::OnCommand(command);
        }
    }

    void CompetitivePage::OnTick()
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

            notice_ = plain ? Widen(notice->message) : Text("Competitive16_ErrorServer");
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

        if (session_.phase() != shown_phase_)
        {
            // The phase moved on, so an earlier message has been read.
            if (!new_notice)
            {
                notice_.clear();
            }

            UpdateView();
        }

        UpdateStatus();
    }

    bool CompetitivePage::SupportsItem(InterfaceItem)
    {
        return false;
    }

    void CompetitivePage::StartRefresh()
    {
    }

    void CompetitivePage::GetNewServerList()
    {
    }

    void CompetitivePage::StopRefresh(CancelQueryReason)
    {
    }

    bool CompetitivePage::IsRefreshing()
    {
        return false;
    }

    serveritem_t& CompetitivePage::GetServer(int)
    {
        static serveritem_t no_server;

        return no_server;
    }

    void CompetitivePage::ApplyFilters()
    {
    }

    int CompetitivePage::GetInvalidServerListID()
    {
        return -1;
    }

    void CompetitivePage::OnTextNewLine()
    {
        SignIn();
    }

    void CompetitivePage::SignIn()
    {
        if (request_ != Request::None || !token_.empty())
        {
            return;
        }

        std::string username = ReadEntry(username_, kUsernameBufferSize);
        std::string password = ReadEntry(password_, kPasswordBufferSize);

        if (!IsValidUsername(username))
        {
            SetNotice("Competitive16_ErrorUsername");

            return;
        }

        if (!IsValidPassword(password))
        {
            SetNotice("Competitive16_ErrorPassword");

            return;
        }

        if (!connection_.Send(HttpRequest{"POST", kSignInPath, EncodeSignIn(username, password), {}}))
        {
            return;
        }

        request_ = Request::SignIn;
        notice_.clear();
        password_->SetText("");

        UpdateView();
    }

    void CompetitivePage::StartSession(const std::string& token)
    {
        token_ = token;
        session_.SetToken(token);

        OpenSocket();
    }

    void CompetitivePage::EndSession(const char* notice_token)
    {
        ClearSessionToken();

        token_.clear();
        socket_open_ = false;
        socket_opening_ = false;
        catalog_loaded_ = false;
        modes_.clear();
        mode_index_ = 0;
        join_match_id_.clear();
        notice_.clear();
        session_.SetToken({});
        connection_.CloseSocket();

        RebuildModeButtons();

        if (notice_token != nullptr)
        {
            SetNotice(notice_token);
        }

        UpdateView();
    }

    void CompetitivePage::OpenSocket()
    {
        socket_opening_ = true;
        connection_.OpenSocket(kSocketPath);
    }

    void CompetitivePage::HandleHttpResult(const HttpResult& result)
    {
        Request request = request_;

        request_ = Request::None;

        if (request == Request::SignIn)
        {
            HandleSignInResult(result);
        }
        else if (request == Request::Regions)
        {
            HandleRegionsResult(result);
        }
        else if (token_.empty())
        {
            // An answer for the account that has since signed out.
        }
        else if (request == Request::Catalog)
        {
            HandleCatalogResult(result);
        }
        else if (request == Request::MatchServer)
        {
            HandleMatchServerResult(result);
        }

        UpdateView();
    }

    void CompetitivePage::HandleSignInResult(const HttpResult& result)
    {
        if (!result.completed)
        {
            SetNotice("Competitive16_ErrorUnreachable");

            return;
        }

        SignInResponse response = DecodeSignInResponse(result.status, result.body);

        if (!response.ok)
        {
            SetNotice(response.error_code == "INVALID_CREDENTIALS" ? "Competitive16_ErrorCredentials"
                                                                   : "Competitive16_ErrorServer");

            return;
        }

        // A session that cannot be saved still works until the game closes.
        SaveSessionToken(response.token);
        StartSession(response.token);
    }

    void CompetitivePage::HandleCatalogResult(const HttpResult& result)
    {
        std::vector<QueueMode> modes;

        if (!result.completed || result.status != 200 || !DecodeCatalog(result.body, modes))
        {
            next_catalog_ = Clock::now() + kRetryDelay;
            SetNotice("Competitive16_ErrorModes");

            return;
        }

        catalog_loaded_ = true;
        modes_ = std::move(modes);
        mode_index_ = 0;

        RebuildModeButtons();
    }

    void CompetitivePage::HandleRegionsResult(const HttpResult& result)
    {
        std::vector<std::string> regions;

        // Without the list the picker keeps "Automatic", which lets the backend choose.
        if (!result.completed || result.status != 200 || !DecodeRegions(result.body, regions))
        {
            next_regions_ = Clock::now() + kRetryDelay;

            return;
        }

        regions_loaded_ = true;
        regions_ = std::move(regions);

        RebuildRegions();
    }

    void CompetitivePage::HandleMatchServerResult(const HttpResult& result)
    {
        ManualConnection connection;

        if (result.completed && result.status == 403)
        {
            SetNotice("Competitive16_ErrorLauncherOnly");

            return;
        }

        if (!result.completed || result.status != 200 || !DecodeManualConnection(result.body, connection))
        {
            SetNotice("Competitive16_ErrorJoinServer");

            return;
        }

        // Every part of the command has passed DecodeManualConnection's exact-form checks. The
        // command carries the server password and the join token: it is never logged or shown.
        engine->pfnClientCmd(ConnectCommand(connection).c_str());
    }

    void CompetitivePage::HandleSocketEvents()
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

    void CompetitivePage::SendPendingRequests(Clock::time_point now)
    {
        if (request_ != Request::None || token_.empty() || connection_.is_requesting())
        {
            return;
        }

        // Joining a ready server comes before refreshing the lists.
        if (!join_match_id_.empty())
        {
            std::string path = ManualConnectionPath(join_match_id_);

            join_match_id_.clear();

            if (path.empty())
            {
                SetNotice("Competitive16_ErrorJoinServer");
            }
            else if (connection_.Send(HttpRequest{"POST", path, {}, token_}))
            {
                request_ = Request::MatchServer;
            }

            return;
        }

        bool signed_in = session_.phase() != QueuePhase::Offline && session_.phase() != QueuePhase::Authenticating;

        if (!signed_in)
        {
            return;
        }

        if (!catalog_loaded_ && now >= next_catalog_)
        {
            if (connection_.Send(HttpRequest{"GET", kCatalogPath, {}, token_}))
            {
                request_ = Request::Catalog;
            }
        }
        else if (!regions_loaded_ && now >= next_regions_)
        {
            // The region list is public; no token goes with it.
            if (connection_.Send(HttpRequest{"GET", kRegionsPath, {}, {}}))
            {
                request_ = Request::Regions;
            }
        }
    }

    void CompetitivePage::SelectMode(size_t index)
    {
        if (index >= modes_.size() || session_.phase() != QueuePhase::Idle)
        {
            return;
        }

        mode_index_ = index;

        RebuildMapChecks();
        UpdateView();
    }

    void CompetitivePage::RebuildModeButtons()
    {
        for (vgui2::Button* button : mode_buttons_)
        {
            button->MarkForDeletion();
        }

        mode_buttons_.clear();

        for (size_t i = 0; i < modes_.size(); i++)
        {
            std::string name = "Mode" + std::to_string(i);
            std::string command = kModeCommandPrefix + std::to_string(i);
            vgui2::Button* button = new vgui2::Button(this, name.c_str(), ModeName(modes_[i]).c_str(), this,
                command.c_str());

            button->SetContentAlignment(vgui2::Label::a_center);
            mode_buttons_.push_back(button);
        }

        RebuildMapChecks();
    }

    void CompetitivePage::RebuildMapChecks()
    {
        for (vgui2::CheckButton* check : map_checks_)
        {
            check->MarkForDeletion();
        }

        map_checks_.clear();
        shown_selected_ = -1;

        if (mode_index_ < modes_.size())
        {
            const std::vector<QueueMap>& maps = modes_[mode_index_].maps;

            for (size_t i = 0; i < maps.size(); i++)
            {
                std::string name = "Map" + std::to_string(i);
                vgui2::CheckButton* check = new vgui2::CheckButton(this, name.c_str(), "");

                check->SetText(MapName(maps[i]).c_str());

                // Like the launcher, a mode starts with its whole pool selected.
                check->SetSelected(true);
                map_checks_.push_back(check);
            }
        }

        InvalidateLayout();
    }

    void CompetitivePage::RebuildRegions()
    {
        region_->RemoveAll();
        region_->AddItem(Text("Competitive16_RegionAutomatic"), nullptr);

        for (const std::string& region : regions_)
        {
            region_->AddItem(RegionName(region).c_str(), nullptr);
        }

        region_->ActivateItemByRow(0);
    }

    void CompetitivePage::ToggleQueue()
    {
        if (session_.phase() == QueuePhase::Queued)
        {
            session_.LeaveQueue();

            return;
        }

        if (mode_index_ >= modes_.size())
        {
            return;
        }

        const QueueMode& mode = modes_[mode_index_];
        JoinQueueRequest request;

        request.mode = mode.id;

        for (size_t i = 0; i < map_checks_.size() && i < mode.maps.size(); i++)
        {
            if (map_checks_[i]->IsSelected())
            {
                request.map_ids.push_back(mode.maps[i].id);
            }
        }

        if (request.map_ids.empty())
        {
            SetNotice("Competitive16_ErrorNoMaps");

            return;
        }

        // Row 0 is "Automatic": no preferred region.
        int region_row = region_->GetActiveItem();

        if (region_row >= 1 && (size_t)region_row <= regions_.size())
        {
            request.preferred_region = regions_[region_row - 1];
        }

        if (session_.JoinQueue(request))
        {
            notice_ = Text("Competitive16_StatusJoining");
        }
    }

    int CompetitivePage::CountSelectedMaps() const
    {
        int selected = 0;

        for (vgui2::CheckButton* check : map_checks_)
        {
            selected += check->IsSelected() ? 1 : 0;
        }

        return selected;
    }

    void CompetitivePage::UpdateView()
    {
        QueuePhase phase = session_.phase();
        bool signed_out = token_.empty();
        bool online = !signed_out && phase != QueuePhase::Offline && phase != QueuePhase::Authenticating;
        bool choosing = online && (phase == QueuePhase::Idle || phase == QueuePhase::Queued) && !modes_.empty();
        bool ready_check = online && phase == QueuePhase::ReadyCheck && !session_.has_accepted();
        bool idle = phase == QueuePhase::Idle;

        shown_phase_ = phase;

        username_label_->SetVisible(signed_out);
        username_->SetVisible(signed_out);
        password_label_->SetVisible(signed_out);
        password_->SetVisible(signed_out);
        sign_in_->SetVisible(signed_out);
        sign_in_->SetEnabled(request_ != Request::SignIn);
        account_->SetVisible(online);
        sign_out_->SetVisible(!signed_out);

        pool_label_->SetVisible(choosing);
        selected_label_->SetVisible(choosing);
        region_label_->SetVisible(choosing);
        region_->SetVisible(choosing);
        region_->SetEnabled(idle);
        find_->SetVisible(choosing);
        find_->SetText(phase == QueuePhase::Queued ? "#Competitive16_CancelSearch" : "#Competitive16_FindGame");
        accept_->SetVisible(ready_check);
        decline_->SetVisible(ready_check);

        // The selection is fixed while a search is running.
        for (size_t i = 0; i < mode_buttons_.size(); i++)
        {
            mode_buttons_[i]->SetVisible(choosing);
            mode_buttons_[i]->SetEnabled(idle);
            mode_buttons_[i]->ForceDepressed(i == mode_index_);
        }

        for (vgui2::CheckButton* check : map_checks_)
        {
            check->SetVisible(choosing);
            check->SetEnabled(idle);
        }

        if (online)
        {
            std::wstring account = std::wstring(Text("Competitive16_SignedInAs")) + L" " +
                                   Widen(session_.player().username);

            account_->SetText(account.c_str());
        }

        InvalidateLayout();
        UpdateStatus();
    }

    void CompetitivePage::UpdateStatus()
    {
        QueuePhase phase = session_.phase();
        std::wstring status;

        if (!token_.empty() && !map_checks_.empty())
        {
            int selected = CountSelectedMaps();

            if (selected != shown_selected_)
            {
                std::wstring text = std::to_wstring(selected) + L" / " + std::to_wstring(map_checks_.size()) + L" " +
                                    Text("Competitive16_Selected");

                shown_selected_ = selected;
                selected_label_->SetText(text.c_str());
            }
        }

        if (request_ == Request::SignIn)
        {
            status = Text("Competitive16_StatusSigningIn");
        }
        else if (request_ == Request::MatchServer || !join_match_id_.empty())
        {
            status = Text("Competitive16_StatusJoiningServer");
        }
        else if (!notice_.empty())
        {
            status = notice_;
        }
        else if (token_.empty())
        {
            status = Text("Competitive16_StatusSignedOut");
        }
        else if (phase == QueuePhase::Offline || phase == QueuePhase::Authenticating)
        {
            status = Text("Competitive16_StatusConnecting");
        }
        else if (phase == QueuePhase::Queued)
        {
            status = Progress("Competitive16_StatusQueued", session_.queue().queued_players,
                session_.queue().players_required);
        }
        else if (phase == QueuePhase::ReadyCheck)
        {
            status = session_.has_accepted()
                         ? Progress("Competitive16_StatusAccepted", (int)session_.ready().accepted_player_ids.size(),
                               session_.ready().players_required)
                         : Text("Competitive16_StatusReadyCheck");
        }
        else if (phase == QueuePhase::Starting || phase == QueuePhase::Connecting)
        {
            status = Text("Competitive16_StatusStarting");
        }
        else if (!catalog_loaded_)
        {
            status = Text("Competitive16_StatusLoadingModes");
        }
        else if (modes_.empty())
        {
            status = Text("Competitive16_StatusNoModes");
        }
        else
        {
            status = Text("Competitive16_StatusOnline");
        }

        if (status != shown_status_)
        {
            shown_status_ = status;
            status_->SetText(status.c_str());
        }
    }

    void CompetitivePage::SetNotice(const char* token)
    {
        notice_ = Text(token);
    }
} // namespace competitive16
