#pragma once

#include <string>
#include <string_view>

// The account requests of the 1.6 Competitive backend (/auth/login, /auth/register, /auth/social).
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

    // A sign-in with another service has been started: the player finishes it in a web browser
    // while this client asks the backend for the outcome.
    struct SocialStart
    {
        bool ok{};

        // An https address, safe to hand to the system's browser.
        std::string authorization_url;
        std::string poll_token;
    };

    enum class SocialState
    {
        // The player has not finished in the browser yet.
        Pending,

        // The service gave no email address; the backend needs one to create the account.
        NeedEmail,

        // An account with that email exists; its password connects the two.
        NeedPassword,
        SignedIn,
        Failed,
    };

    struct SocialPoll
    {
        SocialState state = SocialState::Failed;

        // The session when signed in; the backend's error otherwise.
        SignInResponse session;
    };

    inline constexpr char kSocialStartPath[] = "/auth/social/start";
    inline constexpr char kSocialPollPath[] = "/auth/social/complete";
    inline constexpr char kSocialEmailPath[] = "/auth/social/complete-email";
    inline constexpr char kSocialPasswordPath[] = "/auth/social/complete-password";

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

    // provider is "steam" or "discord".
    std::string EncodeSocialStart(std::string_view provider);
    std::string EncodeSocialPoll(std::string_view poll_token);
    std::string EncodeSocialEmail(std::string_view poll_token, std::string_view email);
    std::string EncodeSocialPassword(std::string_view poll_token, std::string_view password);

    SocialStart DecodeSocialStart(int status, std::string_view body);
    SocialPoll DecodeSocialPoll(int status, std::string_view body);
} // namespace competitive16
