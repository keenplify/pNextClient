#pragma once

#include <chrono>
#include <string>

#include <vgui_controls/Frame.h>

namespace vgui2
{
    class Button;
    class Label;
} // namespace vgui2

namespace competitive16
{
    class CompetitiveClient;
    class MapTile;

    // Covers the screen when a match is found, wherever the player is in the menu, and brings the
    // game's window to the front: the map, how many players accepted, the time left, and the
    // answer. It closes itself when the ready check ends.
    class MatchFoundDialog : public vgui2::Frame
    {
        DECLARE_CLASS_SIMPLE(MatchFoundDialog, vgui2::Frame);

        // What the screen shows; match_id is empty when there is nothing to show.
        struct View
        {
            std::string match_id;
            std::string map_id;
            std::string mode;
            int accepted{};
            int required{};

            // Seconds left to accept, or -1 when unknown.
            int seconds = -1;
            bool answered{};
            bool can_decline = true;
        };

        CompetitiveClient& client_;

        // The match the screen was opened for; empty while there is none.
        std::string shown_match_;
        std::wstring shown_progress_;
        std::wstring shown_time_;

        MapTile* map_{};
        vgui2::Label* heading_{};
        vgui2::Label* mode_{};
        vgui2::Label* progress_{};
        vgui2::Label* time_{};
        vgui2::Button* accept_{};
        vgui2::Button* decline_{};

#ifdef COMPETITIVE16_PREVIEW_MATCH_FOUND
        // A developer build shows the screen with made-up figures a few seconds into a search.
        std::chrono::steady_clock::time_point search_started_{};
        bool searching_{};
        bool preview_closed_{};
        bool preview_accepted_{};
#endif

    public:
        MatchFoundDialog(vgui2::Panel* parent, CompetitiveClient& client);

        // Called every tick of the tab that owns the screen.
        void Update();

        void ApplySchemeSettings(vgui2::IScheme* scheme) override;
        void PerformLayout() override;
        void PaintBackground() override;
        void OnCommand(const char* command) override;

    private:
        View CurrentView();
        void Open(const View& view);
    };
} // namespace competitive16
