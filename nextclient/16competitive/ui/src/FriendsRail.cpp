#include "FriendsRail.h"

#include <algorithm>
#include <utility>

#include <vgui/IInputInternal.h>
#include <vgui/IScheme.h>
#include <vgui/ISurfaceNext.h>
#include <vgui/MouseCode.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/TextEntry.h>

#include "CompetitiveClient.h"
#include "local_previews.h"
#include "strings.h"

namespace competitive16
{
    namespace
    {
        constexpr int kWidth = 264;
        constexpr int kCollapsedWidth = 30;
        constexpr int kPadding = 10;
        constexpr int kHeaderHeight = 36;
        constexpr int kSearchLabelHeight = 20;
        constexpr int kSearchHeight = 24;
        constexpr int kNoticeHeight = 26;
        constexpr int kSectionHeight = 26;
        constexpr int kRowHeight = 34;
        constexpr int kRankSize = 26;
        constexpr int kPresenceSize = 6;
        constexpr int kButtonHeight = 20;
        constexpr int kButtonPadding = 7;
        constexpr int kButtonGap = 4;
        constexpr int kGap = 6;
        constexpr int kWheelRows = 2;

        // The sheet's layout: one picture per level, left to right, top to bottom.
        constexpr int kRankColumns = 8;
        constexpr int kRankCell = 32;
        constexpr int kSheetMaxSide = 512;

        // One more than the backend's limit, so that an overlong entry is seen and refused.
        constexpr int kSearchBufferSize = 34;
        constexpr int kMaxSearchLength = 32;

        // A middle dot between a heading and its count, as in the launcher.
        constexpr wchar_t kSeparator[] = L" \u00B7 ";

        // A stock sound, for an invitation that arrives.
        constexpr char kInvitationSound[] = "buttons/blip1.wav";

        std::wstring Widen(const std::string& text)
        {
            return std::wstring(text.begin(), text.end());
        }

        std::wstring Counted(const char* token, size_t count)
        {
            return std::wstring(Text(token)) + kSeparator + std::to_wstring(count);
        }

        const char* Label(int command_index)
        {
            // In the order of FriendsRail::Command.
            constexpr const char* kLabels[] = {
                "",
                "",
                "Competitive16_RailAccept",
                "Competitive16_RailDecline",
                "Competitive16_RailLeave",
                "Competitive16_RailAccept",
                "Competitive16_RailDecline",
                "Competitive16_RailInvite",
                "Competitive16_RailAdd",
                "Competitive16_RailRemove",
                "Competitive16_RailConfirmRemove",
                "Competitive16_RailBack",
            };

            return kLabels[command_index];
        }
    } // namespace

    FriendsRail::FriendsRail(vgui2::Panel* parent, CompetitiveClient& client) :
        BaseClass(parent, "CompetitiveFriendsRail"),
        client_(client)
    {
        rank_textures_.fill(-1);

        search_ = new vgui2::TextEntry(this, "Search");
        search_->SetMaximumCharCount(kMaxSearchLength);
        search_->SendNewLine(true);
        search_->AddActionSignalTarget(this);

        SetPaintBackgroundEnabled(false);
        SetMouseInputEnabled(true);
        SetVisible(false);
    }

    FriendsRail::~FriendsRail()
    {
        for (int texture : rank_textures_)
        {
            if (texture != -1)
            {
                vgui2::surface()->DeleteTextureByID(texture);
            }
        }
    }

    void FriendsRail::Update()
    {
        bool online = client_.account() == CompetitiveClient::Account::Online;

        if (online != IsVisible())
        {
            SetVisible(online);

            if (online)
            {
                MoveToFront();
            }
        }

        if (!online)
        {
            return;
        }

        if (shown_revision_ != client_.rail_revision())
        {
            Rebuild();
        }

        vgui2::Panel* parent = GetParent();
        int parent_wide, parent_tall;

        parent->GetSize(parent_wide, parent_tall);

        int wide = collapsed_ ? kCollapsedWidth : kWidth;

        SetBounds(parent_wide - wide, 0, wide, parent_tall);
        search_->SetVisible(!collapsed_);
        search_->SetBounds(kPadding, kHeaderHeight + kSearchLabelHeight, kWidth - 2 * kPadding, kSearchHeight);
    }

    void FriendsRail::ApplySchemeSettings(vgui2::IScheme* scheme)
    {
        BaseClass::ApplySchemeSettings(scheme);

        font_ = scheme->GetFont("Default", IsProportional());
        small_font_ = scheme->GetFont("DefaultSmall", IsProportional());

        if (small_font_ == 0)
        {
            small_font_ = font_;
        }
    }

    void FriendsRail::Rebuild()
    {
        const Party& party = client_.party();
        const FriendList& friends = client_.friends();
        const std::string& self = client_.player_id();
        std::vector<Row> rows;

        auto section = [&rows](std::wstring text) -> Row& {
            Row row;

            row.is_section = true;
            row.text = std::move(text);

            return rows.emplace_back(std::move(row));
        };

        auto in_party = [&party](const std::string& id) {
            return std::any_of(party.members.begin(), party.members.end(),
                [&id](const PartyMember& member) { return member.id == id; });
        };

        bool can_invite = party.members.size() < kMaxPartySize;

        if (!client_.invitations().empty())
        {
            section(Counted("Competitive16_RailInvitations", client_.invitations().size()));

            for (const PartyInvitation& invitation : client_.invitations())
            {
                Row row;

                row.text = Widen(invitation.inviter);
                row.detail = Text("Competitive16_RailInvitedYou");
                row.id = invitation.id;
                row.first = Command::AcceptInvitation;
                row.second = Command::DeclineInvitation;
                rows.push_back(std::move(row));
            }
        }

        // The party is always there: alone, it is this account by itself.
        std::vector<PartyMember> members = party.members;

        if (members.empty())
        {
            members.push_back(PartyMember{self, client_.username(), client_.profile().level});
        }

        {
            section(std::wstring(Text("Competitive16_RailParty")) + kSeparator + std::to_wstring(members.size()) + L" / " +
                    std::to_wstring(kMaxPartySize));

            for (const PartyMember& member : members)
            {
                Row row;

                row.text = Widen(member.username);
                row.level = member.level;
                row.id = member.id;

                if (members.size() > 1 && member.id == party.leader_id)
                {
                    row.detail = Text("Competitive16_RailLeader");
                }

                if (members.size() > 1 && member.id == self)
                {
                    row.first = Command::LeaveParty;
                }

                rows.push_back(std::move(row));
            }
        }

        if (client_.is_searching())
        {
            section(Text("Competitive16_RailResults")).first = Command::CloseSearch;

            for (const FoundPlayer& player : client_.found_players())
            {
                Row row;

                row.text = Widen(player.username);
                row.level = player.level;
                row.id = player.id;
                row.username = player.username;

                if (player.relationship == Relationship::None)
                {
                    row.first = Command::AddFriend;
                }
                else
                {
                    row.detail = Text(player.relationship == Relationship::Friend     ? "Competitive16_RailIsFriend"
                                      : player.relationship == Relationship::Outgoing ? "Competitive16_RailRequestSent"
                                                                                      : "Competitive16_RailAskedYou");
                }

                if (can_invite && !in_party(player.id))
                {
                    (row.first == Command::None ? row.first : row.second) = Command::InviteToParty;
                }

                rows.push_back(std::move(row));
            }

            if (client_.found_players().empty())
            {
                Row row;

                row.text = Text("Competitive16_RailNoResults");
                row.is_dim = true;
                rows.push_back(std::move(row));
            }
        }
        else
        {
            if (!friends.requests.empty())
            {
                section(Counted("Competitive16_RailRequests", friends.requests.size()));

                for (const FriendRequest& request : friends.requests)
                {
                    Row row;

                    row.text = Widen(request.username);
                    row.level = request.level;
                    row.id = request.id;
                    row.first = Command::AcceptRequest;
                    row.second = Command::DeclineRequest;
                    rows.push_back(std::move(row));
                }
            }

            // The backend lists the friends in a game first, then online, then offline.
            size_t online = std::count_if(friends.friends.begin(), friends.friends.end(),
                [](const Friend& player) { return player.presence != Presence::Offline; });

            for (size_t index = 0; index < friends.friends.size(); index++)
            {
                const Friend& player = friends.friends[index];

                if (index == 0 && online > 0)
                {
                    section(Counted("Competitive16_RailOnline", online));
                }

                if (index == online)
                {
                    section(Counted("Competitive16_RailOffline", friends.friends.size() - online));
                }

                Row row;

                row.text = Widen(player.username);
                row.level = player.level;
                row.has_presence = true;
                row.presence = player.presence;
                row.is_dim = player.presence == Presence::Offline;
                row.id = player.id;
                row.username = player.username;

                if (player.presence == Presence::InGame)
                {
                    row.detail = Text("Competitive16_RailInGame");
                }

                bool removing = player.id == remove_id_;

                if (player.presence == Presence::Online && can_invite && !in_party(player.id) && !removing)
                {
                    row.first = Command::InviteToParty;
                }

                (row.first == Command::None ? row.first : row.second) =
                    removing ? Command::RemoveFriend : Command::AskRemoveFriend;
                rows.push_back(std::move(row));
            }

            if (friends.friends.empty() && friends.requests.empty())
            {
                Row row;

                row.text = Text("Competitive16_RailNoFriends");
                row.is_dim = true;
                rows.push_back(std::move(row));
            }
        }

        // An invitation that just arrived opens the rail and is heard.
        if (client_.invitations().size() > shown_invitations_)
        {
            collapsed_ = false;
            vgui2::surface()->PlaySound(kInvitationSound);
        }

        shown_invitations_ = client_.invitations().size();
        shown_revision_ = client_.rail_revision();
        rows_ = std::move(rows);
        content_tall_ = 0;

        for (const Row& row : rows_)
        {
            content_tall_ += row.is_section ? kSectionHeight : kRowHeight;
        }
    }

    void FriendsRail::Paint()
    {
        vgui2::ISurfaceNext* surface = vgui2::surface();
        int wide, tall;

        GetSize(wide, tall);
        hits_.clear();

        surface->DrawSetColor(26, 32, 22, 238);
        surface->DrawFilledRect(0, 0, wide, tall);
        surface->DrawSetColor(0, 0, 0, 200);
        surface->DrawFilledRect(0, 0, 1, tall);

        // The whole header folds the rail; folded, the whole strip opens it.
        hits_.push_back(Hit{0, 0, wide, collapsed_ ? tall : kHeaderHeight, 0, Command::Toggle});

        int mark_y = (kHeaderHeight - surface->GetFontTall(font_)) / 2;

        if (collapsed_)
        {
            DrawText(font_, L"<", kPadding, mark_y, wide, 228, 196, 110, 255);

            // Folded, the strip still says that something waits for an answer.
            size_t waiting = client_.invitations().size() + client_.friends().requests.size();

            if (waiting > 0)
            {
                DrawText(font_, std::to_wstring(waiting), kPadding - 2, kHeaderHeight, wide, 255, 255, 255, 255);
            }

            return;
        }

        DrawText(font_, Counted("Competitive16_RailTitle", client_.friends().friends.size()), kPadding, mark_y,
            wide - 3 * kPadding, 228, 196, 110, 255);
        DrawText(font_, L">", wide - kPadding - 8, mark_y, wide, 228, 196, 110, 255);
        DrawText(small_font_, Text("Competitive16_RailFind"), kPadding, kHeaderHeight + 2, wide - 2 * kPadding, 170, 170, 150,
            255);

        int list_top = kHeaderHeight + kSearchLabelHeight + kSearchHeight + kGap;
        int list_bottom = tall - kNoticeHeight;

        scroll_ = std::clamp(scroll_, 0, std::max(content_tall_ - (list_bottom - list_top), 0));

        int top = list_top - scroll_;

        for (size_t index = 0; index < rows_.size(); index++)
        {
            int row_tall = rows_[index].is_section ? kSectionHeight : kRowHeight;

            // Only whole rows are drawn, so that nothing spills over the header or the line below.
            if (top >= list_top && top + row_tall <= list_bottom)
            {
                PaintRow(index, top, wide);
            }

            top += row_tall;
        }

        surface->DrawSetColor(0, 0, 0, 120);
        surface->DrawFilledRect(0, list_bottom, wide, list_bottom + 1);
        DrawText(small_font_, client_.rail_notice(), kPadding, list_bottom + 6, wide - 2 * kPadding, 200, 200, 180, 255);
    }

    void FriendsRail::PaintRow(size_t index, int top, int wide)
    {
        vgui2::ISurfaceNext* surface = vgui2::surface();
        const Row& row = rows_[index];
        int right = wide - kPadding;

        if (row.is_section)
        {
            int text_y = top + kSectionHeight - surface->GetFontTall(small_font_) - 4;

            if (row.first != Command::None)
            {
                right = PaintButton(index, row.first, right, top + (kSectionHeight - kButtonHeight) / 2) - kGap;
            }

            DrawText(small_font_, row.text, kPadding, text_y, right - kPadding, 150, 160, 130, 255);

            return;
        }

        int button_top = top + (kRowHeight - kButtonHeight) / 2;

        if (row.second != Command::None)
        {
            right = PaintButton(index, row.second, right, button_top) - kButtonGap;
        }

        if (row.first != Command::None)
        {
            right = PaintButton(index, row.first, right, button_top) - kButtonGap;
        }

        int alpha = row.is_dim ? 120 : 255;
        int left = kPadding;

        if (row.level > 0)
        {
            DrawRank(row.level, left, top + (kRowHeight - kRankSize) / 2, alpha);
        }

        if (row.level > 0 || row.has_presence)
        {
            left += kRankSize + kGap;
        }

        if (row.has_presence)
        {
            int dot_x = left - kGap - kPresenceSize + 2;
            int dot_y = top + kRowHeight - kPresenceSize - 4;

            if (row.presence == Presence::InGame)
            {
                surface->DrawSetColor(228, 176, 70, 255);
            }
            else if (row.presence == Presence::Online)
            {
                surface->DrawSetColor(120, 200, 90, 255);
            }
            else
            {
                surface->DrawSetColor(90, 90, 80, 255);
            }

            surface->DrawFilledRect(dot_x, dot_y, dot_x + kPresenceSize, dot_y + kPresenceSize);
        }

        int line = surface->GetFontTall(font_);
        int small_line = surface->GetFontTall(small_font_);
        int max_wide = right - left - kGap;

        if (row.detail.empty())
        {
            DrawText(font_, row.text, left, top + (kRowHeight - line) / 2, max_wide, 224, 224, 204, alpha);
        }
        else
        {
            int text_top = top + (kRowHeight - line - small_line) / 2;

            DrawText(font_, row.text, left, text_top, max_wide, 224, 224, 204, alpha);
            DrawText(small_font_, row.detail, left, text_top + line, max_wide, 160, 160, 140, alpha);
        }
    }

    // Draws the button right-aligned and returns its left edge.
    int FriendsRail::PaintButton(size_t row, Command command, int right, int top)
    {
        vgui2::ISurfaceNext* surface = vgui2::surface();
        std::wstring label = Text(Label((int)command));
        int text_wide, text_tall;

        surface->GetTextSize(small_font_, label.c_str(), text_wide, text_tall);

        int left = right - text_wide - 2 * kButtonPadding;
        bool warns = command == Command::RemoveFriend;

        surface->DrawSetColor(warns ? 120 : 52, warns ? 44 : 62, warns ? 36 : 44, 255);
        surface->DrawFilledRect(left, top, right, top + kButtonHeight);
        surface->DrawSetColor(0, 0, 0, 160);
        surface->DrawOutlinedRect(left, top, right, top + kButtonHeight);
        DrawText(small_font_, label, left + kButtonPadding, top + (kButtonHeight - text_tall) / 2, text_wide + 1, 232, 232, 212,
            255);

        hits_.push_back(Hit{left, top, right, top + kButtonHeight, row, command});

        return left;
    }

    void FriendsRail::DrawRank(int level, int x, int y, int alpha)
    {
        if (!sheet_loaded_)
        {
            sheet_loaded_ = true;
            LoadRankSheet(kSheetMaxSide, sheet_);
        }

        int index = std::clamp(level, 1, kRankCount) - 1;
        int cell_x = index % kRankColumns * kRankCell;
        int cell_y = index / kRankColumns * kRankCell;

        if (sheet_.width < cell_x + kRankCell || sheet_.height < cell_y + kRankCell)
        {
            return;
        }

        std::vector<uint8_t>& pixels = rank_pixels_[index];

        if (pixels.empty())
        {
            pixels.resize((size_t)kRankCell * kRankCell * 4);

            for (int row = 0; row < kRankCell; row++)
            {
                const uint8_t* source = sheet_.rgba.data() + ((size_t)(cell_y + row) * sheet_.width + cell_x) * 4;

                std::copy_n(source, (size_t)kRankCell * 4, pixels.data() + (size_t)row * kRankCell * 4);
            }
        }

        vgui2::ISurfaceNext* surface = vgui2::surface();

        if (rank_textures_[index] == -1)
        {
            rank_textures_[index] = surface->CreateNewTextureID(true);
        }

        // Uploading before each draw restores the surface state RGBA drawing needs.
        surface->DrawSetColor(255, 255, 255, alpha);
        surface->DrawSetTextureRGBA(rank_textures_[index], pixels.data(), kRankCell, kRankCell, 1, false);
        surface->DrawTexturedRect(x, y, x + kRankSize, y + kRankSize);
    }

    // A text too wide for its place loses its end.
    void FriendsRail::DrawText(
        vgui2::HFont font, const std::wstring& text, int x, int y, int max_wide, int r, int g, int b, int a)
    {
        if (font == 0 || text.empty() || max_wide <= 0)
        {
            return;
        }

        vgui2::ISurfaceNext* surface = vgui2::surface();
        size_t length = text.size();
        int text_wide, text_tall;

        surface->GetTextSize(font, text.c_str(), text_wide, text_tall);

        while (text_wide > max_wide && length > 1)
        {
            length--;
            surface->GetTextSize(font, text.substr(0, length).c_str(), text_wide, text_tall);
        }

        surface->DrawSetTextFont(font);
        surface->DrawSetTextColor(r, g, b, a);
        surface->DrawSetTextPos(x, y);
        surface->DrawPrintText(text.c_str(), (int)length);
    }

    void FriendsRail::OnMousePressed(vgui2::MouseCode code)
    {
        if (code != vgui2::MOUSE_LEFT)
        {
            BaseClass::OnMousePressed(code);

            return;
        }

        int x, y;

        vgui2::input()->GetCursorPos(x, y);
        ScreenToLocal(x, y);

        // The header's own hit is first and covers the fold mark; the buttons come after it.
        for (size_t index = hits_.size(); index-- > 0;)
        {
            const Hit& hit = hits_[index];

            if (x >= hit.left && x < hit.right && y >= hit.top && y < hit.bottom)
            {
                Row none;

                Run(hit.command, hit.row < rows_.size() ? rows_[hit.row] : none);

                return;
            }
        }

        // A click anywhere else takes back the first click of a removal.
        if (!remove_id_.empty())
        {
            remove_id_.clear();
            Rebuild();
        }
    }

    void FriendsRail::OnMouseWheeled(int delta)
    {
        scroll_ -= delta * kWheelRows * kRowHeight;
        Repaint();
    }

    void FriendsRail::Run(Command command, const Row& row)
    {
        // Copies: the row is gone once the list is rebuilt.
        std::string id = row.id;
        std::string username = row.username;
        std::string was_removing = std::exchange(remove_id_, {});

        switch (command)
        {
        case Command::Toggle:
            collapsed_ = !collapsed_;

            break;

        case Command::AcceptInvitation:
        case Command::DeclineInvitation:
            client_.AnswerPartyInvitation(id, command == Command::AcceptInvitation);

            break;

        case Command::LeaveParty:
            client_.LeaveParty();

            break;

        case Command::AcceptRequest:
        case Command::DeclineRequest:
            client_.AnswerFriendRequest(id, command == Command::AcceptRequest);

            break;

        case Command::InviteToParty:
            client_.InviteToParty(username);

            break;

        case Command::AddFriend:
            client_.RequestFriend(id);

            break;

        case Command::AskRemoveFriend:
            remove_id_ = id;

            break;

        case Command::RemoveFriend:
            client_.RemoveFriend(id);

            break;

        case Command::CloseSearch:
            search_->SetText("");
            client_.ClearSearch();

            break;

        case Command::None:
            break;
        }

        if (was_removing != remove_id_)
        {
            Rebuild();
        }

        Repaint();
    }

    void FriendsRail::OnTextNewLine()
    {
        std::string name(kSearchBufferSize, '\0');

        search_->GetText(name.data(), kSearchBufferSize);
        name.resize(name.find('\0'));

        if (name.empty())
        {
            client_.ClearSearch();
        }
        else
        {
            client_.SearchPlayers(name);
        }

        scroll_ = 0;
    }
} // namespace competitive16
