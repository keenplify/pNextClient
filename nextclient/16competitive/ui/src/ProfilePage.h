#pragma once

#include <string>
#include <vector>

#include "CompetitiveClient.h"
#include "TabPage.h"

namespace vgui2
{
    class Button;
    class Label;
    class ListPanel;
    class PropertySheet;
    class TextEntry;
} // namespace vgui2

namespace competitive16
{
    class FriendsRail;
    class MatchFoundDialog;
    class ModePage;

    // The server browser's 1.6 Competitive tab: the sign-in and register forms, and the account
    // once signed in. It also owns the tabs of the game modes, which it places right after itself.
    class ProfilePage : public TabPage
    {
        DECLARE_CLASS_SIMPLE(ProfilePage, TabPage);

        // One figure of the profile: its name above its value.
        struct Stat
        {
            vgui2::Label* name{};
            vgui2::Label* value{};
        };

        CompetitiveClient client_;
        vgui2::PropertySheet* tabs_{};
        MatchFoundDialog* match_found_{};

        // Made once the browser has been given to the menu, which the rail lives on.
        FriendsRail* rail_{};

        // Every mode tab ever made; the first shown_modes_ of them are in the sheet. The rest are
        // kept for the next sign-in instead of deleted, since the browser may still point at one.
        std::vector<ModePage*> mode_pages_;
        size_t shown_modes_{};
        int shown_catalog_ = -1;

        bool browser_visible_{};
        bool registering_{};

        // What the controls currently show, to update them only on a change.
        bool view_shown_{};
        bool shown_registering_{};
        CompetitiveClient::SocialStep shown_step_ = CompetitiveClient::SocialStep::None;
        CompetitiveClient::Account shown_account_ = CompetitiveClient::Account::SignedOut;
        std::string shown_username_;
        int shown_figures_ = -1;
        std::wstring shown_status_;

        vgui2::Label* status_{};
        vgui2::Label* username_label_{};
        vgui2::TextEntry* username_{};
        vgui2::Label* email_label_{};
        vgui2::TextEntry* email_{};
        vgui2::Label* password_label_{};
        vgui2::TextEntry* password_{};
        vgui2::Button* submit_{};
        vgui2::Button* switch_form_{};
        vgui2::Button* steam_{};
        vgui2::Button* discord_{};
        vgui2::Button* cancel_{};
        vgui2::Label* account_{};
        vgui2::Button* sign_out_{};
        std::vector<Stat> stats_;
        vgui2::Label* played_modes_label_{};
        vgui2::ListPanel* played_modes_{};
        vgui2::Label* played_maps_label_{};
        vgui2::ListPanel* played_maps_{};
        vgui2::Label* recent_label_{};
        vgui2::ListPanel* recent_{};

    public:
        ProfilePage(vgui2::Panel* parent, vgui2::PropertySheet* tabs);

        void PerformLayout() override;
        void OnCommand(const char* command) override;
        void OnTick() override;

    private:
        MESSAGE_FUNC(OnTextNewLine, "TextNewLine");

        void Submit();
        void SyncModeTabs();
        void FillLists(const Profile& profile);
        void UpdateView();
    };
} // namespace competitive16
