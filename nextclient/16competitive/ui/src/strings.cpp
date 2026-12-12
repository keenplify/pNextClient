#include "strings.h"

#include <string>

#include <vgui/ILocalize.h>
#include <tier2/tier2.h>

namespace competitive16
{
    namespace
    {
        struct StringEntry
        {
            const char* token;
            const wchar_t* text;
        };

        // English only so far. The other languages get a table of their own here, chosen by the
        // game's language, so that no upstream resource file has to carry these texts.
        constexpr StringEntry kEnglish[] = {
            {"Competitive16_Tab", L"1.6 Competitive"},
            {"Competitive16_Title", L"1.6 Competitive"},
            {"Competitive16_Username", L"Username"},
            {"Competitive16_Password", L"Password"},
            {"Competitive16_SignIn", L"Sign in"},
            {"Competitive16_SignOut", L"Sign out"},
            {"Competitive16_StatusSignedOut", L"Sign in with your 1.6 Competitive account."},
            {"Competitive16_StatusSigningIn", L"Signing in..."},
            {"Competitive16_StatusConnecting", L"Connecting to 1.6 Competitive..."},
            {"Competitive16_StatusOnline", L"Connected."},
            {"Competitive16_StatusQueued", L"In queue."},
            {"Competitive16_StatusMatch", L"Match found."},
            {"Competitive16_SignedInAs", L"Signed in as"},
            {"Competitive16_ErrorUsername", L"A username has 3 to 32 letters, digits or underscores."},
            {"Competitive16_ErrorPassword", L"A password has 8 to 128 characters."},
            {"Competitive16_ErrorCredentials", L"Wrong username or password."},
            {"Competitive16_ErrorUnreachable", L"1.6 Competitive could not be reached. Check your connection and try again."},
            {"Competitive16_ErrorServer", L"1.6 Competitive did not accept the request. Try again later."},
            {"Competitive16_ErrorSession", L"Your session ended. Sign in again."},
        };
    } // namespace

    void RegisterStrings()
    {
        for (const StringEntry& entry : kEnglish)
        {
            // AddString takes a mutable pointer and stores its own copy.
            std::wstring text = entry.text;

            g_pVGuiLocalize->AddString(entry.token, text.data(), "");
        }
    }

    const wchar_t* Text(const char* token)
    {
        const wchar_t* text = g_pVGuiLocalize->Find(token);

        return text != nullptr ? text : L"";
    }
} // namespace competitive16
