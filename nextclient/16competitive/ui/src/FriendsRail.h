#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <vgui_controls/Panel.h>

#include <competitive16/image.h>
#include <competitive16/social.h>

namespace vgui2
{
    class TextEntry;
} // namespace vgui2

namespace competitive16
{
    class CompetitiveClient;

    // The strip on the right edge of the menu: the party, what is waiting for an answer, and the
    // friends, each with its rank. It is there only while an account is signed in, on the main
    // menu and on the menu opened during a game. It folds to a narrow strip.
    class FriendsRail : public vgui2::Panel
    {
        DECLARE_CLASS_SIMPLE(FriendsRail, vgui2::Panel);

        // What a click on a row's button does.
        enum class Command
        {
            None,
            Toggle,
            AcceptInvitation,
            DeclineInvitation,
            LeaveParty,
            AcceptRequest,
            DeclineRequest,
            InviteToParty,
            AddFriend,

            // Removing a friend takes a second click on the same row.
            AskRemoveFriend,
            RemoveFriend,
            CloseSearch,
        };

        struct Row
        {
            bool is_section{};
            std::wstring text;

            // A second, dimmer line.
            std::wstring detail;

            // 0 for no rank picture.
            int level{};
            bool has_presence{};
            Presence presence = Presence::Offline;
            bool is_dim{};

            // The invitation, request or player the commands act on.
            std::string id;
            std::string username;
            Command first = Command::None;
            Command second = Command::None;
        };

        // A button as it was last painted.
        struct Hit
        {
            int left{};
            int top{};
            int right{};
            int bottom{};
            size_t row{};
            Command command = Command::None;
        };

        static constexpr int kRankCount = 40;

        CompetitiveClient& client_;
        vgui2::TextEntry* search_{};
        vgui2::HFont font_{};
        vgui2::HFont small_font_{};

        std::vector<Row> rows_;
        std::vector<Hit> hits_;
        int shown_revision_ = -1;
        size_t shown_invitations_{};
        bool collapsed_{};
        int scroll_{};
        int content_tall_{};

        // The friend whose removal waits for the second click.
        std::string remove_id_;

        // The rank pictures: one sheet, cut into a picture per level on first use.
        Image sheet_;
        bool sheet_loaded_{};
        std::array<std::vector<uint8_t>, kRankCount> rank_pixels_;
        std::array<int, kRankCount> rank_textures_;

    public:
        FriendsRail(vgui2::Panel* parent, CompetitiveClient& client);
        ~FriendsRail() override;

        // Called on every tick of the owner: follows the account, the lists and the menu's size.
        void Update();

        void ApplySchemeSettings(vgui2::IScheme* scheme) override;
        void Paint() override;
        void OnMousePressed(vgui2::MouseCode code) override;
        void OnMouseWheeled(int delta) override;

    private:
        MESSAGE_FUNC(OnTextNewLine, "TextNewLine");

        void Rebuild();
        void Run(Command command, const Row& row);
        void PaintRow(size_t index, int top, int wide);
        int PaintButton(size_t row, Command command, int right, int top);
        void DrawRank(int level, int x, int y, int alpha);
        void DrawText(vgui2::HFont font, const std::wstring& text, int x, int y, int max_wide, int r, int g, int b, int a);
    };
} // namespace competitive16
