#pragma once

namespace competitive16
{
    // Registers the tab's texts with VGUI's localization under their #Competitive16_ tokens.
    void RegisterStrings();

    // The registered text of a token, or an empty string for an unknown one.
    const wchar_t* Text(const char* token);

    bool HasText(const char* token);
} // namespace competitive16
