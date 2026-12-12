#pragma once

#include <string>

namespace competitive16
{
    // Registers the tab's texts with VGUI's localization under their #Competitive16_ tokens.
    void RegisterStrings();

    // The registered text of a token, or an empty string for an unknown one.
    const wchar_t* Text(const char* token);

    bool HasText(const char* token);

    // Registers or replaces a text, for a title that is only known at run time.
    void SetText(const char* token, const std::wstring& text);
} // namespace competitive16
