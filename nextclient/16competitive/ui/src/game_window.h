#pragma once

namespace competitive16
{
    // Restores the game's window if it is minimized and makes it the foreground window. When
    // Windows refuses to hand over the foreground, the taskbar button flashes instead.
    void BringGameWindowToFront();
} // namespace competitive16
