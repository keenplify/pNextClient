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

        // Seconds from the backend's clock to the deadline when the check opened, or -1 when the
        // message did not say. This machine's clock is not trusted with it.
        int seconds_allowed = -1;

        // Seconds from the check's opening until the backend takes a decline; 0 when it always does.
        int decline_after_seconds{};
    };

    // The seconds from one ISO 8601 UTC time to another, or -1 when either is malformed or the
    // second is not later.
    int SecondsBetween(std::string_view from, std::string_view to);

    struct MatchCountdown
    {
        std::string match_id;
        int seconds_remaining{};
    };

    struct MatchServerStarting
    {
        std::string match_id;
    };

    // The match server is ready. The message's own address and password are not read: this client
    // joins with the manual connection it asks the backend for (catalog.h).
    struct MatchConnect
    {
        std::string match_id;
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

    // The friends list, the party or the party invitations changed; the rail asks for them again.
    struct SocialChanged
    {
        enum class What
        {
            Friends,
            Party,
            Invitations,
        };

        What what{};
    };

    // The backend checks that a party member is still there; unanswered, the member is dropped.
    struct PresencePing
    {
        std::string nonce;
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
        Pong,
        SocialChanged,
        PresencePing>;

    std::string EncodeAuthenticate(std::string_view token);
    std::string EncodeJoinQueue(const JoinQueueRequest& request);
    std::string EncodeLeaveQueue();
    std::string EncodeReadyResponse(std::string_view match_id, bool accepted);
    std::string EncodePing();
    std::string EncodePresencePong(std::string_view nonce);

    // False for text that is not a message of the contract: malformed JSON, no type, or a known
    // type with a missing or unusable field. An unknown type decodes as Ignored.
    bool DecodeServerMessage(std::string_view text, ServerMessage& out);
} // namespace competitive16
