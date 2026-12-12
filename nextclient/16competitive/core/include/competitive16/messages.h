#pragma once

#include <string>
#include <string_view>
#include <variant>
#include <vector>

// The messages of the 1.6 Competitive matchmaking socket (/matchmaking/ws) that the in-game tab uses.
// The backend's matchmaking.contracts.ts is the contract; fields the tab does not show are not read.
namespace competitive16
{
    struct JoinQueueRequest
    {
        std::string mode;
        std::vector<std::string> map_ids;

        // Empty lets the backend choose.
        std::string preferred_region;
    };

    // A message type the tab has no use for.
    struct Ignored
    {
    };

    struct Connected
    {
    };

    struct Authenticated
    {
        std::string player_id;
        std::string username;
    };

    struct QueueJoined
    {
        std::string mode;
        std::string region;
    };

    struct QueueStatus
    {
        std::string mode;
        std::string region;
        int queued_players{};
        int players_required{};
        int position{};
    };

    struct QueueLeft
    {
        bool removed_by_admin{};
    };

    struct MatchFound
    {
        std::string match_id;
        std::string mode;
        std::string map_id;
        std::string region;
    };

    // Sent when the ready check opens and again whenever a player accepts.
    struct ReadyCheck
    {
        std::string match_id;

        // ISO 8601; empty in an update, which leaves the deadline as it was.
        std::string deadline;
        std::vector<std::string> accepted_player_ids;
        int players_required{};
    };

    struct MatchCountdown
    {
        std::string match_id;
        int seconds_remaining{};
    };

    struct MatchServerStarting
    {
        std::string match_id;
    };

    // Decoding accepts only a host, port and password that can be handed to the engine's connect
    // command unchanged; see IsSafeConnectValue.
    struct MatchConnect
    {
        std::string match_id;
        std::string host;
        int port{};
        std::string password;
        std::string join_token;
    };

    struct MatchCancelled
    {
        std::string match_id;
        std::string reason;
        std::string message;
    };

    struct MatchFinished
    {
        std::string match_id;
    };

    struct ServerRestarting
    {
        int retry_after_ms{};
    };

    struct ServerError
    {
        std::string code;
        std::string message;
    };

    struct Pong
    {
    };

    using ServerMessage = std::variant<
        Ignored,
        Connected,
        Authenticated,
        QueueJoined,
        QueueStatus,
        QueueLeft,
        MatchFound,
        ReadyCheck,
        MatchCountdown,
        MatchServerStarting,
        MatchConnect,
        MatchCancelled,
        MatchFinished,
        ServerRestarting,
        ServerError,
        Pong>;

    std::string EncodeAuthenticate(std::string_view token);
    std::string EncodeJoinQueue(const JoinQueueRequest& request);
    std::string EncodeLeaveQueue();
    std::string EncodeReadyResponse(std::string_view match_id, bool accepted);
    std::string EncodePing();

    // False for text that is not a message of the contract: malformed JSON, no type, or a known
    // type with a missing or unusable field. An unknown type decodes as Ignored.
    bool DecodeServerMessage(std::string_view text, ServerMessage& out);

    // True for a non-empty value of printable ASCII without a blank, quote, semicolon or backslash:
    // nothing that could end the argument it is passed in or start another console command.
    bool IsSafeConnectValue(std::string_view value);
} // namespace competitive16
