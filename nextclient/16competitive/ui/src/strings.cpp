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
            {"Competitive16_Tab", L"Account"},
            {"Competitive16_RailTitle", L"FRIENDS"},
            {"Competitive16_RailFind", L"Find players"},
            {"Competitive16_RailInvitations", L"PARTY INVITATIONS"},
            {"Competitive16_RailInvitedYou", L"invited you to a party"},
            {"Competitive16_RailParty", L"PARTY"},
            {"Competitive16_RailLeader", L"Leader"},
            {"Competitive16_RailResults", L"PLAYERS FOUND"},
            {"Competitive16_RailNoResults", L"No player with that name."},
            {"Competitive16_RailIsFriend", L"Friend"},
            {"Competitive16_RailRequestSent", L"Request sent"},
            {"Competitive16_RailAskedYou", L"Sent you a request"},
            {"Competitive16_RailRequests", L"FRIEND REQUESTS"},
            {"Competitive16_RailOnline", L"ONLINE"},
            {"Competitive16_RailOffline", L"OFFLINE"},
            {"Competitive16_RailInGame", L"In a match"},
            {"Competitive16_RailNoFriends", L"No friends yet. Find players above."},
            {"Competitive16_RailAccept", L"Accept"},
            {"Competitive16_RailDecline", L"Decline"},
            {"Competitive16_RailLeave", L"Leave"},
            {"Competitive16_RailInvite", L"Invite"},
            {"Competitive16_RailAdd", L"Add"},
            {"Competitive16_RailRemove", L"x"},
            {"Competitive16_RailConfirmRemove", L"Remove?"},
            {"Competitive16_RailBack", L"Back"},
            {"Competitive16_RailInvited", L"Invitation sent."},
            {"Competitive16_RailRequested", L"Friend request sent."},
            {"Competitive16_RailErrorNotFound", L"That player was not found."},
            {"Competitive16_RailErrorSelf", L"That is your own account."},
            {"Competitive16_RailErrorPartyFull", L"The party is full."},
            {"Competitive16_RailErrorInParty", L"That player is already in the party."},
            {"Competitive16_RailErrorPending", L"That player already has your invitation."},
            {"Competitive16_RailErrorGone", L"That invitation is no longer open."},
            {"Competitive16_RailErrorInMatch", L"A player in the party is in a match."},
            {"Competitive16_RailErrorSearch", L"Type 2 to 32 letters, digits or underscores."},
            {"Competitive16_RailErrorBusy", L"Wait for the last requests to finish."},
            {"Competitive16_RailErrorServer", L"That did not work. Try again."},
            {"Competitive16_Title", L"1.6 Competitive"},
            {"Competitive16_Username", L"Username"},
            {"Competitive16_Password", L"Password"},
            {"Competitive16_SignIn", L"Sign in"},
            {"Competitive16_Email", L"Email"},
            {"Competitive16_CreateAccount", L"Create account"},
            {"Competitive16_NewAccount", L"New here? Create an account"},
            {"Competitive16_HaveAccount", L"Back to sign in"},
            {"Competitive16_Wins", L"Wins"},
            {"Competitive16_Losses", L"Losses"},
            {"Competitive16_WinRate", L"Win rate"},
            {"Competitive16_Kills", L"Kills"},
            {"Competitive16_Assists", L"Assists"},
            {"Competitive16_Deaths", L"Deaths"},
            {"Competitive16_KillDeath", L"K/D"},
            {"Competitive16_PlayedModes", L"Most-played modes"},
            {"Competitive16_PlayedMaps", L"Most-played maps"},
            {"Competitive16_RecentMatches", L"Recent matches"},
            {"Competitive16_ColumnMode", L"Mode"},
            {"Competitive16_ColumnMap", L"Map"},
            {"Competitive16_ColumnMatches", L"Matches"},
            {"Competitive16_ColumnResult", L"Result"},
            {"Competitive16_ColumnScore", L"Score"},
            {"Competitive16_ColumnKda", L"K / D / A"},
            {"Competitive16_ColumnMmr", L"MMR"},
            {"Competitive16_ColumnDate", L"Date"},
            {"Competitive16_Result_win", L"Win"},
            {"Competitive16_Result_loss", L"Loss"},
            {"Competitive16_Result_draw", L"Draw"},
            {"Competitive16_NoMatches", L"No finished matches yet."},
            {"Competitive16_SignOut", L"Sign out"},
            {"Competitive16_StatusSignedOut", L"Sign in with your 1.6 Competitive account."},
            {"Competitive16_StatusSigningIn", L"Signing in..."},
            {"Competitive16_StatusConnecting", L"Connecting to 1.6 Competitive..."},
            {"Competitive16_StatusOnline", L"Connected."},
            {"Competitive16_StatusLoadingModes", L"Loading game modes..."},
            {"Competitive16_StatusNoModes", L"No game mode is open to this client right now."},
            {"Competitive16_StatusJoining", L"Joining the queue..."},
            {"Competitive16_StatusQueued", L"Searching for players:"},
            {"Competitive16_StatusReadyCheck", L"Match found. Accept to play."},
            {"Competitive16_StatusReadyCheckInApp", L"Match found. Accept it in the 1.6 Competitive app."},
            {"Competitive16_StatusAccepted", L"Accepted. Waiting for the other players:"},
            {"Competitive16_StatusStarting", L"All players accepted. Starting the match server..."},
            {"Competitive16_StatusJoiningServer", L"Joining the match server..."},
            {"Competitive16_MapPool", L"MAP POOL"},
            {"Competitive16_Selected", L"selected"},
            {"Competitive16_RegularMaps", L"REGULAR MAPS"},
            {"Competitive16_ReviewMaps", L"FOR REVIEW"},
            {"Competitive16_Region", L"PREFERRED REGION"},
            {"Competitive16_RegionAutomatic", L"Automatic"},
            {"Competitive16_Region_sea", L"Singapore"},
            {"Competitive16_Region_philippines", L"Philippines"},
            {"Competitive16_Region_europe-east", L"Europe"},
            {"Competitive16_Region_north-america", L"North America"},
            {"Competitive16_Region_sa", L"South America"},
            {"Competitive16_FindGame", L"FIND A GAME"},
            {"Competitive16_CancelSearch", L"CANCEL SEARCH"},
            {"Competitive16_Accept", L"ACCEPT"},
            {"Competitive16_Decline", L"Decline"},
            {"Competitive16_SignInSteam", L"Sign in with Steam"},
            {"Competitive16_SignInDiscord", L"Sign in with Discord"},
            {"Competitive16_Continue", L"Continue"},
            {"Competitive16_Cancel", L"Cancel"},
            {"Competitive16_StatusSocialStarting", L"Opening your web browser..."},
            {"Competitive16_StatusSocialBrowser", L"Finish signing in in your web browser. This page continues by itself."},
            {"Competitive16_SocialNeedEmail", L"Enter an email address to finish creating your account."},
            {"Competitive16_SocialNeedPassword", L"An account with this email exists. Enter its password to connect it."},
            {"Competitive16_ErrorSocial", L"The sign-in did not complete. Try again."},
            {"Competitive16_MatchFoundHeading", L"MATCH FOUND"},
            {"Competitive16_PlayersAccepted", L"players accepted"},
            {"Competitive16_TimeToAccept", L"Time left to accept:"},
            {"Competitive16_WaitingForPlayers", L"Accepted. Waiting for the other players."},
            {"Competitive16_Mode_5v5", L"Competitive"},
            {"Competitive16_Mode_3v3", L"Competitive 3v3"},
            {"Competitive16_Mode_unrated", L"Unrated"},
            {"Competitive16_Mode_legacy", L"Legacy"},
            {"Competitive16_Mode_legacy_3v3", L"Legacy 3v3"},
            {"Competitive16_Mode_ffa", L"FFA"},
            {"Competitive16_Mode_arena", L"Arena"},
            {"Competitive16_SignedInAs", L"Signed in as"},
            {"Competitive16_Level", L"Level"},
            {"Competitive16_Mmr", L"MMR"},
            {"Competitive16_ErrorUsername", L"A username has 3 to 32 letters, digits or underscores."},
            {"Competitive16_ErrorPassword", L"A password has 8 to 128 characters."},
            {"Competitive16_ErrorCredentials", L"Wrong username or password."},
            {"Competitive16_ErrorEmail", L"Enter a valid email address."},
            {"Competitive16_ErrorUsernameTaken", L"That username is already taken."},
            {"Competitive16_ErrorEmailTaken", L"That email is already registered. Sign in instead."},
            {"Competitive16_ErrorUnreachable", L"1.6 Competitive could not be reached. Check your connection and try again."},
            {"Competitive16_ErrorServer", L"1.6 Competitive did not accept the request. Try again later."},
            {"Competitive16_ErrorSession", L"Your session ended. Sign in again."},
            {"Competitive16_ErrorNoMaps", L"Select at least one map."},
            {"Competitive16_ErrorModes", L"The game modes could not be loaded. Retrying..."},
            {"Competitive16_ErrorLauncherOnly", L"This match can only be joined from the 1.6 Competitive launcher."},
            {"Competitive16_ErrorJoinServer", L"The match server could not be joined. Open the 1.6 Competitive launcher to reconnect."},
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

    void SetText(const char* token, const std::wstring& text)
    {
        std::wstring copy = text;

        g_pVGuiLocalize->AddString(token, copy.data(), "");
    }

    bool HasText(const char* token)
    {
        return g_pVGuiLocalize->Find(token) != nullptr;
    }
} // namespace competitive16
