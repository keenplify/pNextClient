#pragma once

#include <string>
#include <string_view>
#include <vector>

// What the player can queue for (/matchmaking/maps) and how to join a match server
// (/matchmaking/matches/<id>/manual-connection).
namespace competitive16
{
    struct QueueMap
    {
        std::string id;

        // The map's display name, or the id when the backend sends none that can be drawn.
        std::string name;

        // The path of the map's picture on the backend's own host; empty when it has none there.
        std::string preview_path;

        // The map is in the pool on trial; the launcher lists such maps apart.
        bool for_review{};
    };

    struct QueueMode
    {
        std::string id;

        // The community's own name for the mode, or the id when it has none. Free-for-all's winter
        // pool is a mode of its own here, with the same id and the name "Winter FFA".
        std::string name;
        std::vector<QueueMap> maps;
    };

    struct ManualConnection
    {
        std::string host;
        int port{};
        std::string password;
        std::string manual_token;
    };

    // One finished match of the account.
    struct RecentMatch
    {
        std::string map_id;
        std::string mode;

        // "win", "loss" or another word of the backend's.
        std::string result;
        std::string score;
        int kills{};
        int deaths{};
        int assists{};
        int mmr_change{};

        // The day it ended, as YYYY-MM-DD; empty when unknown.
        std::string date;
    };

    // How often the account played a map or a mode.
    struct PlayCount
    {
        std::string id;
        int matches{};
        int wins{};
    };

    // What the profile page shows about the account (/profile/players/<id>).
    struct Profile
    {
        std::string username;
        int mmr{};
        int level{};

        // Empty when the backend sends none that can be drawn.
        std::string level_title;
        int wins{};
        int losses{};
        int kills{};
        int deaths{};
        int assists{};

        // Newest first.
        std::vector<RecentMatch> recent_matches;

        // Most played first.
        std::vector<PlayCount> played_modes;
        std::vector<PlayCount> played_maps;
    };

    inline constexpr char kBackendHost[] = "16competitive.papamo.dev";
    inline constexpr char kSignOutPath[] = "/auth/logout";
    inline constexpr char kCatalogPath[] = "/matchmaking/maps";
    inline constexpr char kRegionsPath[] = "/nodes";

    // The modes this client can play, in the backend's order: those open to a client without the
    // launcher's module, with at least one Counter-Strike 1.6 map. False for a malformed answer.
    bool DecodeCatalog(std::string_view body, std::vector<QueueMode>& out);

    // Empty for a player id that cannot be part of a path.
    std::string ProfilePath(std::string_view player_id);

    // False for an answer without a username.
    bool DecodeProfile(std::string_view body, Profile& out);

    // The ids of the regions that take players now (/nodes), each once. False for a malformed answer.
    bool DecodeRegions(std::string_view body, std::vector<std::string>& out);

    // Empty for a match id that cannot be part of a path.
    std::string ManualConnectionPath(std::string_view match_id);

    // False unless every field has the exact form the backend issues, so that ConnectCommand can
    // place them in a console command unchanged.
    bool DecodeManualConnection(std::string_view body, ManualConnection& out);

    // The console command that joins the match server as this account.
    std::string ConnectCommand(const ManualConnection& connection);
} // namespace competitive16
