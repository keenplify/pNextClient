#include "ProfilePage.h"

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <iterator>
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
        constexpr int kEmailBufferSize = 256;
        constexpr int kPasswordBufferSize = 130;

        constexpr int kMargin = 16;
        constexpr int kRowHeight = 24;
        constexpr int kRowGap = 8;
        constexpr int kLabelWidth = 100;
        constexpr int kFieldWidth = 220;
        constexpr int kButtonWidth = 130;
        constexpr int kSwitchWidth = 220;
        constexpr int kTabTitleSize = 64;

        constexpr char kModeNameTokenPrefix[] = "Competitive16_Mode_";
        constexpr char kModeTabTokenPrefix[] = "Competitive16_ModeTab_";

        // The profile's figures, in the launcher's order.
        constexpr const char* kStatNames[] = {
            "#Competitive16_Level",  "#Competitive16_Mmr",    "#Competitive16_Wins",
            "#Competitive16_Losses", "#Competitive16_WinRate", "#Competitive16_Kills",
            "#Competitive16_Assists", "#Competitive16_Deaths", "#Competitive16_KillDeath",
        };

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

        // A ratio with the given number of decimals; "-" when there is nothing to divide by.
        std::wstring Ratio(int part, int whole, int scale, int decimals, const wchar_t* suffix)
        {
            if (whole <= 0)
            {
                return L"-";
            }

            wchar_t text[32];

            std::swprintf(text, std::size(text), L"%.*f%ls", decimals, (double)part * scale / whole, suffix);

            return text;
        }

        std::vector<std::wstring> StatValues(const Profile& profile)
        {
            std::wstring level = std::to_wstring(profile.level);

            if (!profile.level_title.empty())
            {
                level += L"  " + Widen(profile.level_title);
            }

            return {
                level,
                std::to_wstring(profile.mmr),
                std::to_wstring(profile.wins),
                std::to_wstring(profile.losses),
                Ratio(profile.wins, profile.wins + profile.losses, 100, 1, L"%"),
                std::to_wstring(profile.kills),
                std::to_wstring(profile.assists),
                std::to_wstring(profile.deaths),
                Ratio(profile.kills, profile.deaths, 1, 2, L""),
            };
        }
    } // namespace

    ProfilePage::ProfilePage(vgui2::Panel* parent, vgui2::PropertySheet* tabs) :
        TabPage(parent, "CompetitiveProfilePage"),
        tabs_(tabs)
    {
        status_ = new vgui2::Label(this, "Status", "");
        username_label_ = new vgui2::Label(this, "UsernameLabel", "#Competitive16_Username");
        username_ = new vgui2::TextEntry(this, "Username");
        email_label_ = new vgui2::Label(this, "EmailLabel", "#Competitive16_Email");
        email_ = new vgui2::TextEntry(this, "Email");
        password_label_ = new vgui2::Label(this, "PasswordLabel", "#Competitive16_Password");
        password_ = new vgui2::TextEntry(this, "Password");
        submit_ = new vgui2::Button(this, "Submit", "#Competitive16_SignIn", this, "Submit");
        switch_form_ = new vgui2::Button(this, "SwitchForm", "#Competitive16_NewAccount", this, "SwitchForm");
        account_ = new vgui2::Label(this, "Account", "");
        sign_out_ = new vgui2::Button(this, "SignOut", "#Competitive16_SignOut", this, "SignOut");

        for (const char* name : kStatNames)
        {
            stats_.push_back(Stat{new vgui2::Label(this, "StatName", name), new vgui2::Label(this, "StatValue", "")});
        }

        username_->SetMaximumCharCount(kUsernameBufferSize - 2);
        email_->SetMaximumCharCount(kEmailBufferSize - 2);
        password_->SetMaximumCharCount(kPasswordBufferSize - 2);
        password_->SetTextHidden(true);

        // Tab walks the fields in order; Enter in any of them submits the form.
        username_->SetTabPosition(1);
        email_->SetTabPosition(2);
        password_->SetTabPosition(3);
        submit_->SetTabPosition(4);
        switch_form_->SetTabPosition(5);

        for (vgui2::TextEntry* entry : {username_, email_, password_})
        {
            entry->SendNewLine(true);
            entry->AddActionSignalTarget(this);
        }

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

        // The forms and the profile share the page; only one of them is visible.
        username_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        username_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
        y += row;

        if (registering_)
        {
            email_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
            email_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
            y += row;
        }

        password_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
        password_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
        y += row;
        submit_->SetBounds(field_x, y, kButtonWidth, kRowHeight);
        y += row;
        switch_form_->SetBounds(field_x, y, kSwitchWidth, kRowHeight);

        account_->SetBounds(kMargin, kMargin, std::max(content_wide - kButtonWidth - kRowGap, 0), kRowHeight);
        sign_out_->SetBounds(wide - kMargin - kButtonWidth, kMargin, kButtonWidth, kRowHeight);

        // The figures stand side by side like the launcher's, each name above its value.
        int count = (int)stats_.size();
        int stats_y = kMargin + row + kRowGap;

        for (int i = 0; i < count; i++)
        {
            int left = kMargin + content_wide * i / count;
            int cell = content_wide * (i + 1) / count - content_wide * i / count;

            stats_[i].name->SetBounds(left, stats_y, cell, kRowHeight);
            stats_[i].value->SetBounds(left, stats_y + kRowHeight, cell, kRowHeight);
        }

        status_->SetBounds(kMargin, tall - kMargin - kRowHeight, content_wide, kRowHeight);
    }

    void ProfilePage::OnCommand(const char* command)
    {
        std::string_view name = command;

        if (name == "Submit")
        {
            Submit();
        }
        else if (name == "SwitchForm")
        {
            registering_ = !registering_;
            UpdateView();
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
        Submit();
    }

    void ProfilePage::Submit()
    {
        std::string username = ReadEntry(username_, kUsernameBufferSize);
        std::string password = ReadEntry(password_, kPasswordBufferSize);
        bool sent = registering_ ? client_.Register(username, ReadEntry(email_, kEmailBufferSize), password)
                                 : client_.SignIn(username, password);

        if (sent)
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
        const Profile& profile = client_.profile();
        bool signed_out = account == CompetitiveClient::Account::SignedOut ||
                          account == CompetitiveClient::Account::SigningIn;
        bool online = account == CompetitiveClient::Account::Online;
        bool has_profile = online && !profile.username.empty();

        // The figures change after a match; their sum stands in for all of them.
        int figures = profile.mmr + profile.level + profile.wins + profile.losses + profile.kills + profile.deaths +
                      profile.assists;

        if (!view_shown_ || account != shown_account_ || registering_ != shown_registering_ ||
            profile.username != shown_username_ || figures != shown_figures_)
        {
            view_shown_ = true;
            shown_account_ = account;
            shown_registering_ = registering_;
            shown_username_ = profile.username;
            shown_figures_ = figures;

            username_label_->SetVisible(signed_out);
            username_->SetVisible(signed_out);
            email_label_->SetVisible(signed_out && registering_);
            email_->SetVisible(signed_out && registering_);
            password_label_->SetVisible(signed_out);
            password_->SetVisible(signed_out);
            submit_->SetVisible(signed_out);
            submit_->SetEnabled(account == CompetitiveClient::Account::SignedOut);
            submit_->SetText(registering_ ? "#Competitive16_CreateAccount" : "#Competitive16_SignIn");
            switch_form_->SetVisible(signed_out);
            switch_form_->SetText(registering_ ? "#Competitive16_HaveAccount" : "#Competitive16_NewAccount");
            account_->SetVisible(online);
            sign_out_->SetVisible(!signed_out);

            std::vector<std::wstring> values = StatValues(profile);

            for (size_t i = 0; i < stats_.size(); i++)
            {
                stats_[i].name->SetVisible(has_profile);
                stats_[i].value->SetVisible(has_profile);
                stats_[i].value->SetText(values[i].c_str());
            }

            if (online)
            {
                std::wstring signed_in = std::wstring(Text("Competitive16_SignedInAs")) + L" " +
                                         Widen(client_.username());

                account_->SetText(signed_in.c_str());
            }

            InvalidateLayout();
        }

        if (client_.status() != shown_status_)
        {
            shown_status_ = client_.status();
            status_->SetText(shown_status_.c_str());
        }
    }
} // namespace competitive16
