#pragma once

namespace vgui2
{
    class Panel;
    class PropertySheet;
} // namespace vgui2

namespace competitive16
{
    // Adds the 1.6 Competitive tab to the server browser's tabs. It does nothing on a platform the
    // tab is not built for.
    void AddServerBrowserTab(vgui2::PropertySheet* tabs, vgui2::Panel* parent);
} // namespace competitive16
