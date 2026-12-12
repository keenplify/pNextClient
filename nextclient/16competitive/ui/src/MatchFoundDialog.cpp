#include "MatchFoundDialog.h"

#include <string_view>

#include <vgui/ISurfaceNext.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Label.h>

#include "CompetitiveClient.h"
#include "MapTile.h"
#include "strings.h"

namespace competitive16
{
    namespace
    {
        constexpr int kWidth = 380;
        constexpr int kHeight = 372;
        constexpr int kMargin = 16;
        constexpr int kTitleHeight = 32;
        constexpr int kMapHeight = 180;
        constexpr int kRowHeight = 22;
        constexpr int kRowGap = 6;
        constexpr int kButtonHeight = 32;
        constexpr int kButtonGap = 8;
        constexpr int kSecondsPerMinute = 60;

        constexpr char kModeNameTokenPrefix[] = "Competitive16_Mode_";

        // The stock sound the server browser plays when a watched server has a free slot.
        constexpr char kFoundSound[] = "servers/game_ready.wav";

        std::wstring Widen(std::string_view text)
        {
            return std::wstring(text.begin(), text.end());
        }

        std::wstring TwoDigits(int value)
        {
            return (value < 10 ? L"0" : L"") + std::to_wstring(value);
        }
    } // namespace

    MatchFoundDialog::MatchFoundDialog(vgui2::Panel* parent, CompetitiveClient& client) :
        Frame(parent, "CompetitiveMatchFound"),
        client_(client)
    {
        mode_ = new vgui2::Label(this, "Mode", "");
        progress_ = new vgui2::Label(this, "Progress", "");
        time_ = new vgui2::Label(this, "Time", "");
        accept_ = new vgui2::Button(this, "Accept", "#Competitive16_Accept", this, "Accept");
        decline_ = new vgui2::Button(this, "Decline", "#Competitive16_Decline", this, "Decline");

        for (vgui2::Label* label : {mode_, progress_, time_})
        {
            label->SetContentAlignment(vgui2::Label::a_center);
        }

        // The answer is given with the two buttons; there is nothing else to close.
        SetTitle("#Competitive16_MatchFound", true);
        SetSizeable(false);
        SetCloseButtonVisible(false);
        SetMenuButtonVisible(false);
        SetMinimizeButtonVisible(false);
        SetMaximizeButtonVisible(false);
        SetDeleteSelfOnClose(false);
        SetSize(kWidth, kHeight);
        SetVisible(false);
    }

    void MatchFoundDialog::Update()
    {
        if (client_.phase() != QueuePhase::ReadyCheck)
        {
            if (!shown_match_.empty())
            {
                shown_match_.clear();
                SetVisible(false);
            }

            return;
        }

        if (client_.match().match_id != shown_match_)
        {
            Open();
        }

        const ReadyCheck& ready = client_.ready();
        bool accepted = client_.has_accepted();
        int seconds = client_.ready_seconds_left();
        std::wstring progress = std::to_wstring(ready.accepted_player_ids.size()) + L" / " +
                                std::to_wstring(ready.players_required) + L" " + Text("Competitive16_PlayersAccepted");
        std::wstring time = accepted ? std::wstring(Text("Competitive16_WaitingForPlayers")) : std::wstring();

        if (!accepted && seconds >= 0)
        {
            time = std::wstring(Text("Competitive16_TimeToAccept")) + L" " + std::to_wstring(seconds / kSecondsPerMinute) +
                   L":" + TwoDigits(seconds % kSecondsPerMinute);
        }

        if (progress != shown_progress_)
        {
            shown_progress_ = progress;
            progress_->SetText(progress.c_str());
        }

        if (time != shown_time_)
        {
            shown_time_ = time;
            time_->SetText(time.c_str());
        }

        accept_->SetVisible(!accepted);
        decline_->SetVisible(!accepted);
    }

    void MatchFoundDialog::PerformLayout()
    {
        BaseClass::PerformLayout();

        int content_wide = kWidth - 2 * kMargin;
        int y = kTitleHeight;

        if (map_ != nullptr)
        {
            map_->SetBounds(kMargin, y, content_wide, kMapHeight);
        }

        y += kMapHeight + kRowGap;

        for (vgui2::Label* label : {mode_, progress_, time_})
        {
            label->SetBounds(kMargin, y, content_wide, kRowHeight);
            y += kRowHeight + kRowGap;
        }

        int button_wide = (content_wide - kButtonGap) / 2;
        int button_y = kHeight - kMargin - kButtonHeight;

        accept_->SetBounds(kMargin, button_y, button_wide, kButtonHeight);
        decline_->SetBounds(kMargin + button_wide + kButtonGap, button_y, button_wide, kButtonHeight);
    }

    void MatchFoundDialog::OnCommand(const char* command)
    {
        std::string_view name = command;

        if (name == "Accept")
        {
            client_.RespondReady(true);
        }
        else if (name == "Decline")
        {
            client_.RespondReady(false);
        }
        else
        {
            BaseClass::OnCommand(command);
        }
    }

    void MatchFoundDialog::Open()
    {
        const MatchFound& match = client_.match();
        std::string token = kModeNameTokenPrefix + match.mode;

        shown_match_ = match.match_id;

        if (map_ != nullptr)
        {
            map_->MarkForDeletion();
        }

        map_ = new MapTile(this, "Map", client_, client_.FindMap(match.map_id));
        map_->set_selectable(false);
        mode_->SetText(HasText(token.c_str()) ? Text(token.c_str()) : Widen(match.mode).c_str());

        InvalidateLayout();
        MoveToCenterOfScreen();
        Activate();

        vgui2::surface()->PlaySound(kFoundSound);
    }
} // namespace competitive16
