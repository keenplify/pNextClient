#pragma once

#include <string>
#include <string_view>
#include <vector>

// The friends and party requests of the 1.6 Competitive backend that the in-game rail uses. The
// backend's friends.controller.ts and party.controller.ts are the contract; chat is not read.
namespace competitive16
{
    inline constexpr char kFriendsPath[] = "/friends";
    inline constexpr char kFriendRequestsPath[] = "/friends/requests";
    inline constexpr char kPartyPath[] = "/party";
    inline constexpr char kPartyInvitationsPath[] = "/party/invitations";
    inline constexpr char kPartyLeavePath[] = "/party/leave";

    // The backend's party size limit.
    inline constexpr size_t kMaxPartySize = 5;

    enum class Presence
    {
        Offline,
        Online,
        InGame,
    };

    struct Friend
    {
        std::string id;
        std::string username;
        int level{};
        Presence presence = Presence::Offline;
    };

    // A friend request someone sent to this account.
    struct FriendRequest
    {
        std::string id;
        std::string username;
        int level{};
    };

    struct FriendList
    {
        // In the backend's order: in a game, online, offline, each by name.
        std::vector<Friend> friends;
        std::vector<FriendRequest> requests;
    };

    enum class Relationship
    {
        None,
        Friend,

        // This account has asked; the other player has not answered.
        Outgoing,
        Incoming,
    };

    // A player found by name.
    struct FoundPlayer
    {
        std::string id;
        std::string username;
        int level{};
        Relationship relationship = Relationship::None;
    };

    struct PartyMember
    {
        std::string id;
        std::string username;
        int level{};
    };

    // No party when the id is empty.
    struct Party
    {
        std::string id;
        std::string leader_id;
        std::vector<PartyMember> members;
    };

    struct PartyInvitation
    {
        std::string id;
        std::string inviter;
    };

    // Empty for a text the backend would refuse: 2 to 32 letters, digits and underscores.
    std::string FriendSearchPath(std::string_view name);

    // The paths are empty for an id that is not one of the backend's.
    std::string FriendRequestAcceptPath(std::string_view request_id);

    // Declines with the DELETE method.
    std::string FriendRequestPath(std::string_view request_id);

    // Removes the friend with the DELETE method.
    std::string FriendPath(std::string_view player_id);
    std::string PartyInvitationPath(std::string_view invitation_id, bool accept);

    std::string EncodeFriendRequest(std::string_view player_id);
    std::string EncodePartyInvite(std::string_view username);

    // False for a body that is not the answer. An entry with an unusable id or name is left out,
    // so that one odd account does not hide the rest of the list.
    bool DecodeFriendList(std::string_view body, FriendList& out);
    bool DecodeFoundPlayers(std::string_view body, std::vector<FoundPlayer>& out);
    bool DecodeParty(std::string_view body, Party& out);
    bool DecodePartyInvitations(std::string_view body, std::vector<PartyInvitation>& out);

    // The "error" code of a refused request, or empty.
    std::string DecodeErrorCode(std::string_view body);
} // namespace competitive16
