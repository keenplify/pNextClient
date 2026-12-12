#pragma once

#include <string>
#include <vector>

#include "CompetitiveClient.h"
#include "TabPage.h"

namespace vgui2
{
    class Button;
    class Label;
    class PropertySheet;
    class TextEntry;
} // namespace vgui2

namespace competitive16
{
    class ModePage;

    // The server browser's 1.6 Competitive tab: the sign-in form, and the account once signed in.
    // It also owns the tabs of the game modes, which it places right after itself.
    class ProfilePage : public TabPage
    {
        DECLARE_CLASS_SIMPLE(ProfilePage, TabPage);

        CompetitiveClient client_;
        vgui2::PropertySheet* tabs_{};

        // Every mode tab ever made; the first shown_modes_ of them are in the sheet. The rest are
        // kept for the next sign-in instead of deleted, since the browser may still point at one.
        std::vector<ModePage*> mode_pages_;
        size_t shown_modes_{};
        int shown_catalog_ = -1;

        bool browser_visible_{};
        CompetitiveClient::Account shown_account_ = CompetitiveClient::Account::SignedOut;
        std::wstring shown_status_;
        std::wstring shown_profile_;

        vgui2::Label* status_{};
        vgui2::Label* username_label_{};
        vgui2::TextEntry* username_{};
        vgui2::Label* password_label_{};
        vgui2::TextEntry* password_{};
        vgui2::Button* sign_in_{};
        vgui2::Label* account_{};
        vgui2::Label* level_label_{};
        vgui2::Label* level_{};
        vgui2::Label* mmr_label_{};
        vgui2::Label* mmr_{};
        vgui2::Button* sign_out_{};

    public:
        ProfilePage(vgui2::Panel* parent, vgui2::PropertySheet* tabs);

        void PerformLayout() override;
        void OnCommand(const char* command) override;
        void OnTick() override;

    private:
        MESSAGE_FUNC(OnTextNewLine, "TextNewLine");

        void SignIn();
        void SyncModeTabs();
        void UpdateView();
    };
} // namespace competitive16
