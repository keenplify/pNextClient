#include <competitive16/catalog.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <utility>

#include <tao/json.hpp>
#include <tao/json/events/limit_nesting_depth.hpp>

namespace competitive16
{
    namespace
    {
        constexpr size_t kMaxJsonNestingDepth = 16;

        // The backend accepts this many maps in one queue request.
        constexpr size_t kMaxQueueMaps = 32;
        constexpr size_t kMaxModes = 32;
        constexpr size_t kMaxRegions = 16;
        constexpr size_t kPlayerIdLength = 36;
        constexpr size_t kMaxRecentMatches = 10;
        constexpr size_t kMaxPlayCounts = 6;
        constexpr size_t kDateLength = 10;
        constexpr double kMaxMmrChange = 10000.0;
        constexpr size_t kMaxPreviewNameLength = 100;
        constexpr std::string_view kPreviewDirectory = "/maps/previews/";
        constexpr size_t kMaxRegionIdLength = 32;
        constexpr size_t kMaxIdLength = 64;
        constexpr size_t kMaxDisplayNameLength = 40;
        constexpr size_t kMaxMatchIdLength = 80;
        constexpr size_t kMaxHostLength = 253;
        constexpr size_t kMaxPasswordLength = 128;
        constexpr int kMaxPort = 65535;

        constexpr std::string_view kLegacyGamePrefix = "cs13";

        // The launcher's own list of the winter pool's maps.
        constexpr std::string_view kFreeForAllMode = "ffa";
        constexpr char kWinterPoolName[] = "Winter FFA";
        constexpr std::string_view kWinterMaps[] = {"cs_office", "aim_glacier", "fy_iceworld2k", "de_dust2_snow"};
        constexpr std::string_view kManualTokenPrefix = "m_";
        constexpr size_t kManualTokenBase62Length = 22;
        constexpr size_t kManualTokenHexLength = 48;

        bool IsAlphaNumeric(char c)
        {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        }

        bool IsLowerId(std::string_view text)
        {
            if (text.empty() || text.size() > kMaxIdLength)
            {
                return false;
            }

            for (char c : text)
            {
                if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_')
                {
                    return false;
                }
            }

            return true;
        }

        // The form the backend accepts as a queue request's preferred region.
        bool IsRegionId(std::string_view text)
        {
            if (text.empty() || text.size() > kMaxRegionIdLength || text.front() == '-')
            {
                return false;
            }

            for (char c : text)
            {
                if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-')
                {
                    return false;
                }
            }

            return true;
        }

        // Letters, digits, '_' and '-': the alphabet of the backend's passwords and tokens.
        bool IsCredential(std::string_view text)
        {
            for (char c : text)
            {
                if (!IsAlphaNumeric(c) && c != '_' && c != '-')
                {
                    return false;
                }
            }

            return true;
        }

        bool IsHost(std::string_view host)
        {
            if (host.empty() || host.size() > kMaxHostLength || !IsAlphaNumeric(host.front()) ||
                !IsAlphaNumeric(host.back()))
            {
                return false;
            }

            for (char c : host)
            {
                if (!IsAlphaNumeric(c) && c != '.' && c != '-')
                {
                    return false;
                }
            }

            return true;
        }

        bool IsManualToken(std::string_view token)
        {
            if (!token.starts_with(kManualTokenPrefix))
            {
                return false;
            }

            token.remove_prefix(kManualTokenPrefix.size());

            if (token.size() == kManualTokenBase62Length)
            {
                return IsCredential(token);
            }

            if (token.size() != kManualTokenHexLength)
            {
                return false;
            }

            for (char c : token)
            {
                if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f'))
                {
                    return false;
                }
            }

            return true;
        }

        // A name shown to the player: printable ASCII only, since it is drawn as it arrives.
        bool IsDisplayName(std::string_view name)
        {
            if (name.empty() || name.size() > kMaxDisplayNameLength)
            {
                return false;
            }

            for (char c : name)
            {
                if (c < ' ' || c > '~')
                {
                    return false;
                }
            }

            return true;
        }

        int FindInt(const tao::json::value& object, const char* key)
        {
            const tao::json::value* field = object.find(key);

            if (field == nullptr || !field->is_number())
            {
                return 0;
            }

            double number = field->as<double>();

            return number >= 0.0 && number <= 1000000000.0 ? (int)number : 0;
        }

        // The path of a picture the backend serves from its own preview directory, or empty. Only
        // that host is ever asked for a picture.
        std::string PreviewPath(std::string_view url)
        {
            std::string prefix = "https://";

            prefix += kBackendHost;
            prefix += kPreviewDirectory;

            if (!url.starts_with(prefix))
            {
                return {};
            }

            std::string_view name = url.substr(prefix.size());

            if (name.empty() || name.size() > kMaxPreviewNameLength || name.front() == '.')
            {
                return {};
            }

            for (char c : name)
            {
                if (!IsAlphaNumeric(c) && c != '.' && c != '_' && c != '-')
                {
                    return {};
                }
            }

            return std::string(kPreviewDirectory) + std::string(name);
        }

        const std::string* FindString(const tao::json::value& object, const char* key);

        // A short word or number of the backend's that is drawn as it arrives; empty when it is not one.
        std::string FindWord(const tao::json::value& object, const char* key)
        {
            const std::string* text = FindString(object, key);

            return text != nullptr && IsDisplayName(*text) ? *text : std::string();
        }

        std::vector<PlayCount> FindPlayCounts(const tao::json::value& activity, const char* key)
        {
            std::vector<PlayCount> counts;
            const tao::json::value* list = activity.find(key);

            if (list == nullptr || !list->is_array())
            {
                return counts;
            }

            for (const tao::json::value& entry : list->get_array())
            {
                if (counts.size() == kMaxPlayCounts || !entry.is_object())
                {
                    break;
                }

                PlayCount count{FindWord(entry, "id"), FindInt(entry, "matches"), FindInt(entry, "wins")};

                if (!count.id.empty())
                {
                    counts.push_back(std::move(count));
                }
            }

            return counts;
        }

        std::vector<RecentMatch> FindRecentMatches(const tao::json::value& player)
        {
            std::vector<RecentMatch> matches;
            const tao::json::value* list = player.find("recentMatches");

            if (list == nullptr || !list->is_array())
            {
                return matches;
            }

            for (const tao::json::value& entry : list->get_array())
            {
                if (matches.size() == kMaxRecentMatches || !entry.is_object())
                {
                    break;
                }

                RecentMatch match;
                const tao::json::value* change = entry.find("mmrChange");

                match.map_id = FindWord(entry, "mapId");
                match.mode = FindWord(entry, "mode");
                match.result = FindWord(entry, "result");
                match.score = FindWord(entry, "score");
                match.kills = FindInt(entry, "kills");
                match.deaths = FindInt(entry, "deaths");
                match.assists = FindInt(entry, "assists");
                match.date = FindWord(entry, "completedAt").substr(0, kDateLength);

                if (change != nullptr && change->is_number())
                {
                    double number = change->as<double>();

                    match.mmr_change = number >= -kMaxMmrChange && number <= kMaxMmrChange ? (int)number : 0;
                }

                matches.push_back(std::move(match));
            }

            return matches;
        }

        const std::string* FindString(const tao::json::value& object, const char* key)
        {
            const tao::json::value* field = object.find(key);

            if (field == nullptr || !field->is_string())
            {
                return nullptr;
            }

            return &field->get_string();
        }

        bool Parse(std::string_view body, tao::json::value& out)
        {
            tao::json::events::limit_nesting_depth<tao::json::events::to_value, kMaxJsonNestingDepth> parsed;

            try
            {
                tao::json::events::from_string(parsed, body);
            }
            catch (const std::exception&)
            {
                return false;
            }

            out = std::move(parsed.value);

            return out.is_object();
        }

        bool ListsMode(const tao::json::value& map, std::string_view mode)
        {
            const tao::json::value* modes = map.find("webModes");

            if (modes == nullptr || !modes->is_array())
            {
                return false;
            }

            for (const tao::json::value& entry : modes->get_array())
            {
                if (entry.is_string() && entry.get_string() == mode)
                {
                    return true;
                }
            }

            return false;
        }

        std::vector<QueueMap> MapsOfMode(const tao::json::value& maps, std::string_view mode)
        {
            std::vector<QueueMap> result;

            for (const tao::json::value& map : maps.get_array())
            {
                if (!map.is_object() || result.size() == kMaxQueueMaps)
                {
                    continue;
                }

                const std::string* id = FindString(map, "id");
                const std::string* game = FindString(map, "game");

                if (id == nullptr || !IsLowerId(*id) || (game != nullptr && game->starts_with(kLegacyGamePrefix)))
                {
                    continue;
                }

                if (!ListsMode(map, mode))
                {
                    continue;
                }

                const std::string* name = FindString(map, "displayName");
                const std::string* preview = FindString(map, "previewUrl");

                const tao::json::value* review = map.find("feedbackEnabled");

                result.push_back(QueueMap{*id, name != nullptr && IsDisplayName(*name) ? *name : *id,
                    preview != nullptr ? PreviewPath(*preview) : std::string(),
                    review != nullptr && review->is_boolean() && review->get_boolean()});
            }

            return result;
        }
    } // namespace

    bool DecodeCatalog(std::string_view body, std::vector<QueueMode>& out)
    {
        tao::json::value root;

        if (!Parse(body, root))
        {
            return false;
        }

        const tao::json::value* order = root.find("modeOrder");
        const tao::json::value* maps = root.find("maps");
        const tao::json::value* names = root.find("modeNames");

        if (order == nullptr || !order->is_array() || maps == nullptr || !maps->is_array())
        {
            return false;
        }

        out.clear();

        for (const tao::json::value& entry : order->get_array())
        {
            if (!entry.is_string() || out.size() == kMaxModes)
            {
                continue;
            }

            const std::string& id = entry.get_string();

            // Counter-Strike 1.3 modes need the 1.3 game.
            if (!IsLowerId(id) || id.starts_with(kLegacyGamePrefix))
            {
                continue;
            }

            QueueMode mode;

            mode.id = id;
            mode.name = id;
            mode.maps = MapsOfMode(*maps, id);

            if (mode.maps.empty())
            {
                continue;
            }

            if (names != nullptr && names->is_object())
            {
                const std::string* name = FindString(*names, id.c_str());

                if (name != nullptr && IsDisplayName(*name))
                {
                    mode.name = *name;
                }
            }

            // Like the launcher, free-for-all is offered as two pools: the winter maps and the rest.
            if (mode.id == kFreeForAllMode)
            {
                QueueMode winter{mode.id, kWinterPoolName, {}};
                auto is_winter = [](const QueueMap& map) {
                    return std::find(std::begin(kWinterMaps), std::end(kWinterMaps), map.id) != std::end(kWinterMaps);
                };

                std::copy_if(mode.maps.begin(), mode.maps.end(), std::back_inserter(winter.maps), is_winter);
                std::erase_if(mode.maps, is_winter);

                if (!winter.maps.empty())
                {
                    out.push_back(std::move(winter));
                }

                if (mode.maps.empty())
                {
                    continue;
                }
            }

            out.push_back(std::move(mode));
        }

        return true;
    }

    std::string ProfilePath(std::string_view player_id)
    {
        if (player_id.size() != kPlayerIdLength)
        {
            return {};
        }

        for (char c : player_id)
        {
            if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f') && !(c >= 'A' && c <= 'F') && c != '-')
            {
                return {};
            }
        }

        std::string path = "/profile/players/";

        path += player_id;

        return path;
    }

    bool DecodeProfile(std::string_view body, Profile& out)
    {
        tao::json::value root;

        if (!Parse(body, root))
        {
            return false;
        }

        const tao::json::value* player = root.find("player");

        if (player == nullptr || !player->is_object())
        {
            return false;
        }

        const std::string* username = FindString(*player, "username");
        const std::string* title = FindString(*player, "levelTitle");

        if (username == nullptr || !IsDisplayName(*username))
        {
            return false;
        }

        out.username = *username;
        out.mmr = FindInt(*player, "mmr");
        out.level = FindInt(*player, "level");
        out.level_title = title != nullptr && IsDisplayName(*title) ? *title : std::string();
        out.wins = FindInt(*player, "wins");
        out.losses = FindInt(*player, "losses");
        out.kills = FindInt(*player, "kills");
        out.deaths = FindInt(*player, "deaths");
        out.assists = FindInt(*player, "assists");
        out.recent_matches = FindRecentMatches(*player);
        out.played_modes.clear();
        out.played_maps.clear();

        const tao::json::value* activity = player->find("activity");

        if (activity != nullptr && activity->is_object())
        {
            out.played_modes = FindPlayCounts(*activity, "modes");
            out.played_maps = FindPlayCounts(*activity, "maps");
        }

        return true;
    }

    bool DecodeRegions(std::string_view body, std::vector<std::string>& out)
    {
        tao::json::value root;

        if (!Parse(body, root))
        {
            return false;
        }

        const tao::json::value* nodes = root.find("nodes");

        if (nodes == nullptr || !nodes->is_array())
        {
            return false;
        }

        out.clear();

        for (const tao::json::value& node : nodes->get_array())
        {
            if (!node.is_object() || out.size() == kMaxRegions)
            {
                continue;
            }

            const std::string* region = FindString(node, "region");
            const tao::json::value* available = node.find("available");

            if (region == nullptr || !IsRegionId(*region) || available == nullptr || !available->is_boolean() ||
                !available->get_boolean())
            {
                continue;
            }

            if (std::find(out.begin(), out.end(), *region) == out.end())
            {
                out.push_back(*region);
            }
        }

        return true;
    }

    std::string ManualConnectionPath(std::string_view match_id)
    {
        if (match_id.empty() || match_id.size() > kMaxMatchIdLength || !IsCredential(match_id))
        {
            return {};
        }

        std::string path = "/matchmaking/matches/";

        path += match_id;
        path += "/manual-connection";

        return path;
    }

    bool DecodeManualConnection(std::string_view body, ManualConnection& out)
    {
        tao::json::value root;

        if (!Parse(body, root))
        {
            return false;
        }

        const std::string* host = FindString(root, "host");
        const std::string* password = FindString(root, "password");
        const std::string* token = FindString(root, "manualToken");
        const tao::json::value* port = root.find("port");

        if (host == nullptr || password == nullptr || token == nullptr || port == nullptr || !port->is_number())
        {
            return false;
        }

        double port_number = port->as<double>();

        if (!(port_number >= 1.0) || port_number > kMaxPort || port_number != std::floor(port_number))
        {
            return false;
        }

        if (!IsHost(*host) || password->size() > kMaxPasswordLength || !IsCredential(*password) ||
            !IsManualToken(*token))
        {
            return false;
        }

        out.host = *host;
        out.port = (int)port_number;
        out.password = *password;
        out.manual_token = *token;

        return true;
    }

    std::string ConnectCommand(const ManualConnection& connection)
    {
        std::string command = "setinfo \"_16c\" \"";

        command += connection.manual_token;
        command += "\"; password \"";
        command += connection.password;
        command += "\"; connect ";
        command += connection.host;
        command += ":";
        command += std::to_string(connection.port);
        command += "\n";

        return command;
    }
} // namespace competitive16
