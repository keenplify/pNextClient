#include <competitive16/social.h>

#include <exception>
#include <utility>

#include <tao/json.hpp>
#include <tao/json/events/limit_nesting_depth.hpp>

#include <competitive16/auth.h>

namespace competitive16
{
    namespace
    {
        constexpr size_t kMaxJsonNestingDepth = 16;
        constexpr size_t kIdLength = 36;
        constexpr size_t kMinSearchLength = 2;
        constexpr size_t kMaxSearchLength = 32;
        constexpr size_t kMaxFriends = 500;
        constexpr size_t kMaxRequests = 100;
        constexpr size_t kMaxFoundPlayers = 12;
        constexpr size_t kMaxInvitations = 20;
        constexpr size_t kMaxErrorCodeLength = 64;
        constexpr int kMaxLevel = 1000;

        bool IsId(std::string_view id)
        {
            if (id.size() != kIdLength)
            {
                return false;
            }

            for (char c : id)
            {
                if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f') && !(c >= 'A' && c <= 'F') && c != '-')
                {
                    return false;
                }
            }

            return true;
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

        std::string ReadString(const tao::json::value& object, const char* key)
        {
            const tao::json::value* field = object.find(key);

            return field != nullptr && field->is_string() ? field->get_string() : std::string();
        }

        int ReadLevel(const tao::json::value& object)
        {
            const tao::json::value* field = object.find("level");

            if (field == nullptr || !field->is_number())
            {
                return 0;
            }

            double level = field->as<double>();

            return level >= 1 && level <= kMaxLevel ? (int)level : 0;
        }

        const tao::json::value* FindArray(const tao::json::value& object, const char* key)
        {
            const tao::json::value* field = object.find(key);

            return field != nullptr && field->is_array() ? field : nullptr;
        }

        // False for an entry to leave out.
        bool ReadPlayer(const tao::json::value& entry, std::string& id, std::string& username, int& level)
        {
            if (!entry.is_object())
            {
                return false;
            }

            id = ReadString(entry, "id");
            username = ReadString(entry, "username");
            level = ReadLevel(entry);

            return IsId(id) && IsValidUsername(username);
        }

        Presence ReadPresence(const tao::json::value& entry)
        {
            std::string presence = ReadString(entry, "presence");

            return presence == "IN_GAME" ? Presence::InGame : presence == "ONLINE" ? Presence::Online : Presence::Offline;
        }

        std::string IdPath(std::string_view prefix, std::string_view id, std::string_view suffix)
        {
            if (!IsId(id))
            {
                return {};
            }

            std::string path(prefix);

            path += id;
            path += suffix;

            return path;
        }
    } // namespace

    std::string FriendSearchPath(std::string_view name)
    {
        if (name.size() < kMinSearchLength || name.size() > kMaxSearchLength)
        {
            return {};
        }

        // A name's own characters need no escaping in a query.
        for (char c : name)
        {
            if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_')
            {
                return {};
            }
        }

        return "/friends/search?query=" + std::string(name);
    }

    std::string FriendRequestAcceptPath(std::string_view request_id)
    {
        return IdPath("/friends/requests/", request_id, "/accept");
    }

    std::string FriendRequestPath(std::string_view request_id)
    {
        return IdPath("/friends/requests/", request_id, "");
    }

    std::string FriendPath(std::string_view player_id)
    {
        return IdPath("/friends/", player_id, "");
    }

    std::string PartyInvitationPath(std::string_view invitation_id, bool accept)
    {
        return IdPath("/party/invitations/", invitation_id, accept ? "/accept" : "/decline");
    }

    std::string EncodeFriendRequest(std::string_view player_id)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("playerId", std::string(player_id));

        return tao::json::to_string(body);
    }

    std::string EncodePartyInvite(std::string_view username)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("username", std::string(username));

        return tao::json::to_string(body);
    }

    bool DecodeFriendList(std::string_view body, FriendList& out)
    {
        tao::json::value root;

        if (!Parse(body, root))
        {
            return false;
        }

        const tao::json::value* friends = FindArray(root, "friends");
        const tao::json::value* requests = FindArray(root, "incomingRequests");

        if (friends == nullptr || requests == nullptr)
        {
            return false;
        }

        FriendList list;

        for (const tao::json::value& entry : friends->get_array())
        {
            Friend player;

            if (list.friends.size() < kMaxFriends && ReadPlayer(entry, player.id, player.username, player.level))
            {
                player.presence = ReadPresence(entry);
                list.friends.push_back(std::move(player));
            }
        }

        for (const tao::json::value& entry : requests->get_array())
        {
            const tao::json::value* sender = entry.is_object() ? entry.find("player") : nullptr;
            FriendRequest request;
            std::string sender_id;

            if (sender == nullptr || list.requests.size() >= kMaxRequests ||
                !ReadPlayer(*sender, sender_id, request.username, request.level))
            {
                continue;
            }

            request.id = ReadString(entry, "id");

            if (IsId(request.id))
            {
                list.requests.push_back(std::move(request));
            }
        }

        out = std::move(list);

        return true;
    }

    bool DecodeFoundPlayers(std::string_view body, std::vector<FoundPlayer>& out)
    {
        tao::json::value root;
        const tao::json::value* players = Parse(body, root) ? FindArray(root, "players") : nullptr;

        if (players == nullptr)
        {
            return false;
        }

        std::vector<FoundPlayer> found;

        for (const tao::json::value& entry : players->get_array())
        {
            FoundPlayer player;

            if (found.size() >= kMaxFoundPlayers || !ReadPlayer(entry, player.id, player.username, player.level))
            {
                continue;
            }

            std::string relationship = ReadString(entry, "relationship");

            player.relationship = relationship == "FRIEND"     ? Relationship::Friend
                                  : relationship == "OUTGOING" ? Relationship::Outgoing
                                  : relationship == "INCOMING" ? Relationship::Incoming
                                                               : Relationship::None;
            found.push_back(std::move(player));
        }

        out = std::move(found);

        return true;
    }

    bool DecodeParty(std::string_view body, Party& out)
    {
        tao::json::value root;

        if (!Parse(body, root))
        {
            return false;
        }

        const tao::json::value* field = root.find("party");

        if (field == nullptr)
        {
            return false;
        }

        if (field->is_null())
        {
            out = Party{};

            return true;
        }

        const tao::json::value* members = field->is_object() ? FindArray(*field, "members") : nullptr;
        Party party;

        if (members == nullptr)
        {
            return false;
        }

        party.id = ReadString(*field, "id");
        party.leader_id = ReadString(*field, "leaderId");

        if (!IsId(party.id) || !IsId(party.leader_id))
        {
            return false;
        }

        for (const tao::json::value& entry : members->get_array())
        {
            PartyMember member;

            if (party.members.size() < kMaxPartySize && ReadPlayer(entry, member.id, member.username, member.level))
            {
                party.members.push_back(std::move(member));
            }
        }

        out = std::move(party);

        return true;
    }

    bool DecodePartyInvitations(std::string_view body, std::vector<PartyInvitation>& out)
    {
        tao::json::value root;
        const tao::json::value* invitations = Parse(body, root) ? FindArray(root, "invitations") : nullptr;

        if (invitations == nullptr)
        {
            return false;
        }

        std::vector<PartyInvitation> list;

        for (const tao::json::value& entry : invitations->get_array())
        {
            const tao::json::value* inviter = entry.is_object() ? entry.find("inviter") : nullptr;
            PartyInvitation invitation;

            if (inviter == nullptr || !inviter->is_object() || list.size() >= kMaxInvitations)
            {
                continue;
            }

            invitation.id = ReadString(entry, "id");
            invitation.inviter = ReadString(*inviter, "username");

            if (IsId(invitation.id) && IsValidUsername(invitation.inviter))
            {
                list.push_back(std::move(invitation));
            }
        }

        out = std::move(list);

        return true;
    }

    std::string DecodeErrorCode(std::string_view body)
    {
        tao::json::value root;

        if (!Parse(body, root))
        {
            return {};
        }

        std::string code = ReadString(root, "error");

        return code.size() <= kMaxErrorCodeLength ? code : std::string();
    }
} // namespace competitive16
