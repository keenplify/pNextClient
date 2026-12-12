#include <competitive16/QueueSession.h>

#include <algorithm>
#include <utility>
#include <variant>

namespace competitive16
{
    void QueueSession::SetToken(std::string_view token)
    {
        token_ = token;

        if (token_.empty())
        {
            OnSocketClosed();
            player_ = {};
        }
    }

    void QueueSession::OnSocketClosed()
    {
        phase_ = QueuePhase::Offline;
        queue_ = {};
        connect_.reset();
        outgoing_.clear();

        ClearMatch();
    }

    void QueueSession::Handle(const ServerMessage& message)
    {
        std::visit([this](const auto& received) { On(received); }, message);
    }

    bool QueueSession::JoinQueue(const JoinQueueRequest& request)
    {
        if (phase_ != QueuePhase::Idle || request.mode.empty() || request.map_ids.empty())
        {
            return false;
        }

        outgoing_.push_back(EncodeJoinQueue(request));

        return true;
    }

    bool QueueSession::LeaveQueue()
    {
        if (phase_ != QueuePhase::Queued)
        {
            return false;
        }

        outgoing_.push_back(EncodeLeaveQueue());

        return true;
    }

    bool QueueSession::RespondReady(bool accepted)
    {
        if (phase_ != QueuePhase::ReadyCheck || ready_answered_)
        {
            return false;
        }

        ready_answered_ = true;
        outgoing_.push_back(EncodeReadyResponse(match_.match_id, accepted));

        return true;
    }

    std::vector<std::string> QueueSession::TakeOutgoing()
    {
        return std::exchange(outgoing_, {});
    }

    std::optional<MatchConnect> QueueSession::TakeConnect()
    {
        return std::exchange(connect_, std::nullopt);
    }

    std::optional<ServerError> QueueSession::TakeNotice()
    {
        return std::exchange(notice_, std::nullopt);
    }

    bool QueueSession::TakeSessionRejected()
    {
        return std::exchange(session_rejected_, false);
    }

    QueuePhase QueueSession::phase() const
    {
        return phase_;
    }

    const Authenticated& QueueSession::player() const
    {
        return player_;
    }

    const QueueStatus& QueueSession::queue() const
    {
        return queue_;
    }

    const MatchFound& QueueSession::match() const
    {
        return match_;
    }

    const ReadyCheck& QueueSession::ready() const
    {
        return ready_;
    }

    bool QueueSession::has_accepted() const
    {
        const std::vector<std::string>& accepted = ready_.accepted_player_ids;

        return std::find(accepted.begin(), accepted.end(), player_.player_id) != accepted.end();
    }

    int QueueSession::countdown_seconds() const
    {
        return countdown_seconds_;
    }

    void QueueSession::On(const Ignored&)
    {
    }

    void QueueSession::On(const Connected&)
    {
        if (token_.empty())
        {
            return;
        }

        phase_ = QueuePhase::Authenticating;
        outgoing_.push_back(EncodeAuthenticate(token_));
    }

    void QueueSession::On(const Authenticated& message)
    {
        if (phase_ != QueuePhase::Authenticating)
        {
            return;
        }

        player_ = message;
        phase_ = QueuePhase::Idle;
    }

    void QueueSession::On(const QueueJoined& message)
    {
        if (!IsSignedIn())
        {
            return;
        }

        queue_ = {};
        queue_.mode = message.mode;
        queue_.region = message.region;
        phase_ = QueuePhase::Queued;

        ClearMatch();
    }

    void QueueSession::On(const QueueStatus& message)
    {
        // A status that arrives during a ready check or later describes the queue the match left.
        if (phase_ != QueuePhase::Idle && phase_ != QueuePhase::Queued)
        {
            return;
        }

        queue_ = message;
        phase_ = QueuePhase::Queued;
    }

    void QueueSession::On(const QueueLeft& message)
    {
        if (phase_ != QueuePhase::Queued)
        {
            return;
        }

        queue_ = {};
        phase_ = QueuePhase::Idle;

        if (message.removed_by_admin)
        {
            notice_ = ServerError{"ADMIN_REMOVED", {}};
        }
    }

    void QueueSession::On(const MatchFound& message)
    {
        if (!IsSignedIn())
        {
            return;
        }

        ClearMatch();

        match_ = message;
        queue_ = {};
        phase_ = QueuePhase::ReadyCheck;
    }

    void QueueSession::On(const ReadyCheck& message)
    {
        if (phase_ != QueuePhase::ReadyCheck || !IsCurrentMatch(message.match_id))
        {
            return;
        }

        std::string deadline = message.deadline.empty() ? ready_.deadline : message.deadline;

        int seconds_allowed = message.deadline.empty() ? ready_.seconds_allowed : message.seconds_allowed;
        int decline_after_seconds =
            message.deadline.empty() ? ready_.decline_after_seconds : message.decline_after_seconds;

        ready_ = message;
        ready_.deadline = std::move(deadline);
        ready_.seconds_allowed = seconds_allowed;
        ready_.decline_after_seconds = decline_after_seconds;

        if (has_accepted())
        {
            ready_answered_ = true;
        }
    }

    void QueueSession::On(const MatchCountdown& message)
    {
        if (!IsCurrentMatch(message.match_id))
        {
            return;
        }

        countdown_seconds_ = message.seconds_remaining;
    }

    void QueueSession::On(const MatchServerStarting& message)
    {
        if (!IsSignedIn())
        {
            return;
        }

        // A match without a ready check announces itself here.
        match_.match_id = message.match_id;
        phase_ = QueuePhase::Starting;
    }

    void QueueSession::On(const MatchConnect& message)
    {
        if (!IsSignedIn())
        {
            return;
        }

        match_.match_id = message.match_id;
        connect_ = message;
        phase_ = QueuePhase::Connecting;
    }

    void QueueSession::On(const MatchCancelled& message)
    {
        if (!IsCurrentMatch(message.match_id))
        {
            return;
        }

        notice_ = ServerError{message.reason, message.message};
        connect_.reset();
        phase_ = QueuePhase::Idle;

        ClearMatch();
    }

    void QueueSession::On(const MatchFinished& message)
    {
        if (!IsCurrentMatch(message.match_id))
        {
            return;
        }

        connect_.reset();
        phase_ = QueuePhase::Idle;

        ClearMatch();
    }

    void QueueSession::On(const ServerRestarting&)
    {
    }

    void QueueSession::On(const ServerError& message)
    {
        if (phase_ == QueuePhase::Authenticating)
        {
            token_.clear();
            session_rejected_ = true;
            phase_ = QueuePhase::Offline;

            return;
        }

        notice_ = message;
    }

    void QueueSession::On(const SocialChanged&)
    {
    }

    void QueueSession::On(const PresencePing&)
    {
    }

    void QueueSession::On(const Pong&)
    {
    }

    bool QueueSession::IsSignedIn() const
    {
        return phase_ != QueuePhase::Offline && phase_ != QueuePhase::Authenticating;
    }

    bool QueueSession::IsCurrentMatch(std::string_view match_id) const
    {
        return IsSignedIn() && !match_.match_id.empty() && match_.match_id == match_id;
    }

    void QueueSession::ClearMatch()
    {
        match_ = {};
        ready_ = {};
        ready_answered_ = false;
        countdown_seconds_ = -1;
    }
} // namespace competitive16
