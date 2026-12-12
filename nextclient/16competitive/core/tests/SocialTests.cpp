#include <gtest/gtest.h>

#include <competitive16/messages.h>
#include <competitive16/social.h>

using namespace competitive16;

namespace
{
    constexpr char kAnn[] = "11111111-1111-4111-8111-111111111111";
    constexpr char kBob[] = "22222222-2222-4222-8222-222222222222";
    constexpr char kRequest[] = "33333333-3333-4333-8333-333333333333";
} // namespace

TEST(Competitive16Social, BuildsPathsOnlyForTheBackendsIds)
{
    EXPECT_EQ(FriendSearchPath("an"), "/friends/search?query=an");
    EXPECT_TRUE(FriendSearchPath("a").empty());
    EXPECT_TRUE(FriendSearchPath("a&b=c").empty());
    EXPECT_TRUE(FriendSearchPath(std::string(33, 'a')).empty());
    EXPECT_EQ(FriendPath(kAnn), std::string("/friends/") + kAnn);
    EXPECT_EQ(FriendRequestAcceptPath(kRequest), std::string("/friends/requests/") + kRequest + "/accept");
    EXPECT_EQ(FriendRequestPath(kRequest), std::string("/friends/requests/") + kRequest);
    EXPECT_EQ(PartyInvitationPath(kRequest, true), std::string("/party/invitations/") + kRequest + "/accept");
    EXPECT_EQ(PartyInvitationPath(kRequest, false), std::string("/party/invitations/") + kRequest + "/decline");
    EXPECT_TRUE(FriendPath("../party/leave").empty());
    EXPECT_TRUE(PartyInvitationPath("1", true).empty());
}

TEST(Competitive16Social, EncodesTheRequests)
{
    EXPECT_EQ(EncodeFriendRequest(kAnn), std::string(R"({"playerId":")") + kAnn + R"("})");
    EXPECT_EQ(EncodePartyInvite("Ann_01"), R"({"username":"Ann_01"})");
    EXPECT_EQ(EncodePresencePong("n-1"), R"({"nonce":"n-1","type":"party_presence_pong"})");
}

TEST(Competitive16Social, DecodesTheFriendList)
{
    FriendList list;

    ASSERT_TRUE(DecodeFriendList(
        R"({"friends":[
            {"id":"11111111-1111-4111-8111-111111111111","username":"Ann","mmr":1000,"level":7,"presence":"IN_GAME"},
            {"id":"22222222-2222-4222-8222-222222222222","username":"Bob","level":41,"presence":"ONLINE"},
            {"id":"bad","username":"Eve","level":1,"presence":"ONLINE"},
            {"id":"22222222-2222-4222-8222-222222222222","username":"has space","presence":"ONLINE"}],
           "incomingRequests":[
            {"id":"33333333-3333-4333-8333-333333333333",
             "player":{"id":"22222222-2222-4222-8222-222222222222","username":"Bob"},"createdAt":"x"},
            {"id":"nope","player":{"id":"22222222-2222-4222-8222-222222222222","username":"Bob"}}]})",
        list));

    ASSERT_EQ(list.friends.size(), 2u);
    EXPECT_EQ(list.friends[0].username, "Ann");
    EXPECT_EQ(list.friends[0].level, 7);
    EXPECT_EQ(list.friends[0].presence, Presence::InGame);
    EXPECT_EQ(list.friends[1].presence, Presence::Online);
    ASSERT_EQ(list.requests.size(), 1u);
    EXPECT_EQ(list.requests[0].id, kRequest);
    EXPECT_EQ(list.requests[0].username, "Bob");
    EXPECT_EQ(list.requests[0].level, 0);

    EXPECT_FALSE(DecodeFriendList(R"({"friends":[]})", list));
    EXPECT_FALSE(DecodeFriendList("[]", list));
    EXPECT_EQ(list.friends.size(), 2u);
}

TEST(Competitive16Social, DecodesFoundPlayers)
{
    std::vector<FoundPlayer> players;

    ASSERT_TRUE(DecodeFoundPlayers(
        R"({"players":[
            {"id":"11111111-1111-4111-8111-111111111111","username":"Ann","level":3,"relationship":"OUTGOING"},
            {"id":"22222222-2222-4222-8222-222222222222","username":"Bob","level":3,"relationship":"new"}]})",
        players));

    ASSERT_EQ(players.size(), 2u);
    EXPECT_EQ(players[0].relationship, Relationship::Outgoing);
    EXPECT_EQ(players[1].relationship, Relationship::None);
    EXPECT_FALSE(DecodeFoundPlayers(R"({"error":"UNAUTHORIZED"})", players));
}

TEST(Competitive16Social, DecodesThePartyAndNoParty)
{
    Party party;

    ASSERT_TRUE(DecodeParty(
        R"({"party":{"id":"33333333-3333-4333-8333-333333333333","leaderId":"11111111-1111-4111-8111-111111111111",
            "joinSecret":"s","members":[
            {"id":"11111111-1111-4111-8111-111111111111","username":"Ann","level":7,"clientMode":"desktop"},
            {"id":"22222222-2222-4222-8222-222222222222","username":"Bob","level":2}]}})",
        party));

    EXPECT_EQ(party.leader_id, kAnn);
    ASSERT_EQ(party.members.size(), 2u);
    EXPECT_EQ(party.members[1].id, kBob);

    ASSERT_TRUE(DecodeParty(R"({"party":null})", party));
    EXPECT_TRUE(party.id.empty());
    EXPECT_TRUE(party.members.empty());

    EXPECT_FALSE(DecodeParty(R"({})", party));
    EXPECT_FALSE(DecodeParty(R"({"party":{"id":"x","leaderId":"y","members":[]}})", party));
}

TEST(Competitive16Social, DecodesPartyInvitations)
{
    std::vector<PartyInvitation> invitations;

    ASSERT_TRUE(DecodePartyInvitations(
        R"({"invitations":[
            {"id":"33333333-3333-4333-8333-333333333333","partyId":"p","createdAt":"x",
             "inviter":{"id":"11111111-1111-4111-8111-111111111111","username":"Ann"}},
            {"id":"33333333-3333-4333-8333-333333333333","inviter":{"username":"<b>"}}]})",
        invitations));

    ASSERT_EQ(invitations.size(), 1u);
    EXPECT_EQ(invitations[0].inviter, "Ann");
    EXPECT_EQ(DecodeErrorCode(R"({"error":"PARTY_FULL","message":"A party can have at most 5 players"})"), "PARTY_FULL");
    EXPECT_TRUE(DecodeErrorCode("not json").empty());
}

TEST(Competitive16Social, DecodesTheSocketsNotices)
{
    ServerMessage message;

    ASSERT_TRUE(DecodeServerMessage(R"({"type":"friend_request_received"})", message));
    EXPECT_EQ(std::get<SocialChanged>(message).what, SocialChanged::What::Friends);
    ASSERT_TRUE(DecodeServerMessage(R"({"type":"party_disbanded"})", message));
    EXPECT_EQ(std::get<SocialChanged>(message).what, SocialChanged::What::Party);
    ASSERT_TRUE(DecodeServerMessage(R"({"type":"party_invitation_received"})", message));
    EXPECT_EQ(std::get<SocialChanged>(message).what, SocialChanged::What::Invitations);
    ASSERT_TRUE(DecodeServerMessage(R"({"type":"party_presence_ping","nonce":"abc"})", message));
    EXPECT_EQ(std::get<PresencePing>(message).nonce, "abc");
    EXPECT_FALSE(DecodeServerMessage(R"({"type":"party_presence_ping"})", message));
    ASSERT_TRUE(DecodeServerMessage(R"({"type":"party_chat_message","text":"hi"})", message));
    EXPECT_TRUE(std::holds_alternative<Ignored>(message));
}
