#include <competitive16/auth.h>

#include <exception>
#include <utility>

#include <tao/json.hpp>
#include <tao/json/events/limit_nesting_depth.hpp>

namespace competitive16
{
    namespace
    {
        constexpr size_t kMaxEmailLength = 254;
        constexpr size_t kMaxJsonNestingDepth = 16;

        constexpr size_t kMinUsernameLength = 3;
        constexpr size_t kMaxUsernameLength = 32;
        constexpr size_t kMinPasswordLength = 8;
        constexpr size_t kMaxPasswordLength = 128;

        // The matchmaking socket accepts a token of this length only.
        constexpr size_t kMinTokenLength = 20;
        constexpr size_t kMaxTokenLength = 200;

        constexpr size_t kMinPollTokenLength = 32;
        constexpr size_t kMaxPollTokenLength = 128;
        constexpr size_t kMaxUrlLength = 4096;
        constexpr std::string_view kHttpsScheme = "https://";

        // Characters that end or escape an argument on a command line; none belongs in the address.
        constexpr std::string_view kUnsafeUrlCharacters = "\"'<>\\^`{|}";

        std::string ReadString(const tao::json::value& object, const char* key)
        {
            const tao::json::value* field = object.find(key);

            if (field == nullptr || !field->is_string())
            {
                return {};
            }

            return field->get_string();
        }
    } // namespace

    bool IsValidUsername(std::string_view username)
    {
        if (username.size() < kMinUsernameLength || username.size() > kMaxUsernameLength)
        {
            return false;
        }

        for (char c : username)
        {
            bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
            bool digit = c >= '0' && c <= '9';

            if (!letter && !digit && c != '_')
            {
                return false;
            }
        }

        return true;
    }

    bool IsValidPassword(std::string_view password)
    {
        return password.size() >= kMinPasswordLength && password.size() <= kMaxPasswordLength;
    }

    bool IsValidEmail(std::string_view email)
    {
        size_t at = email.find('@');

        // The backend decides what a real address is; this only catches an obvious slip.
        if (email.size() > kMaxEmailLength || at == std::string_view::npos || at == 0 || at + 1 == email.size() ||
            email.find('@', at + 1) != std::string_view::npos)
        {
            return false;
        }

        for (char c : email)
        {
            if (c <= ' ' || c > '~')
            {
                return false;
            }
        }

        return true;
    }

    std::string EncodeSignIn(std::string_view username, std::string_view password)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("username", std::string(username));
        body.try_emplace("password", std::string(password));

        return tao::json::to_string(body);
    }

    std::string EncodeRegistration(std::string_view username, std::string_view email, std::string_view password)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("username", std::string(username));
        body.try_emplace("password", std::string(password));

        if (!email.empty())
        {
            body.try_emplace("email", std::string(email));
        }

        return tao::json::to_string(body);
    }

    std::string EncodeSocialStart(std::string_view provider)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("provider", std::string(provider));
        // The backend's page for this client stays put instead of leading to the web app.
        body.try_emplace("client", "game");

        return tao::json::to_string(body);
    }

    std::string EncodeSocialPoll(std::string_view poll_token)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("pollToken", std::string(poll_token));

        return tao::json::to_string(body);
    }

    std::string EncodeSocialEmail(std::string_view poll_token, std::string_view email)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("pollToken", std::string(poll_token));
        body.try_emplace("email", std::string(email));

        return tao::json::to_string(body);
    }

    std::string EncodeSocialPassword(std::string_view poll_token, std::string_view password)
    {
        tao::json::value body = tao::json::empty_object;

        body.try_emplace("pollToken", std::string(poll_token));
        body.try_emplace("password", std::string(password));

        return tao::json::to_string(body);
    }

    SocialStart DecodeSocialStart(int status, std::string_view body)
    {
        tao::json::events::limit_nesting_depth<tao::json::events::to_value, kMaxJsonNestingDepth> parsed;
        SocialStart start;

        if (status != 200)
        {
            return start;
        }

        try
        {
            tao::json::events::from_string(parsed, body);
        }
        catch (const std::exception&)
        {
            return start;
        }

        if (!parsed.value.is_object())
        {
            return start;
        }

        std::string url = ReadString(parsed.value, "authorizationUrl");
        std::string token = ReadString(parsed.value, "pollToken");
        bool url_ok = url.size() > kHttpsScheme.size() && url.size() <= kMaxUrlLength && url.starts_with(kHttpsScheme);
        bool token_ok = token.size() >= kMinPollTokenLength && token.size() <= kMaxPollTokenLength;

        for (char character : url)
        {
            url_ok = url_ok && character > ' ' && character < 0x7f &&
                     kUnsafeUrlCharacters.find(character) == std::string_view::npos;
        }

        for (char character : token)
        {
            bool letter = (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z');

            token_ok = token_ok && (letter || (character >= '0' && character <= '9') || character == '-' || character == '_');
        }

        if (url_ok && token_ok)
        {
            start.ok = true;
            start.authorization_url = std::move(url);
            start.poll_token = std::move(token);
        }

        return start;
    }

    SocialPoll DecodeSocialPoll(int status, std::string_view body)
    {
        SocialPoll poll;

        if (status != 202)
        {
            poll.session = DecodeSignInResponse(status, body);
            poll.state = poll.session.ok ? SocialState::SignedIn : SocialState::Failed;

            return poll;
        }

        tao::json::events::limit_nesting_depth<tao::json::events::to_value, kMaxJsonNestingDepth> parsed;

        poll.session.error_code = "MALFORMED";

        try
        {
            tao::json::events::from_string(parsed, body);
        }
        catch (const std::exception&)
        {
            return poll;
        }

        if (!parsed.value.is_object())
        {
            return poll;
        }

        auto flag = [&parsed](const char* key) {
            const tao::json::value* field = parsed.value.find(key);

            return field != nullptr && field->is_boolean() && field->get_boolean();
        };

        poll.session.error_code.clear();
        poll.state = flag("requiresPassword") ? SocialState::NeedPassword
                     : flag("requiresEmail")  ? SocialState::NeedEmail
                                              : SocialState::Pending;

        return poll;
    }

    SignInResponse DecodeSignInResponse(int status, std::string_view body)
    {
        tao::json::events::limit_nesting_depth<tao::json::events::to_value, kMaxJsonNestingDepth> parsed;
        SignInResponse response;

        response.error_code = "MALFORMED";

        try
        {
            tao::json::events::from_string(parsed, body);
        }
        catch (const std::exception&)
        {
            return response;
        }

        const tao::json::value& root = parsed.value;

        if (!root.is_object())
        {
            return response;
        }

        if (status == 200 || status == 201)
        {
            std::string token = ReadString(root, "token");

            if (token.size() >= kMinTokenLength && token.size() <= kMaxTokenLength)
            {
                response.ok = true;
                response.token = std::move(token);
                response.error_code.clear();
            }

            return response;
        }

        std::string code = ReadString(root, "error");

        if (!code.empty())
        {
            response.error_code = std::move(code);
            response.error_message = ReadString(root, "message");
        }

        return response;
    }
} // namespace competitive16
