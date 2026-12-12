#include <gtest/gtest.h>

#include <competitive16/auth.h>

using namespace competitive16;

TEST(Competitive16Auth, ChecksAnEmailForObviousSlips)
{
    EXPECT_TRUE(IsValidEmail("a@b.co"));
    EXPECT_FALSE(IsValidEmail(""));
    EXPECT_FALSE(IsValidEmail("ab.co"));
    EXPECT_FALSE(IsValidEmail("@b.co"));
    EXPECT_FALSE(IsValidEmail("a@"));
    EXPECT_FALSE(IsValidEmail("a@b@c"));
    EXPECT_FALSE(IsValidEmail("a b@c.d"));
    EXPECT_FALSE(IsValidEmail(std::string(250, 'a') + "@b.co"));
}

TEST(Competitive16Auth, ChecksTheBackendsFieldRules)
{
    EXPECT_TRUE(IsValidUsername("Ann_01"));
    EXPECT_FALSE(IsValidUsername("ab"));
    EXPECT_FALSE(IsValidUsername("has space"));
    EXPECT_FALSE(IsValidUsername(std::string(33, 'a')));
    EXPECT_TRUE(IsValidPassword("12345678"));
    EXPECT_FALSE(IsValidPassword("1234567"));
    EXPECT_FALSE(IsValidPassword(std::string(129, 'a')));
}

TEST(Competitive16Auth, EncodesTheRequests)
{
    std::string quoted = "pass\"word";

    EXPECT_EQ(EncodeSignIn("Ann", "password1"), R"({"password":"password1","username":"Ann"})");
    EXPECT_EQ(EncodeSignIn("Ann", quoted), "{\"password\":\"pass\\\"word\",\"username\":\"Ann\"}");
    EXPECT_EQ(EncodeRegistration("Ann", "", "password1"), R"({"password":"password1","username":"Ann"})");
    EXPECT_EQ(EncodeRegistration("Ann", "a@b.c", "password1"),
        R"({"email":"a@b.c","password":"password1","username":"Ann"})");
}

TEST(Competitive16Auth, ReadsASession)
{
    SignInResponse response = DecodeSignInResponse(200,
        R"({"token":"0123456789abcdefghij","expiresAt":"2027-01-01T00:00:00Z","player":{"id":"p1"}})");

    EXPECT_TRUE(response.ok);
    EXPECT_EQ(response.token, "0123456789abcdefghij");
    EXPECT_TRUE(response.error_code.empty());
    EXPECT_TRUE(DecodeSignInResponse(201, R"({"token":"0123456789abcdefghij"})").ok);
}

TEST(Competitive16Auth, ReadsTheBackendsError)
{
    SignInResponse response =
        DecodeSignInResponse(401, R"({"error":"INVALID_CREDENTIALS","message":"Invalid username or password"})");

    EXPECT_FALSE(response.ok);
    EXPECT_EQ(response.error_code, "INVALID_CREDENTIALS");
    EXPECT_EQ(response.error_message, "Invalid username or password");
}

TEST(Competitive16Auth, ReadsAStartedSocialSignIn)
{
    std::string token(43, 'a');
    SocialStart start = DecodeSocialStart(
        200, R"({"authorizationUrl":"https://steamcommunity.com/openid/login?x=1&y=%2F","pollToken":")" + token + R"("})");

    EXPECT_TRUE(start.ok);
    EXPECT_EQ(start.authorization_url, "https://steamcommunity.com/openid/login?x=1&y=%2F");
    EXPECT_EQ(start.poll_token, token);
    EXPECT_EQ(EncodeSocialStart("steam"), R"({"client":"game","provider":"steam"})");
}

TEST(Competitive16Auth, RefusesAnAddressThatIsNotAPlainHttpsOne)
{
    std::string token(43, 'a');

    // Each is a JSON string: another scheme, a file, a space, a quote, nothing after the scheme, a bare name.
    for (const char* url : {R"("http://example.com/")", R"("file:///C:/Windows/System32/calc.exe")", R"("https://a b/")",
             R"("https://example.com/\" & calc")", R"("https://")", R"("calc.exe")"})
    {
        std::string body = std::string(R"({"authorizationUrl":)") + url + R"(,"pollToken":")" + token + R"("})";

        EXPECT_FALSE(DecodeSocialStart(200, body).ok) << url;
    }

    EXPECT_FALSE(DecodeSocialStart(200, R"({"authorizationUrl":"https://example.com/","pollToken":"short"})").ok);
    EXPECT_FALSE(DecodeSocialStart(429, R"({"error":"TOO_MANY_ATTEMPTS"})").ok);
}

TEST(Competitive16Auth, ReadsTheStateOfASocialSignIn)
{
    std::string session = R"({"token":")" + std::string(40, 't') + R"("})";

    EXPECT_EQ(DecodeSocialPoll(202, R"({"pending":true})").state, SocialState::Pending);
    EXPECT_EQ(DecodeSocialPoll(202, R"({"pending":true,"requiresEmail":false})").state, SocialState::Pending);
    EXPECT_EQ(DecodeSocialPoll(202, R"({"pending":true,"requiresEmail":true})").state, SocialState::NeedEmail);
    EXPECT_EQ(DecodeSocialPoll(202, R"({"pending":true,"requiresPassword":true,"email":"a@b.c"})").state,
        SocialState::NeedPassword);
    EXPECT_EQ(DecodeSocialPoll(200, session).state, SocialState::SignedIn);
    EXPECT_EQ(DecodeSocialPoll(401, R"({"error":"SOCIAL_LOGIN_FAILED","message":"x"})").state, SocialState::Failed);
    EXPECT_EQ(DecodeSocialPoll(202, "nonsense").state, SocialState::Failed);
}

TEST(Competitive16Auth, CallsAnythingElseMalformed)
{
    EXPECT_EQ(DecodeSignInResponse(200, "<html>").error_code, "MALFORMED");
    EXPECT_EQ(DecodeSignInResponse(200, R"({"token":"short"})").error_code, "MALFORMED");
    EXPECT_EQ(DecodeSignInResponse(502, "Bad Gateway").error_code, "MALFORMED");
    EXPECT_EQ(DecodeSignInResponse(500, "{}").error_code, "MALFORMED");

    // A token in an error answer is not a session.
    EXPECT_FALSE(DecodeSignInResponse(401, R"({"token":"0123456789abcdefghij"})").ok);
}
