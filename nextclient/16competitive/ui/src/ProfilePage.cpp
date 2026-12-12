#include "ProfilePage.h"

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <initializer_list>
#include <iterator>
#include <string_view>
#include <utility>

#include <vgui/IVGui.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Controls.h>
#include <KeyValues.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/ListPanel.h>
#include <vgui_controls/PropertySheet.h>
#include <vgui_controls/TextEntry.h>

#include "FriendsRail.h"
#include "MatchFoundDialog.h"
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
        constexpr int kSectionGap = 14;
        constexpr int kLevelShare = 2;

        // Header, then one row per most-played entry.
        constexpr int kPlayedListHeight = 150;

        constexpr char kResultTokenPrefix[] = "Competitive16_Result_";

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

        // The built-in name of a mode or a result when there is one, else the backend's word.
        std::wstring Named(const char* prefix, const std::string& word)
        {
            std::string token = prefix + word;

            return HasText(token.c_str()) ? std::wstring(Text(token.c_str())) : Widen(word);
        }

        std::wstring Percent(int part, int whole)
        {
            return whole > 0 ? std::to_wstring(part * 100 / whole) + L"%" : std::wstring(L"-");
        }

        vgui2::ListPanel* NewList(vgui2::Panel* parent, const char* name)
        {
            vgui2::ListPanel* list = new vgui2::ListPanel(parent, name);

            list->SetAllowUserModificationOfColumns(false);
            list->SetMultiselectEnabled(false);

            return list;
        }

        void AddColumn(vgui2::ListPanel* list, int index, const char* name, const char* title, int width)
        {
            list->AddColumnHeader(index, name, title, width, vgui2::ListPanel::COLUMN_RESIZEWITHWINDOW);

            // The rows keep the backend's order.
            list->SetColumnSortable(index, false);
        }

        void AddRow(vgui2::ListPanel* list, std::initializer_list<std::pair<const char*, std::wstring>> cells)
        {
            KeyValues* row = new KeyValues("row");

            for (const auto& [name, text] : cells)
            {
                row->SetWString(name, text.c_str());
            }

            list->AddItem(row, 0, false, false);
            row->deleteThis();
        }

        void FillPlayed(vgui2::ListPanel* list, const std::vector<PlayCount>& counts, int total, const char* prefix)
        {
            list->RemoveAll();

            for (const PlayCount& count : counts)
            {
                AddRow(list, {
                                 {"name", prefix != nullptr ? Named(prefix, count.id) : Widen(count.id)},
                                 {"matches", std::to_wstring(count.matches) + L"  (" + Percent(count.matches, total) + L")"},
                                 {"winrate", Percent(count.wins, count.matches)},
                             });
            }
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
        // The dialog belongs to the menu, not the browser, so it shows while the browser is closed.
        vgui2::Panel* menu = parent->GetParent();

        match_found_ = new MatchFoundDialog(menu != nullptr ? menu : parent, client_);
        status_ = new vgui2::Label(this, "Status", "");
        username_label_ = new vgui2::Label(this, "UsernameLabel", "#Competitive16_Username");
        username_ = new vgui2::TextEntry(this, "Username");
        email_label_ = new vgui2::Label(this, "EmailLabel", "#Competitive16_Email");
        email_ = new vgui2::TextEntry(this, "Email");
        password_label_ = new vgui2::Label(this, "PasswordLabel", "#Competitive16_Password");
        password_ = new vgui2::TextEntry(this, "Password");
        submit_ = new vgui2::Button(this, "Submit", "#Competitive16_SignIn", this, "Submit");
        switch_form_ = new vgui2::Button(this, "SwitchForm", "#Competitive16_NewAccount", this, "SwitchForm");
        steam_ = new vgui2::Button(this, "Steam", "#Competitive16_SignInSteam", this, "Steam");
        discord_ = new vgui2::Button(this, "Discord", "#Competitive16_SignInDiscord", this, "Discord");
        cancel_ = new vgui2::Button(this, "Cancel", "#Competitive16_Cancel", this, "Cancel");
        account_ = new vgui2::Label(this, "Account", "");
        sign_out_ = new vgui2::Button(this, "SignOut", "#Competitive16_SignOut", this, "SignOut");

        for (const char* name : kStatNames)
        {
            stats_.push_back(Stat{new vgui2::Label(this, "StatName", name), new vgui2::Label(this, "StatValue", "")});
        }

        played_modes_label_ = new vgui2::Label(this, "PlayedModesLabel", "#Competitive16_PlayedModes");
        played_modes_ = NewList(this, "PlayedModes");
        played_maps_label_ = new vgui2::Label(this, "PlayedMapsLabel", "#Competitive16_PlayedMaps");
        played_maps_ = NewList(this, "PlayedMaps");
        recent_label_ = new vgui2::Label(this, "RecentLabel", "#Competitive16_RecentMatches");
        recent_ = NewList(this, "RecentMatches");

        AddColumn(played_modes_, 0, "name", "#Competitive16_ColumnMode", 160);
        AddColumn(played_modes_, 1, "matches", "#Competitive16_ColumnMatches", 110);
        AddColumn(played_modes_, 2, "winrate", "#Competitive16_WinRate", 80);
        AddColumn(played_maps_, 0, "name", "#Competitive16_ColumnMap", 160);
        AddColumn(played_maps_, 1, "matches", "#Competitive16_ColumnMatches", 110);
        AddColumn(played_maps_, 2, "winrate", "#Competitive16_WinRate", 80);
        AddColumn(recent_, 0, "map", "#Competitive16_ColumnMap", 150);
        AddColumn(recent_, 1, "mode", "#Competitive16_ColumnMode", 130);
        AddColumn(recent_, 2, "result", "#Competitive16_ColumnResult", 80);
        AddColumn(recent_, 3, "score", "#Competitive16_ColumnScore", 80);
        AddColumn(recent_, 4, "kda", "#Competitive16_ColumnKda", 110);
        AddColumn(recent_, 5, "mmr", "#Competitive16_ColumnMmr", 70);
        AddColumn(recent_, 6, "date", "#Competitive16_ColumnDate", 100);
        recent_->SetEmptyListText("#Competitive16_NoMatches");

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
        steam_->SetTabPosition(6);
        discord_->SetTabPosition(7);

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

        // The forms and the profile share the page; only one of them is visible. The rows of the
        // form in use stand one under the other.
        CompetitiveClient::SocialStep step = client_.social_step();
        bool plain = step == CompetitiveClient::SocialStep::None;
        bool wants_email = plain ? registering_ : step == CompetitiveClient::SocialStep::NeedEmail;
        bool wants_password = plain || step == CompetitiveClient::SocialStep::NeedPassword;

        if (plain)
        {
            username_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
            username_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
            y += row;
        }

        if (wants_email)
        {
            email_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
            email_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
            y += row;
        }

        if (wants_password)
        {
            password_label_->SetBounds(kMargin, y, kLabelWidth, kRowHeight);
            password_->SetBounds(field_x, y, kFieldWidth, kRowHeight);
            y += row;
        }

        if (wants_email || wants_password)
        {
            submit_->SetBounds(field_x, y, kButtonWidth, kRowHeight);
            y += row;
        }

        cancel_->SetBounds(field_x, y, kButtonWidth, kRowHeight);
        switch_form_->SetBounds(field_x, y, kSwitchWidth, kRowHeight);
        y += row + kRowGap;
        steam_->SetBounds(field_x, y, kSwitchWidth, kRowHeight);
        y += row;
        discord_->SetBounds(field_x, y, kSwitchWidth, kRowHeight);

        account_->SetBounds(kMargin, kMargin, std::max(content_wide - kButtonWidth - kRowGap, 0), kRowHeight);
        sign_out_->SetBounds(wide - kMargin - kButtonWidth, kMargin, kButtonWidth, kRowHeight);

        // The figures stand side by side like the launcher's, each name above its value.
        int count = (int)stats_.size();
        int stats_y = kMargin + row + kRowGap;

        // The level carries its title, so it gets a wider cell than the plain numbers.
        int shares = count + kLevelShare - 1;
        int share = 0;

        for (int i = 0; i < count; i++)
        {
            int span = i == 0 ? kLevelShare : 1;
            int left = kMargin + content_wide * share / shares;
            int cell = content_wide * (share + span) / shares - content_wide * share / shares;

            stats_[i].name->SetBounds(left, stats_y, cell, kRowHeight);
            stats_[i].value->SetBounds(left, stats_y + kRowHeight, cell, kRowHeight);
            share += span;
        }

        // Below the figures: what was played most, side by side, then the latest matches.
        int status_y = tall - kMargin - kRowHeight;
        int lists_y = stats_y + 2 * kRowHeight + kSectionGap;
        int half = (content_wide - kSectionGap) / 2;
        int right_x = kMargin + half + kSectionGap;
        int played_tall = std::min(kPlayedListHeight, std::max((status_y - lists_y) / 2 - kRowHeight, 0));

        played_modes_label_->SetBounds(kMargin, lists_y, half, kRowHeight);
        played_maps_label_->SetBounds(right_x, lists_y, half, kRowHeight);
        played_modes_->SetBounds(kMargin, lists_y + kRowHeight, half, played_tall);
        played_maps_->SetBounds(right_x, lists_y + kRowHeight, half, played_tall);

        int recent_y = lists_y + kRowHeight + played_tall + kSectionGap;

        recent_label_->SetBounds(kMargin, recent_y, content_wide, kRowHeight);
        recent_->SetBounds(kMargin, recent_y + kRowHeight, content_wide,
            std::max(status_y - kRowGap - recent_y - kRowHeight, 0));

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
        else if (name == "Steam" || name == "Discord")
        {
            client_.SignInWith(name == "Steam" ? "steam" : "discord");
        }
        else if (name == "Cancel")
        {
            client_.CancelSocial();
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
        match_found_->Update();

        if (shown_catalog_ != client_.catalog_revision())
        {
            SyncModeTabs();
        }

        // The browser opens on this tab each time it is shown.
        vgui2::Panel* browser = tabs_->GetParent();
        vgui2::Panel* menu = browser != nullptr ? browser->GetParent() : nullptr;

        // The browser is made before it is given to the menu, so what lives on the menu waits for it.
        if (menu != nullptr)
        {
            if (rail_ == nullptr)
            {
                rail_ = new FriendsRail(menu, client_);
            }

            if (match_found_->GetParent() != menu)
            {
                match_found_->SetParent(menu);
            }

            rail_->Update();
        }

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
        CompetitiveClient::SocialStep step = client_.social_step();
        bool sent = false;

        if (step == CompetitiveClient::SocialStep::NeedEmail)
        {
            client_.SubmitSocialEmail(ReadEntry(email_, kEmailBufferSize));
        }
        else if (step == CompetitiveClient::SocialStep::NeedPassword)
        {
            sent = client_.SubmitSocialPassword(password);
        }
        else if (step == CompetitiveClient::SocialStep::None)
        {
            sent = registering_ ? client_.Register(username, ReadEntry(email_, kEmailBufferSize), password)
                                : client_.SignIn(username, password);
        }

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

    void ProfilePage::FillLists(const Profile& profile)
    {
        int total = profile.wins + profile.losses;

        for (const PlayCount& count : profile.played_modes)
        {
            total = std::max(total, count.matches);
        }

        int played = 0;

        for (const PlayCount& count : profile.played_modes)
        {
            played += count.matches;
        }

        // The modes add up to every finished match when the list was not cut short.
        total = std::max(total, played);

        FillPlayed(played_modes_, profile.played_modes, total, kModeNameTokenPrefix);
        FillPlayed(played_maps_, profile.played_maps, total, nullptr);

        recent_->RemoveAll();

        for (const RecentMatch& match : profile.recent_matches)
        {
            std::wstring change = match.mmr_change > 0 ? L"+" + std::to_wstring(match.mmr_change)
                                                         : std::to_wstring(match.mmr_change);

            AddRow(recent_, {
                                {"map", Widen(match.map_id)},
                                {"mode", Named(kModeNameTokenPrefix, match.mode)},
                                {"result", Named(kResultTokenPrefix, match.result)},
                                {"score", Widen(match.score)},
                                {"kda", std::to_wstring(match.kills) + L" / " + std::to_wstring(match.deaths) + L" / " +
                                            std::to_wstring(match.assists)},
                                {"mmr", change},
                                {"date", Widen(match.date)},
                            });
        }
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
                      profile.assists + (int)profile.recent_matches.size();

        CompetitiveClient::SocialStep step = client_.social_step();
        bool plain = step == CompetitiveClient::SocialStep::None;
        bool wants_email = plain ? registering_ : step == CompetitiveClient::SocialStep::NeedEmail;
        bool wants_password = plain || step == CompetitiveClient::SocialStep::NeedPassword;

        if (!view_shown_ || account != shown_account_ || registering_ != shown_registering_ || step != shown_step_ ||
            profile.username != shown_username_ || figures != shown_figures_)
        {
            view_shown_ = true;
            shown_account_ = account;
            shown_registering_ = registering_;
            shown_step_ = step;
            shown_username_ = profile.username;
            shown_figures_ = figures;

            username_label_->SetVisible(signed_out && plain);
            username_->SetVisible(signed_out && plain);
            email_label_->SetVisible(signed_out && wants_email);
            email_->SetVisible(signed_out && wants_email);
            password_label_->SetVisible(signed_out && wants_password);
            password_->SetVisible(signed_out && wants_password);
            submit_->SetVisible(signed_out && (wants_email || wants_password));
            submit_->SetEnabled(account == CompetitiveClient::Account::SignedOut);
            submit_->SetText(!plain ? "#Competitive16_Continue"
                             : registering_ ? "#Competitive16_CreateAccount"
                                            : "#Competitive16_SignIn");
            switch_form_->SetVisible(signed_out && plain);
            steam_->SetVisible(signed_out && plain);
            discord_->SetVisible(signed_out && plain);
            cancel_->SetVisible(signed_out && !plain);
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

            for (vgui2::Panel* panel : std::initializer_list<vgui2::Panel*>{played_modes_label_, played_modes_,
                     played_maps_label_, played_maps_, recent_label_, recent_})
            {
                panel->SetVisible(has_profile);
            }

            FillLists(profile);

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
