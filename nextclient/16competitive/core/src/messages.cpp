#include <competitive16/messages.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>

#include <tao/json.hpp>
#include <tao/json/events/limit_nesting_depth.hpp>

namespace competitive16
{
    namespace
    {
        // The recursive JSON parser takes stack for every nesting level. The deepest message the tab
        // reads nests four levels (teams, a team, a player); the rest is room for later revisions.
        constexpr size_t kMaxNonceLength = 64;
        constexpr size_t kMaxJsonNestingDepth = 16;

        // The backend names this client kind for modes that need no launcher-installed module.
        constexpr char kClientKind[] = "web";

        bool ReadString(const tao::json::value& object, const char* key, std::string& out)
        {
            const tao::json::value* field = object.find(key);

            if (field == nullptr || !field->is_string())
            {
                return false;
            }

            out = field->get_string();

            return true;
        }

        bool ReadInt(const tao::json::value& object, const char* key, int& out)
        {
            const tao::json::value* field = object.find(key);

            if (field == nullptr || !field->is_number())
            {
                return false;
            }

            double number = field->as<double>();

            if (!(number >= 0.0) || number > (double)std::numeric_limits<int>::max() || number != std::floor(number))
            {
                return false;
            }

            out = (int)number;

            return true;
        }

        bool ReadStringArray(const tao::json::value& object, const char* key, std::vector<std::string>& out)
        {
            const tao::json::value* field = object.find(key);

            if (field == nullptr || !field->is_array())
            {
                return false;
            }

            out.clear();

            for (const tao::json::value& item : field->get_array())
            {
                if (!item.is_string())
                {
                    return false;
                }

                out.emplace_back(item.get_string());
            }

            return true;
        }

        bool DecodeAuthenticated(const tao::json::value& root, ServerMessage& out)
        {
            const tao::json::value* player = root.find("player");
            Authenticated message;

            if (player == nullptr || !player->is_object())
            {
                return false;
            }

            if (!ReadString(*player, "id", message.player_id) || !ReadString(*player, "username", message.username))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        bool DecodeQueueJoined(const tao::json::value& root, ServerMessage& out)
        {
            QueueJoined message;

            if (!ReadString(root, "mode", message.mode) || !ReadString(root, "region", message.region))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        bool DecodeQueueStatus(const tao::json::value& root, ServerMessage& out)
        {
            QueueStatus message;

            if (!ReadString(root, "mode", message.mode) || !ReadString(root, "region", message.region))
            {
                return false;
            }

            if (!ReadInt(root, "queuedPlayers", message.queued_players) ||
                !ReadInt(root, "playersRequired", message.players_required) ||
                !ReadInt(root, "position", message.position))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        bool DecodeQueueLeft(const tao::json::value& root, ServerMessage& out)
        {
            QueueLeft message;
            std::string reason;

            message.removed_by_admin = ReadString(root, "reason", reason) && reason == "ADMIN_REMOVED";
            out = message;

            return true;
        }

        bool DecodeMatchFound(const tao::json::value& root, ServerMessage& out)
        {
            MatchFound message;

            if (!ReadString(root, "matchId", message.match_id) || !ReadString(root, "mode", message.mode) ||
                !ReadString(root, "mapId", message.map_id) || !ReadString(root, "region", message.region))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        constexpr int kMaxReadySeconds = 600;

        // Seconds since 1970 of "YYYY-MM-DDTHH:MM:SS", whatever follows the seconds.
        bool ParseUtcSeconds(std::string_view text, long long& out)
        {
            constexpr std::string_view kShape = "0000-00-00T00:00:00";

            if (text.size() < kShape.size())
            {
                return false;
            }

            for (size_t i = 0; i < kShape.size(); i++)
            {
                bool digit = text[i] >= '0' && text[i] <= '9';

                if (kShape[i] == '0' ? !digit : text[i] != kShape[i])
                {
                    return false;
                }
            }

            auto number = [text](size_t offset, size_t length) {
                int value = 0;

                std::from_chars(text.data() + offset, text.data() + offset + length, value);

                return value;
            };

            std::chrono::year_month_day date{std::chrono::year(number(0, 4)), std::chrono::month(number(5, 2)),
                std::chrono::day(number(8, 2))};

            if (!date.ok() || number(11, 2) > 23 || number(14, 2) > 59 || number(17, 2) > 60)
            {
                return false;
            }

            out = std::chrono::sys_days(date).time_since_epoch().count() * 86400LL + number(11, 2) * 3600 +
                  number(14, 2) * 60 + number(17, 2);

            return true;
        }

        bool DecodeReadyCheck(const tao::json::value& root, bool update, ServerMessage& out)
        {
            ReadyCheck message;

            if (!ReadString(root, "matchId", message.match_id) ||
                !ReadStringArray(root, "acceptedPlayerIds", message.accepted_player_ids) ||
                !ReadInt(root, "playersRequired", message.players_required))
            {
                return false;
            }

            if (!update && !ReadString(root, "deadline", message.deadline))
            {
                return false;
            }

            std::string server_now;

            if (!update && ReadString(root, "serverNow", server_now))
            {
                int seconds = SecondsBetween(server_now, message.deadline);

                message.seconds_allowed = seconds <= kMaxReadySeconds ? seconds : -1;

                std::string decline_from;

                if (ReadString(root, "declineAvailableAt", decline_from))
                {
                    message.decline_after_seconds = std::clamp(SecondsBetween(server_now, decline_from), 0, kMaxReadySeconds);
                }
            }

            out = std::move(message);

            return true;
        }

        bool DecodeMatchCountdown(const tao::json::value& root, ServerMessage& out)
        {
            MatchCountdown message;

            if (!ReadString(root, "matchId", message.match_id) ||
                !ReadInt(root, "secondsRemaining", message.seconds_remaining))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        bool DecodeMatchCancelled(const tao::json::value& root, ServerMessage& out)
        {
            MatchCancelled message;

            if (!ReadString(root, "matchId", message.match_id) || !ReadString(root, "reason", message.reason) ||
                !ReadString(root, "message", message.message))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        bool DecodeServerError(const tao::json::value& root, ServerMessage& out)
        {
            ServerError message;

            if (!ReadString(root, "code", message.code) || !ReadString(root, "message", message.message))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        template<typename T>
        bool DecodeMatchId(const tao::json::value& root, ServerMessage& out)
        {
            T message;

            if (!ReadString(root, "matchId", message.match_id))
            {
                return false;
            }

            out = std::move(message);

            return true;
        }

        bool DecodeServerRestarting(const tao::json::value& root, ServerMessage& out)
        {
            ServerRestarting message;

            if (!ReadInt(root, "retryAfterMs", message.retry_after_ms))
            {
                return false;
            }

            out = message;

            return true;
        }
    } // namespace

    std::string EncodeAuthenticate(std::string_view token)
    {
        tao::json::value message = tao::json::empty_object;

        message.try_emplace("type", "authenticate");
        message.try_emplace("token", std::string(token));
        message.try_emplace("client", kClientKind);

        return tao::json::to_string(message);
    }

    std::string EncodeJoinQueue(const JoinQueueRequest& request)
    {
        tao::json::value map_ids = tao::json::empty_array;

        for (const std::string& map_id : request.map_ids)
        {
            map_ids.emplace_back(map_id);
        }

        tao::json::value message = tao::json::empty_object;

        message.try_emplace("type", "join_queue");
        message.try_emplace("mode", request.mode);
        message.try_emplace("mapIds", std::move(map_ids));

        if (!request.preferred_region.empty())
        {
            message.try_emplace("preferredRegion", request.preferred_region);
        }

        return tao::json::to_string(message);
    }

    std::string EncodeLeaveQueue()
    {
        return R"({"type":"leave_queue"})";
    }

    int SecondsBetween(std::string_view from, std::string_view to)
    {
        long long start = 0;
        long long end = 0;

        if (!ParseUtcSeconds(from, start) || !ParseUtcSeconds(to, end) || end <= start ||
            end - start > std::numeric_limits<int>::max())
        {
            return -1;
        }

        return (int)(end - start);
    }

    std::string EncodeReadyResponse(std::string_view match_id, bool accepted)
    {
        tao::json::value message = tao::json::empty_object;

        message.try_emplace("type", "match_ready_response");
        message.try_emplace("matchId", std::string(match_id));
        message.try_emplace("accepted", accepted);

        return tao::json::to_string(message);
    }

    std::string EncodePing()
    {
        return R"({"type":"ping"})";
    }

    std::string EncodePresencePong(std::string_view nonce)
    {
        tao::json::value message = tao::json::empty_object;

        message.try_emplace("type", "party_presence_pong");
        message.try_emplace("nonce", std::string(nonce));

        return tao::json::to_string(message);
    }

    bool DecodeServerMessage(std::string_view text, ServerMessage& out)
    {
        tao::json::events::limit_nesting_depth<tao::json::events::to_value, kMaxJsonNestingDepth> parsed;

        try
        {
            tao::json::events::from_string(parsed, text);
        }
        catch (const std::exception&)
        {
            return false;
        }

        const tao::json::value& root = parsed.value;
        std::string type;

        if (!root.is_object() || !ReadString(root, "type", type))
        {
            return false;
        }

        if (type == "connected")
        {
            out = Connected{};

            return true;
        }

        if (type == "pong")
        {
            out = Pong{};

            return true;
        }

        if (type == "authenticated")
        {
            return DecodeAuthenticated(root, out);
        }

        if (type == "queue_joined")
        {
            return DecodeQueueJoined(root, out);
        }

        if (type == "queue_status")
        {
            return DecodeQueueStatus(root, out);
        }

        if (type == "queue_left")
        {
            return DecodeQueueLeft(root, out);
        }

        if (type == "match_found")
        {
            return DecodeMatchFound(root, out);
        }

        if (type == "match_ready_check")
        {
            return DecodeReadyCheck(root, false, out);
        }

        if (type == "match_ready_updated")
        {
            return DecodeReadyCheck(root, true, out);
        }

        if (type == "match_countdown")
        {
            return DecodeMatchCountdown(root, out);
        }

        if (type == "match_server_starting")
        {
            return DecodeMatchId<MatchServerStarting>(root, out);
        }

        if (type == "match_connect")
        {
            return DecodeMatchId<MatchConnect>(root, out);
        }

        if (type == "match_cancelled")
        {
            return DecodeMatchCancelled(root, out);
        }

        if (type == "match_finished")
        {
            return DecodeMatchId<MatchFinished>(root, out);
        }

        if (type == "server_restarting")
        {
            return DecodeServerRestarting(root, out);
        }

        if (type == "error")
        {
            return DecodeServerError(root, out);
        }

        if (type == "friends_updated" || type == "friend_request_received")
        {
            out = SocialChanged{SocialChanged::What::Friends};

            return true;
        }

        if (type == "party_updated" || type == "party_disbanded")
        {
            out = SocialChanged{SocialChanged::What::Party};

            return true;
        }

        if (type == "party_invitation_received")
        {
            out = SocialChanged{SocialChanged::What::Invitations};

            return true;
        }

        if (type == "party_presence_ping")
        {
            PresencePing ping;

            // The nonce goes back as it came; anything but a short one is not the backend's.
            if (!ReadString(root, "nonce", ping.nonce) || ping.nonce.empty() || ping.nonce.size() > kMaxNonceLength)
            {
                return false;
            }

            out = std::move(ping);

            return true;
        }

        out = Ignored{};

        return true;
    }
} // namespace competitive16
