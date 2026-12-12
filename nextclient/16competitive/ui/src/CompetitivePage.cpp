#include "CompetitivePage.h"

#include <string>

#include <vgui/IVGui.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/TextEntry.h>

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

        // One more than the backend's limits, so that an overlong entry is seen and refused.
        constexpr int kUsernameBufferSize = 34;
        constexpr int kPasswordBufferSize = 130;

        constexpr int kMargin = 24;
        constexpr int kRowHeight = 24;
        constexpr int kRowGap = 10;
        constexpr int kLabelWidth = 100;
        constexpr int kFieldWidth = 220;
        constexpr int kButtonWidth = 120;
        constexpr int kTextWidth = 560;

        std::string ReadEntry(vgui2::TextEntry* entry, int buffer_size)
        {
            std::string text(buffer_size, '\0');

            entry->GetText(text.data(), buffer_size);
            text.resize(text.find('\0'));

            return text;
        }
    } // namespace

    CompetitivePage::CompetitivePage(vgui2::Panel* parent) :
        PropertyPage(parent, "CompetitivePage"),
        connection_(kBackendHost)
    {
        title_ = new vgui2::Label(this, "Title", "#Competitive16_Title");
        status_ = new vgui2::Label(this, "Status", "#Competitive16_StatusSignedOut");
        username_label_ = new vgui2::Label(this, "UsernameLabel", "#Competitive16_Username");
        username_ = new vgui2::TextEntry(this, "Username");
        password_label_ = new vgui2::Label(this, "PasswordLabel", "#Competitive16_Password");
        password_ = new vgui2::TextEntry(this, "Password");
        sign_in_ = new vgui2::Button(this, "SignIn", "#Competitive16_SignIn", this, "SignIn");
        account_ = new vgui2::Label(this, "Account", "");
        sign_out_ = new vgui2::Button(this, "SignOut", "#Competitive16_SignOut", this, "SignOut");

        username_->SetMaximumCharCount(kUsernameBufferSize - 2);
        password_->SetMaximumCharCount(kPasswordBufferSize - 2);
        password_->SetTextHidden(true);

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

        int row = kRowHeight + kRowGap;
        int y = kMargin;
        int field_x = kMargin + kLabelWidth;

        title_->SetBounds(kMargin, y, kTextWidth, kRowHeight);
        y += row;
        status_->SetBounds(kMargin, y, kTextWidth, kRowHeight);
        y += row + kRowGap;

        // The signed-out and the signed-in controls share these rows; only one group is visible.
        username_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        username_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
        account_->SetBounds(kMargin, y, kTextWidth, kRowHeight);
        y += row;
        password_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        password_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
        sign_out_->SetBounds(kMargin, y, kButtonWidth, kRowHeight);
        y += row;
        sign_in_->SetBounds(field_x, y, kButtonWidth, kRowHeight);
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
            SignOut();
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
            HandleSignInResult(*result);
        }

        HandleSocketEvents();

        for (const std::string& message : session_.TakeOutgoing())
        {
            connection_.SendText(message);
        }

        if (session_.TakeSessionRejected())
        {
            EndSession("#Competitive16_ErrorSession");
        }

        Clock::time_point now = Clock::now();

        if (socket_open_ && now >= next_ping_)
        {
            connection_.SendText(EncodePing());
            next_ping_ = now + kPingInterval;
        }

        if (has_session_ && !socket_open_ && !socket_opening_ && now >= next_reconnect_)
        {
            OpenSocket();
        }

        if (session_.phase() != shown_phase_)
        {
            UpdateView();
        }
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

    void CompetitivePage::SignIn()
    {
        if (signing_in_ || has_session_)
        {
            return;
        }

        std::string username = ReadEntry(username_, kUsernameBufferSize);
        std::string password = ReadEntry(password_, kPasswordBufferSize);

        if (!IsValidUsername(username))
        {
            SetStatus("#Competitive16_ErrorUsername");

            return;
        }

        if (!IsValidPassword(password))
        {
            SetStatus("#Competitive16_ErrorPassword");

            return;
        }

        if (!connection_.PostJson(kSignInPath, EncodeSignIn(username, password)))
        {
            return;
        }

        signing_in_ = true;
        password_->SetText("");

        UpdateView();
    }

    void CompetitivePage::SignOut()
    {
        EndSession("#Competitive16_StatusSignedOut");
    }

    void CompetitivePage::StartSession(const std::string& token)
    {
        has_session_ = true;
        session_.SetToken(token);

        OpenSocket();
    }

    void CompetitivePage::EndSession(const char* status_token)
    {
        ClearSessionToken();

        has_session_ = false;
        socket_open_ = false;
        socket_opening_ = false;
        session_.SetToken({});
        connection_.CloseSocket();

        UpdateView();
        SetStatus(status_token);
    }

    void CompetitivePage::OpenSocket()
    {
        socket_opening_ = true;
        connection_.OpenSocket(kSocketPath);
    }

    void CompetitivePage::HandleSignInResult(const HttpResult& result)
    {
        signing_in_ = false;

        if (!result.completed)
        {
            UpdateView();
            SetStatus("#Competitive16_ErrorUnreachable");

            return;
        }

        SignInResponse response = DecodeSignInResponse(result.status, result.body);

        if (!response.ok)
        {
            UpdateView();
            SetStatus(response.error_code == "INVALID_CREDENTIALS" ? "#Competitive16_ErrorCredentials"
                                                                    : "#Competitive16_ErrorServer");

            return;
        }

        // A session that cannot be saved still works until the game closes.
        SaveSessionToken(response.token);
        StartSession(response.token);
        UpdateView();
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

    void CompetitivePage::UpdateView()
    {
        QueuePhase phase = session_.phase();
        bool signed_out = !has_session_;

        shown_phase_ = phase;

        username_label_->SetVisible(signed_out);
        username_->SetVisible(signed_out);
        password_label_->SetVisible(signed_out);
        password_->SetVisible(signed_out);
        sign_in_->SetVisible(signed_out);
        sign_in_->SetEnabled(!signing_in_);
        account_->SetVisible(!signed_out);
        sign_out_->SetVisible(!signed_out);

        if (signing_in_)
        {
            SetStatus("#Competitive16_StatusSigningIn");

            return;
        }

        if (signed_out)
        {
            SetStatus("#Competitive16_StatusSignedOut");

            return;
        }

        if (phase == QueuePhase::Offline || phase == QueuePhase::Authenticating)
        {
            account_->SetText("");
            SetStatus("#Competitive16_StatusConnecting");

            return;
        }

        const std::string& username = session_.player().username;
        std::wstring account = Text("Competitive16_SignedInAs");

        // A username is ASCII by the backend's rule.
        account += L" ";
        account.append(username.begin(), username.end());
        account_->SetText(account.c_str());

        if (phase == QueuePhase::Queued)
        {
            SetStatus("#Competitive16_StatusQueued");
        }
        else if (phase == QueuePhase::Idle)
        {
            SetStatus("#Competitive16_StatusOnline");
        }
        else
        {
            SetStatus("#Competitive16_StatusMatch");
        }
    }

    void CompetitivePage::SetStatus(const char* token)
    {
        status_->SetText(token);
    }
} // namespace competitive16
