#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "messages.h"

namespace competitive16
{
    enum class QueuePhase
    {
        // No socket, or a socket the backend has not accepted the session on yet.
        Offline,
        Authenticating,
        Idle,
        Queued,
        ReadyCheck,

        // Every player accepted; the match server is being started.
        Starting,

        // The backend sent where to connect.
        Connecting,
    };

    // The player's place in matchmaking, as the backend's messages describe it. It owns no socket:
    // the caller feeds it decoded messages and socket events, and sends what TakeOutgoing returns.
    class QueueSession
    {
        QueuePhase phase_ = QueuePhase::Offline;
        std::string token_;
        Authenticated player_;
        QueueStatus queue_;
        MatchFound match_;
        ReadyCheck ready_;
        bool ready_answered_{};
        int countdown_seconds_ = -1;
        std::optional<MatchConnect> connect_;
        std::optional<ServerError> notice_;
        bool session_rejected_{};
        std::vector<std::string> outgoing_;

    public:
        // An empty token signs out. The socket has to be reopened for a new token to be used.
        void SetToken(std::string_view token);

        void OnSocketClosed();
        void Handle(const ServerMessage& message);

        // Each returns false and sends nothing when the phase does not allow it.
        bool JoinQueue(const JoinQueueRequest& request);
        bool LeaveQueue();
        bool RespondReady(bool accepted);

        // The messages to send, oldest first; the session forgets them.
        std::vector<std::string> TakeOutgoing();

        // The match whose server is ready to be joined, once.
        std::optional<MatchConnect> TakeConnect();

        // The backend's last error or cancellation, once.
        std::optional<ServerError> TakeNotice();

        // True once after the backend refused the token; the caller has to sign in again.
        bool TakeSessionRejected();

        QueuePhase phase() const;
        const Authenticated& player() const;
        const QueueStatus& queue() const;
        const MatchFound& match() const;
        const ReadyCheck& ready() const;
        bool has_accepted() const;

        // Seconds until the match starts, or -1 when the backend has sent no countdown.
        int countdown_seconds() const;

    private:
        void On(const Ignored& message);
        void On(const Connected& message);
        void On(const Authenticated& message);
        void On(const QueueJoined& message);
        void On(const QueueStatus& message);
        void On(const QueueLeft& message);
        void On(const MatchFound& message);
        void On(const ReadyCheck& message);
        void On(const MatchCountdown& message);
        void On(const MatchServerStarting& message);
        void On(const MatchConnect& message);
        void On(const MatchCancelled& message);
        void On(const MatchFinished& message);
        void On(const ServerRestarting& message);
        void On(const ServerError& message);
        void On(const Pong& message);

        // The rail's messages; the queue has no use for them.
        void On(const SocialChanged& message);
        void On(const PresencePing& message);

        bool IsSignedIn() const;
        bool IsCurrentMatch(std::string_view match_id) const;
        void ClearMatch();
    };
} // namespace competitive16
