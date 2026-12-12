#include "MatchFoundDialog.h"

#include <algorithm>
#include <string_view>

#include <vgui/IScheme.h>
#include <vgui/ISurfaceNext.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Label.h>

#include "CompetitiveClient.h"
#include "MapTile.h"
#include "game_window.h"
#include "strings.h"

namespace competitive16
{
    namespace
    {
        constexpr int kMaxMapWidth = 720;
        constexpr int kMapWidthPercent = 50;

        // The pictures are 16:9.
        constexpr int kMapAspectWide = 16;
        constexpr int kMapAspectTall = 9;
        constexpr int kHeadingHeight = 56;
        constexpr int kRowHeight = 30;
        constexpr int kRowGap = 8;
        constexpr int kButtonHeight = 44;
        constexpr int kButtonGap = 12;
        constexpr int kBackdropAlpha = 225;
        constexpr int kSecondsPerMinute = 60;

        constexpr char kModeNameTokenPrefix[] = "Competitive16_Mode_";

        // The stock sound the server browser plays when a watched server has a free slot.
        constexpr char kFoundSound[] = "servers/game_ready.wav";

#ifdef COMPETITIVE16_PREVIEW_MATCH_FOUND
        constexpr char kPreviewMatch[] = "preview";
        constexpr char kPreviewMap[] = "de_dust2";
        constexpr int kPreviewDelaySeconds = 5;
        constexpr int kPreviewSeconds = 20;
        constexpr int kPreviewAccepted = 3;
        constexpr int kPreviewRequired = 10;
#endif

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
        heading_ = new vgui2::Label(this, "Heading", "#Competitive16_MatchFoundHeading");
        mode_ = new vgui2::Label(this, "Mode", "");
        progress_ = new vgui2::Label(this, "Progress", "");
        time_ = new vgui2::Label(this, "Time", "");
        accept_ = new vgui2::Button(this, "Accept", "#Competitive16_Accept", this, "Accept");
        decline_ = new vgui2::Button(this, "Decline", "#Competitive16_Decline", this, "Decline");

        for (vgui2::Label* label : {heading_, mode_, progress_, time_})
        {
            label->SetContentAlignment(vgui2::Label::a_center);
        }

        accept_->SetContentAlignment(vgui2::Label::a_center);
        decline_->SetContentAlignment(vgui2::Label::a_center);

        // The answer is given with the two buttons; there is nothing else to close or move.
        SetTitleBarVisible(false);
        SetMoveable(false);
        SetSizeable(false);
        SetCloseButtonVisible(false);
        SetMenuButtonVisible(false);
        SetMinimizeButtonVisible(false);
        SetMaximizeButtonVisible(false);
        SetDeleteSelfOnClose(false);
        SetVisible(false);
    }

    void MatchFoundDialog::Update()
    {
        View view = CurrentView();

        if (view.match_id.empty())
        {
            if (!shown_match_.empty())
            {
                shown_match_.clear();
                SetVisible(false);
            }

            return;
        }

        if (view.match_id != shown_match_)
        {
            Open(view);
        }

        std::wstring progress = std::to_wstring(view.accepted) + L" / " + std::to_wstring(view.required) + L" " +
                                Text("Competitive16_PlayersAccepted");
        std::wstring time = view.answered ? std::wstring(Text("Competitive16_WaitingForPlayers")) : std::wstring();

        if (!view.answered && view.seconds >= 0)
        {
            time = std::wstring(Text("Competitive16_TimeToAccept")) + L" " +
                   std::to_wstring(view.seconds / kSecondsPerMinute) + L":" + TwoDigits(view.seconds % kSecondsPerMinute);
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

        accept_->SetVisible(!view.answered);
        decline_->SetVisible(!view.answered);
        decline_->SetEnabled(view.can_decline);
    }

    void MatchFoundDialog::ApplySchemeSettings(vgui2::IScheme* scheme)
    {
        BaseClass::ApplySchemeSettings(scheme);

        vgui2::HFont heading_font = scheme->GetFont("CreditsFont");
        vgui2::HFont text_font = scheme->GetFont("DefaultLarge");

        if (heading_font != 0)
        {
            heading_->SetFont(heading_font);
        }

        for (vgui2::Label* label : {mode_, progress_, time_})
        {
            if (text_font != 0)
            {
                label->SetFont(text_font);
            }

            label->SetFgColor(Color(255, 255, 255, 255));
        }

        heading_->SetFgColor(Color(255, 255, 255, 255));
    }

    void MatchFoundDialog::PerformLayout()
    {
        BaseClass::PerformLayout();

        int wide, tall;
        GetSize(wide, tall);

        int map_wide = std::min(wide * kMapWidthPercent / 100, kMaxMapWidth);
        int map_tall = map_wide * kMapAspectTall / kMapAspectWide;
        int content_tall = kHeadingHeight + kRowGap + map_tall + 3 * (kRowGap + kRowHeight) + 2 * kRowGap + kButtonHeight;
        int x = (wide - map_wide) / 2;
        int y = std::max((tall - content_tall) / 2, 0);

        heading_->SetBounds(0, y, wide, kHeadingHeight);
        y += kHeadingHeight + kRowGap;

        if (map_ != nullptr)
        {
            map_->SetBounds(x, y, map_wide, map_tall);
        }

        y += map_tall + kRowGap;

        for (vgui2::Label* label : {mode_, progress_, time_})
        {
            label->SetBounds(0, y, wide, kRowHeight);
            y += kRowHeight + kRowGap;
        }

        int button_wide = (map_wide - kButtonGap) / 2;

        y += kRowGap;
        accept_->SetBounds(x, y, button_wide, kButtonHeight);
        decline_->SetBounds(x + button_wide + kButtonGap, y, button_wide, kButtonHeight);
    }

    void MatchFoundDialog::PaintBackground()
    {
        int wide, tall;
        GetSize(wide, tall);

        vgui2::surface()->DrawSetColor(0, 0, 0, kBackdropAlpha);
        vgui2::surface()->DrawFilledRect(0, 0, wide, tall);
    }

    void MatchFoundDialog::OnCommand(const char* command)
    {
        std::string_view name = command;
        bool accept = name == "Accept";

        if (!accept && name != "Decline")
        {
            BaseClass::OnCommand(command);

            return;
        }

#ifdef COMPETITIVE16_PREVIEW_MATCH_FOUND
        if (shown_match_ == kPreviewMatch)
        {
            preview_accepted_ = accept;
            preview_closed_ = !accept;

            // Declining a real match leaves the queue, so the preview does too.
            if (!accept)
            {
                client_.CancelSearch();
            }

            return;
        }
#endif

        client_.RespondReady(accept);
    }

    MatchFoundDialog::View MatchFoundDialog::CurrentView()
    {
        View view;

        // The desktop app shows its own screen when it is open.
        if (client_.phase() == QueuePhase::ReadyCheck && !client_.launcher_handles_match())
        {
            const MatchFound& match = client_.match();
            const ReadyCheck& ready = client_.ready();

            view.match_id = match.match_id;
            view.map_id = match.map_id;
            view.mode = match.mode;
            view.accepted = (int)ready.accepted_player_ids.size();
            view.required = ready.players_required;
            view.seconds = client_.ready_seconds_left();
            view.answered = client_.has_accepted();
            view.can_decline = client_.can_decline();
        }

#ifdef COMPETITIVE16_PREVIEW_MATCH_FOUND
        bool searching = client_.phase() == QueuePhase::Queued && !client_.launcher_handles_match();
        auto now = std::chrono::steady_clock::now();

        if (searching && !searching_)
        {
            search_started_ = now;
            preview_closed_ = false;
            preview_accepted_ = false;
        }

        searching_ = searching;

        int elapsed = (int)std::chrono::duration_cast<std::chrono::seconds>(now - search_started_).count();
        int left = kPreviewDelaySeconds + kPreviewSeconds - elapsed;
        int mode_index = client_.queued_mode();

        if (searching && !preview_closed_ && elapsed >= kPreviewDelaySeconds && left > 0 && mode_index >= 0 &&
            mode_index < (int)client_.modes().size())
        {
            view.match_id = kPreviewMatch;
            view.map_id = kPreviewMap;
            view.mode = client_.modes()[mode_index].id;
            view.accepted = kPreviewAccepted + (preview_accepted_ ? 1 : 0);
            view.required = kPreviewRequired;
            view.seconds = left;
            view.answered = preview_accepted_;
        }
#endif

        return view;
    }

    void MatchFoundDialog::Open(const View& view)
    {
        std::string token = kModeNameTokenPrefix + view.mode;
        int screen_wide, screen_tall;

        shown_match_ = view.match_id;

        if (map_ != nullptr)
        {
            map_->MarkForDeletion();
        }

        map_ = new MapTile(this, "Map", client_, client_.FindMap(view.map_id));
        map_->set_selectable(false);
        mode_->SetText(HasText(token.c_str()) ? Text(token.c_str()) : Widen(view.mode).c_str());

        vgui2::surface()->GetScreenSize(screen_wide, screen_tall);
        SetBounds(0, 0, screen_wide, screen_tall);
        InvalidateLayout();
        Activate();

        // The player may be in another program while the search runs.
        BringGameWindowToFront();
        vgui2::surface()->PlaySound(kFoundSound);
    }
} // namespace competitive16
