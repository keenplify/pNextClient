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
