#pragma once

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

    // Opens over the menu when a match is found, wherever the player is in it: the map, how many
    // players accepted, the time left, and the answer. It closes itself when the ready check ends.
    class MatchFoundDialog : public vgui2::Frame
    {
        DECLARE_CLASS_SIMPLE(MatchFoundDialog, vgui2::Frame);

        CompetitiveClient& client_;

        // The match the dialog was opened for; empty while there is none.
        std::string shown_match_;
        std::wstring shown_progress_;
        std::wstring shown_time_;

        MapTile* map_{};
        vgui2::Label* mode_{};
        vgui2::Label* progress_{};
        vgui2::Label* time_{};
        vgui2::Button* accept_{};
        vgui2::Button* decline_{};

    public:
        MatchFoundDialog(vgui2::Panel* parent, CompetitiveClient& client);

        // Called every tick of the tab that owns the dialog.
        void Update();

        void PerformLayout() override;
        void OnCommand(const char* command) override;

    private:
        void Open();
    };
} // namespace competitive16
