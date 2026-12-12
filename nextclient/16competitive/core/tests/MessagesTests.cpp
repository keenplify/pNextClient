#include <gtest/gtest.h>

#include <competitive16/messages.h>

using namespace competitive16;

namespace
{
    template<typename T>
    T Decode(const std::string& text)
    {
        ServerMessage message;

        EXPECT_TRUE(DecodeServerMessage(text, message));
        EXPECT_TRUE(std::holds_alternative<T>(message));

        return std::holds_alternative<T>(message) ? std::get<T>(message) : T{};
    }

    bool Decodes(const std::string& text)
    {
        ServerMessage message;

        return DecodeServerMessage(text, message);
    }
} // namespace

TEST(Competitive16Messages, EncodesTheClientMessages)
{
    JoinQueueRequest request{"5v5", {"de_dust2", "de_inferno"}, "sea"};

    EXPECT_EQ(EncodeAuthenticate("abc"), R"({"client":"web","token":"abc","type":"authenticate"})");
    EXPECT_EQ(EncodeJoinQueue(request),
        R"({"mapIds":["de_dust2","de_inferno"],"mode":"5v5","preferredRegion":"sea","type":"join_queue"})");
    EXPECT_EQ(EncodeReadyResponse("m1", true), R"({"accepted":true,"matchId":"m1","type":"match_ready_response"})");
    EXPECT_EQ(EncodeLeaveQueue(), R"({"type":"leave_queue"})");
    EXPECT_EQ(EncodePing(), R"({"type":"ping"})");
}

TEST(Competitive16Messages, LeavesTheRegionOutWhenNoneIsPreferred)
{
    JoinQueueRequest request{"ffa", {"de_dust2"}, ""};

    EXPECT_EQ(EncodeJoinQueue(request), R"({"mapIds":["de_dust2"],"mode":"ffa","type":"join_queue"})");
}

TEST(Competitive16Messages, EscapesWhatItEncodes)
{
    std::string quote = "a\"b";

    EXPECT_EQ(EncodeReadyResponse(quote, false),
        "{\"accepted\":false,\"matchId\":\"a\\\"b\",\"type\":\"match_ready_response\"}");
}

TEST(Competitive16Messages, DecodesTheQueueMessages)
{
    Authenticated player =
        Decode<Authenticated>(R"({"type":"authenticated","player":{"id":"p1","username":"Ann","mmr":900}})");
    QueueStatus status = Decode<QueueStatus>(
        R"({"type":"queue_status","mode":"5v5","mapIds":["de_dust2"],"queuedPlayers":7,"playersRequired":10,)"
        R"("position":3,"region":"sea","allowRegionExpansion":true})");
    QueueLeft left = Decode<QueueLeft>(R"({"type":"queue_left","mode":"5v5","mapIds":[],"reason":"ADMIN_REMOVED"})");

    EXPECT_EQ(player.player_id, "p1");
    EXPECT_EQ(player.username, "Ann");
    EXPECT_EQ(status.queued_players, 7);
    EXPECT_EQ(status.players_required, 10);
    EXPECT_EQ(status.position, 3);
    EXPECT_EQ(status.region, "sea");
    EXPECT_TRUE(left.removed_by_admin);
    EXPECT_EQ(Decode<QueueJoined>(R"({"type":"queue_joined","mode":"3v3","region":"euw"})").mode, "3v3");
}

TEST(Competitive16Messages, DecodesTheMatchMessages)
{
    MatchFound found = Decode<MatchFound>(
        R"({"type":"match_found","matchId":"m1","mode":"5v5","mapId":"de_nuke","region":"sea","hostApiUrl":"x",)"
        R"("teams":{"teamA":[{"id":"p1","username":"Ann","mmr":900}],"teamB":[]}})");
    ReadyCheck check = Decode<ReadyCheck>(
        R"({"type":"match_ready_check","matchId":"m1","deadline":"2026-12-12T10:00:00Z",)"
        R"("acceptedPlayerIds":["p1"],"playersRequired":10})");
    ReadyCheck update =
        Decode<ReadyCheck>(R"({"type":"match_ready_updated","matchId":"m1","acceptedPlayerIds":[],"playersRequired":10})");
    MatchConnect connect = Decode<MatchConnect>(
        R"({"type":"match_connect","matchId":"m1","host":"1.2.3.4","port":27015,"password":"Ab-_9",)"
        R"("joinToken":"m_0123456789abcdefghijklmnopqrstuv"})");
    MatchCancelled cancelled = Decode<MatchCancelled>(
        R"({"type":"match_cancelled","matchId":"m1","reason":"PLAYER_DECLINED","message":"A player declined."})");

    EXPECT_EQ(found.map_id, "de_nuke");
    EXPECT_EQ(check.deadline, "2026-12-12T10:00:00Z");
    ASSERT_EQ(check.accepted_player_ids.size(), 1u);
    EXPECT_TRUE(update.deadline.empty());
    EXPECT_EQ(connect.host, "1.2.3.4");
    EXPECT_EQ(connect.port, 27015);
    EXPECT_EQ(connect.password, "Ab-_9");
    EXPECT_EQ(cancelled.reason, "PLAYER_DECLINED");
    EXPECT_EQ(Decode<MatchCountdown>(R"({"type":"match_countdown","matchId":"m1","secondsRemaining":5})").seconds_remaining, 5);
    EXPECT_EQ(Decode<MatchServerStarting>(R"({"type":"match_server_starting","matchId":"m1"})").match_id, "m1");
    EXPECT_EQ(Decode<ServerError>(R"({"type":"error","code":"UNAUTHORIZED","message":"no"})").code, "UNAUTHORIZED");
}

TEST(Competitive16Messages, IgnoresTypesItDoesNotUse)
{
    Decode<Ignored>(R"({"type":"global_chat_message","text":"hi"})");
    Decode<Connected>(R"({"type":"connected","authenticated":false})");
    Decode<Pong>(R"({"type":"pong"})");
}

TEST(Competitive16Messages, RejectsWhatIsNotAMessage)
{
    EXPECT_FALSE(Decodes(""));
    EXPECT_FALSE(Decodes("[]"));
    EXPECT_FALSE(Decodes(R"({"type":5})"));
    EXPECT_FALSE(Decodes(R"({"type":"queue_status","mode":"5v5","region":"sea"})"));
    EXPECT_FALSE(Decodes(R"({"type":"queue_status","mode":"5v5","region":"sea","queuedPlayers":-1,"playersRequired":10,"position":1})"));
    EXPECT_FALSE(Decodes(R"({"type":"authenticated","player":"p1"})"));
    EXPECT_FALSE(Decodes(std::string(64, '[')));
}

TEST(Competitive16Messages, RejectsConnectDetailsThatCouldRunCommands)
{
    std::string head = R"({"type":"match_connect","matchId":"m1","joinToken":"m_0123456789abcdefghijklmnopqrstuv",)";

    std::string quoted_password = R"("host":"1.2.3.4","port":27015,"password":"pw\";quit"})";

    EXPECT_TRUE(Decodes(head + R"("host":"sea.example.com","port":27015,"password":"pw"})"));
    EXPECT_FALSE(Decodes(head + R"("host":"1.2.3.4;quit","port":27015,"password":"pw"})"));
    EXPECT_FALSE(Decodes(head + quoted_password));
    EXPECT_FALSE(Decodes(head + R"("host":"1.2.3.4","port":27015,"password":"p w"})"));
    EXPECT_FALSE(Decodes(head + R"("host":"1.2.3.4","port":27015,"password":""})"));
    EXPECT_FALSE(Decodes(head + R"("host":"1.2.3.4","port":0,"password":"pw"})"));
    EXPECT_FALSE(Decodes(head + R"("host":"1.2.3.4","port":70000,"password":"pw"})"));
    EXPECT_FALSE(Decodes(head + R"("host":"1.2.3.4","port":27015.5,"password":"pw"})"));
}
