#include "ProfilePage.h"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>

#include <vgui/IVGui.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/PropertySheet.h>
#include <vgui_controls/TextEntry.h>

#include "ModePage.h"
#include "strings.h"

namespace competitive16
{
    namespace
    {
        constexpr int kTickIntervalMs = 100;

        // One more than the backend's limits, so that an overlong entry is seen and refused.
        constexpr int kUsernameBufferSize = 34;
        constexpr int kPasswordBufferSize = 130;

        constexpr int kMargin = 16;
        constexpr int kRowHeight = 24;
        constexpr int kRowGap = 8;
        constexpr int kLabelWidth = 100;
        constexpr int kFieldWidth = 220;
        constexpr int kButtonWidth = 110;
        constexpr int kTabTitleSize = 64;

        constexpr char kModeNameTokenPrefix[] = "Competitive16_Mode_";
        constexpr char kModeTabTokenPrefix[] = "Competitive16_ModeTab_";

        // The titles of the browser's own tabs by page name. Moving a tab means adding it again,
        // and the sheet only hands back a title in the system code page.
        constexpr std::pair<std::string_view, const char*> kBrowserTabTitles[] = {
            {"InternetGames", "#ServerBrowser_InternetTab"},
            {"FavoriteGames", "#ServerBrowser_FavoritesTab"},
            {"HistoryGames", "#ServerBrowser_HistoryTab"},
            {"LanGames", "#ServerBrowser_LanTab"},
            {"FriendsGames", "#ServerBrowser_FriendsTab"},
        };

        std::string ReadEntry(vgui2::TextEntry* entry, int buffer_size)
        {
            std::string text(buffer_size, '\0');

            entry->GetText(text.data(), buffer_size);
            text.resize(text.find('\0'));

            return text;
        }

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
    } // namespace

    ProfilePage::ProfilePage(vgui2::Panel* parent, vgui2::PropertySheet* tabs) :
        TabPage(parent, "CompetitiveProfilePage"),
        tabs_(tabs)
    {
        status_ = new vgui2::Label(this, "Status", "");
        username_label_ = new vgui2::Label(this, "UsernameLabel", "#Competitive16_Username");
        username_ = new vgui2::TextEntry(this, "Username");
        password_label_ = new vgui2::Label(this, "PasswordLabel", "#Competitive16_Password");
        password_ = new vgui2::TextEntry(this, "Password");
        sign_in_ = new vgui2::Button(this, "SignIn", "#Competitive16_SignIn", this, "SignIn");
        account_ = new vgui2::Label(this, "Account", "");
        level_label_ = new vgui2::Label(this, "LevelLabel", "#Competitive16_Level");
        level_ = new vgui2::Label(this, "Level", "");
        mmr_label_ = new vgui2::Label(this, "MmrLabel", "#Competitive16_Mmr");
        mmr_ = new vgui2::Label(this, "Mmr", "");
        sign_out_ = new vgui2::Button(this, "SignOut", "#Competitive16_SignOut", this, "SignOut");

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

        vgui2::ivgui()->AddTickSignal(GetVPanel(), kTickIntervalMs);

        UpdateView();
    }

    void ProfilePage::PerformLayout()
    {
        BaseClass::PerformLayout();

        int wide, tall;
        GetSize(wide, tall);

        int row = kRowHeight + kRowGap;
        int content_wide = wide - 2 * kMargin;
        int field_x = kMargin + kLabelWidth;
        int y = kMargin;

        // The sign-in form and the profile share the page; only one is visible.
        username_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        username_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
        account_->SetBounds(kMargin, y, content_wide, kRowHeight);
        y += row;
        password_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        password_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
        level_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        level_->SetBounds(field_x, y, content_wide - kLabelWidth, kRowHeight);
        y += row;
        sign_in_->SetBounds(field_x, y, kButtonWidth, kRowHeight);
        mmr_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        mmr_->SetBounds(field_x, y, content_wide - kLabelWidth, kRowHeight);
        y += row + kRowGap;
        sign_out_->SetBounds(kMargin, y, kButtonWidth, kRowHeight);

        status_->SetBounds(kMargin, tall - kMargin - kRowHeight, content_wide, kRowHeight);
    }

    void ProfilePage::OnCommand(const char* command)
    {
        std::string_view name = command;

        if (name == "SignIn")
        {
            SignIn();
        }
        else if (name == "SignOut")
        {
            client_.SignOut();
        }
        else
        {
            BaseClass::OnCommand(command);
        }
    }

    void ProfilePage::OnTick()
    {
        client_.Tick();

        if (shown_catalog_ != client_.catalog_revision())
        {
            SyncModeTabs();
        }

        // The browser opens on this tab each time it is shown.
        vgui2::Panel* browser = tabs_->GetParent();
        bool visible = browser != nullptr && browser->IsVisible();

        if (visible && !browser_visible_)
        {
            tabs_->SetActivePage(this);
        }

        browser_visible_ = visible;

        UpdateView();
    }

    void ProfilePage::OnTextNewLine()
    {
        SignIn();
    }

    void ProfilePage::SignIn()
    {
        if (client_.SignIn(ReadEntry(username_, kUsernameBufferSize), ReadEntry(password_, kPasswordBufferSize)))
        {
            password_->SetText("");
        }
    }

    // Puts one tab per mode right after this one. The sheet can only append, so the browser's own
    // tabs are taken out and added again behind the modes.
    void ProfilePage::SyncModeTabs()
    {
        const std::vector<QueueMode>& modes = client_.modes();

        shown_catalog_ = client_.catalog_revision();

        if (modes.empty() && shown_modes_ == 0)
        {
            return;
        }

        struct BrowserTab
        {
            vgui2::Panel* page;
            std::string title;
        };

        std::vector<BrowserTab> browser_tabs;
        vgui2::Panel* active = tabs_->GetActivePage();
        bool active_is_browser_tab = false;

        for (int i = 0; i < tabs_->GetNumPages(); i++)
        {
            vgui2::Panel* page = tabs_->GetPage(i);

            if (page == this || std::find(mode_pages_.begin(), mode_pages_.end(), page) != mode_pages_.end())
            {
                continue;
            }

            char title[kTabTitleSize]{};

            tabs_->GetTabTitle(i, title, sizeof(title));

            for (const auto& [name, token] : kBrowserTabTitles)
            {
                if (name == page->GetName())
                {
                    std::snprintf(title, sizeof(title), "%s", token);
                }
            }

            active_is_browser_tab = active_is_browser_tab || page == active;
            browser_tabs.push_back(BrowserTab{page, title});
        }

        // This tab stays in the sheet throughout, so the sheet always has an active page.
        tabs_->SetActivePage(this);

        for (const BrowserTab& tab : browser_tabs)
        {
            tabs_->RemovePage(tab.page);
        }

        for (size_t i = 0; i < shown_modes_; i++)
        {
            tabs_->RemovePage(mode_pages_[i]);
            mode_pages_[i]->SetParent(this);
            mode_pages_[i]->SetVisible(false);
        }

        shown_modes_ = modes.size();

        for (size_t i = 0; i < modes.size(); i++)
        {
            if (i == mode_pages_.size())
            {
                mode_pages_.push_back(new ModePage(this, client_));
                mode_pages_.back()->SetVisible(false);
            }

            std::string token = kModeTabTokenPrefix + std::to_string(i);

            SetText(token.c_str(), ModeName(modes[i]));
            mode_pages_[i]->SetMode(i);
            tabs_->AddPage(mode_pages_[i], ("#" + token).c_str());
        }

        for (const BrowserTab& tab : browser_tabs)
        {
            tabs_->AddPage(tab.page, tab.title.c_str());
        }

        tabs_->SetActivePage(active_is_browser_tab ? active : this);
    }

    void ProfilePage::UpdateView()
    {
        CompetitiveClient::Account account = client_.account();
        bool signed_out = account == CompetitiveClient::Account::SignedOut ||
                          account == CompetitiveClient::Account::SigningIn;
        bool online = account == CompetitiveClient::Account::Online && !client_.profile().username.empty();

        if (account != shown_account_ || client_.profile().username != std::string(shown_profile_.begin(), shown_profile_.end()))
        {
            const Profile& profile = client_.profile();

            shown_account_ = account;
            shown_profile_ = Widen(profile.username);

            username_label_->SetVisible(signed_out);
            username_->SetVisible(signed_out);
            password_label_->SetVisible(signed_out);
            password_->SetVisible(signed_out);
            sign_in_->SetVisible(signed_out);
            sign_in_->SetEnabled(account == CompetitiveClient::Account::SignedOut);
            account_->SetVisible(online);
            level_label_->SetVisible(online);
            level_->SetVisible(online);
            mmr_label_->SetVisible(online);
            mmr_->SetVisible(online);
            sign_out_->SetVisible(!signed_out);

            if (online)
            {
                std::wstring signed_in = std::wstring(Text("Competitive16_SignedInAs")) + L" " + shown_profile_;
                std::wstring level = std::to_wstring(profile.level);

                if (!profile.level_title.empty())
                {
                    level += L"  -  " + Widen(profile.level_title);
                }

                account_->SetText(signed_in.c_str());
                level_->SetText(level.c_str());
                mmr_->SetText(std::to_wstring(profile.mmr).c_str());
            }
        }

        if (client_.status() != shown_status_)
        {
            shown_status_ = client_.status();
            status_->SetText(shown_status_.c_str());
        }
    }
} // namespace competitive16
