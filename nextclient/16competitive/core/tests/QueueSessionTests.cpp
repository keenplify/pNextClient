#include <gtest/gtest.h>

#include <competitive16/QueueSession.h>

using namespace competitive16;

namespace
{
    const JoinQueueRequest kRequest{"5v5", {"de_dust2"}, ""};

    MatchConnect ConnectTo(const std::string& match_id)
    {
        return MatchConnect{match_id, "1.2.3.4", 27015, "pw", "m_0123456789abcdefghijklmnopqrstuv"};
    }

    // A session the backend has accepted, with nothing left to send.
    QueueSession SignedIn()
    {
        QueueSession session;

        session.SetToken("token-of-twenty-chars");
        session.Handle(Connected{});
        session.Handle(Authenticated{"p1", "Ann"});
        session.TakeOutgoing();

        return session;
    }

    QueueSession InReadyCheck()
    {
        QueueSession session = SignedIn();

        session.Handle(QueueJoined{"5v5", "sea"});
        session.Handle(MatchFound{"m1", "5v5", "de_nuke", "sea"});
        session.Handle(ReadyCheck{"m1", "2026-12-12T10:00:00Z", {}, 10});

        return session;
    }
} // namespace

TEST(Competitive16QueueSession, AuthenticatesWhenTheSocketOpens)
{
    QueueSession session;

    session.SetToken("token-of-twenty-chars");
    session.Handle(Connected{});

    std::vector<std::string> sent = session.TakeOutgoing();

    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(sent[0], EncodeAuthenticate("token-of-twenty-chars"));
    EXPECT_EQ(session.phase(), QueuePhase::Authenticating);

    session.Handle(Authenticated{"p1", "Ann"});

    EXPECT_EQ(session.phase(), QueuePhase::Idle);
    EXPECT_EQ(session.player().username, "Ann");
    EXPECT_TRUE(session.TakeOutgoing().empty());
}

TEST(Competitive16QueueSession, StaysOfflineWithoutAToken)
{
    QueueSession session;

    session.Handle(Connected{});

    EXPECT_EQ(session.phase(), QueuePhase::Offline);
    EXPECT_TRUE(session.TakeOutgoing().empty());
    EXPECT_FALSE(session.JoinQueue(kRequest));
}

TEST(Competitive16QueueSession, ReportsARefusedTokenOnce)
{
    QueueSession session;

    session.SetToken("token-of-twenty-chars");
    session.Handle(Connected{});
    session.Handle(ServerError{"UNAUTHORIZED", "Session token is invalid or expired"});

    EXPECT_EQ(session.phase(), QueuePhase::Offline);
    EXPECT_TRUE(session.TakeSessionRejected());
    EXPECT_FALSE(session.TakeSessionRejected());

    // The refused token is not sent again.
    session.TakeOutgoing();
    session.Handle(Connected{});

    EXPECT_TRUE(session.TakeOutgoing().empty());
}

TEST(Competitive16QueueSession, JoinsAndLeavesTheQueue)
{
    QueueSession session = SignedIn();

    EXPECT_FALSE(session.LeaveQueue());
    ASSERT_TRUE(session.JoinQueue(kRequest));
    EXPECT_EQ(session.TakeOutgoing().at(0), EncodeJoinQueue(kRequest));

    // The phase follows the backend's answer, not the request.
    EXPECT_EQ(session.phase(), QueuePhase::Idle);

    session.Handle(QueueJoined{"5v5", "sea"});
    session.Handle(QueueStatus{"5v5", "sea", 7, 10, 3});

    EXPECT_EQ(session.phase(), QueuePhase::Queued);
    EXPECT_EQ(session.queue().queued_players, 7);
    EXPECT_FALSE(session.JoinQueue(kRequest));

    ASSERT_TRUE(session.LeaveQueue());
    EXPECT_EQ(session.TakeOutgoing().at(0), EncodeLeaveQueue());

    session.Handle(QueueLeft{});

    EXPECT_EQ(session.phase(), QueuePhase::Idle);
    EXPECT_FALSE(session.TakeNotice().has_value());
}

TEST(Competitive16QueueSession, RefusesAnEmptyQueueRequest)
{
    QueueSession session = SignedIn();

    EXPECT_FALSE(session.JoinQueue(JoinQueueRequest{"", {"de_dust2"}, ""}));
    EXPECT_FALSE(session.JoinQueue(JoinQueueRequest{"5v5", {}, ""}));
    EXPECT_TRUE(session.TakeOutgoing().empty());
}

TEST(Competitive16QueueSession, TellsWhenAnAdminRemovedThePlayer)
{
    QueueSession session = SignedIn();

    session.Handle(QueueJoined{"5v5", "sea"});
    session.Handle(QueueLeft{true});

    std::optional<ServerError> notice = session.TakeNotice();

    ASSERT_TRUE(notice.has_value());
    EXPECT_EQ(notice->code, "ADMIN_REMOVED");
}

TEST(Competitive16QueueSession, AnswersAReadyCheckOnce)
{
    QueueSession session = InReadyCheck();

    EXPECT_EQ(session.phase(), QueuePhase::ReadyCheck);
    EXPECT_EQ(session.ready().deadline, "2026-12-12T10:00:00Z");
    EXPECT_FALSE(session.has_accepted());

    ASSERT_TRUE(session.RespondReady(true));
    EXPECT_EQ(session.TakeOutgoing().at(0), EncodeReadyResponse("m1", true));
    EXPECT_FALSE(session.RespondReady(true));

    // An update carries no deadline; the first one stays.
    session.Handle(ReadyCheck{"m1", "", {"p1", "p2"}, 10});

    EXPECT_TRUE(session.has_accepted());
    EXPECT_EQ(session.ready().accepted_player_ids.size(), 2u);
    EXPECT_EQ(session.ready().deadline, "2026-12-12T10:00:00Z");
}

TEST(Competitive16QueueSession, IgnoresAnotherMatchesReadyCheck)
{
    QueueSession session = InReadyCheck();

    session.Handle(ReadyCheck{"m2", "", {"p1"}, 10});

    EXPECT_FALSE(session.has_accepted());
}

TEST(Competitive16QueueSession, HandsOutTheConnectDetailsOnce)
{
    QueueSession session = InReadyCheck();

    session.Handle(MatchServerStarting{"m1"});

    EXPECT_EQ(session.phase(), QueuePhase::Starting);

    session.Handle(MatchCountdown{"m1", 5});

    EXPECT_EQ(session.countdown_seconds(), 5);

    session.Handle(ConnectTo("m1"));

    EXPECT_EQ(session.phase(), QueuePhase::Connecting);

    std::optional<MatchConnect> connect = session.TakeConnect();

    ASSERT_TRUE(connect.has_value());
    EXPECT_EQ(connect->password, "pw");
    EXPECT_FALSE(session.TakeConnect().has_value());
}

TEST(Competitive16QueueSession, ConnectsToAMatchWithoutAReadyCheck)
{
    QueueSession session = SignedIn();

    session.Handle(ConnectTo("m9"));

    EXPECT_EQ(session.phase(), QueuePhase::Connecting);
    EXPECT_TRUE(session.TakeConnect().has_value());
}

TEST(Competitive16QueueSession, ReturnsToIdleWhenTheMatchIsCancelled)
{
    QueueSession session = InReadyCheck();

    session.Handle(MatchCancelled{"m2", "PLAYER_DECLINED", "Other match."});

    EXPECT_EQ(session.phase(), QueuePhase::ReadyCheck);

    session.Handle(MatchCancelled{"m1", "PLAYER_DECLINED", "A player declined."});

    std::optional<ServerError> notice = session.TakeNotice();

    EXPECT_EQ(session.phase(), QueuePhase::Idle);
    ASSERT_TRUE(notice.has_value());
    EXPECT_EQ(notice->code, "PLAYER_DECLINED");
    EXPECT_TRUE(session.match().match_id.empty());

    // The backend puts accepted players back in the queue.
    session.Handle(QueueJoined{"5v5", "sea"});

    EXPECT_EQ(session.phase(), QueuePhase::Queued);
}

TEST(Competitive16QueueSession, ForgetsConnectDetailsWhenTheSocketCloses)
{
    QueueSession session = SignedIn();

    session.Handle(ConnectTo("m1"));
    session.OnSocketClosed();

    EXPECT_EQ(session.phase(), QueuePhase::Offline);
    EXPECT_FALSE(session.TakeConnect().has_value());

    // The token is kept, so reopening the socket signs in again.
    session.Handle(Connected{});

    EXPECT_EQ(session.TakeOutgoing().size(), 1u);
}

TEST(Competitive16QueueSession, SignsOutOnAnEmptyToken)
{
    QueueSession session = SignedIn();

    session.SetToken("");
    session.Handle(Connected{});

    EXPECT_EQ(session.phase(), QueuePhase::Offline);
    EXPECT_TRUE(session.player().player_id.empty());
    EXPECT_TRUE(session.TakeOutgoing().empty());
}

TEST(Competitive16QueueSession, KeepsABackendErrorAsANotice)
{
    QueueSession session = SignedIn();

    session.Handle(ServerError{"MAP_UNAVAILABLE", "That map is not available."});

    std::optional<ServerError> notice = session.TakeNotice();

    ASSERT_TRUE(notice.has_value());
    EXPECT_EQ(notice->message, "That map is not available.");
    EXPECT_EQ(session.phase(), QueuePhase::Idle);
    EXPECT_FALSE(session.TakeNotice().has_value());
}
