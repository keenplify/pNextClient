#pragma once

#include <string>
#include <string_view>

// The account requests of the 1.6 Competitive backend (/auth/login, /auth/register).
namespace competitive16
{
    struct SignInResponse
    {
        bool ok{};
        std::string token;

        // The backend's error code and message; "MALFORMED" for an answer that is neither a session
        // nor an error.
        std::string error_code;
        std::string error_message;
    };

    inline constexpr char kSignInPath[] = "/auth/login";
    inline constexpr char kRegisterPath[] = "/auth/register";

    // The backend's own rules, checked before a request is sent.
    bool IsValidUsername(std::string_view username);
    bool IsValidPassword(std::string_view password);
    bool IsValidEmail(std::string_view email);

    std::string EncodeSignIn(std::string_view username, std::string_view password);

    // An empty email is left out; the backend accepts an account without one.
    std::string EncodeRegistration(std::string_view username, std::string_view email, std::string_view password);

    SignInResponse DecodeSignInResponse(int status, std::string_view body);
} // namespace competitive16
