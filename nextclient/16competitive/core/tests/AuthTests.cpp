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

TEST(Competitive16Auth, CallsAnythingElseMalformed)
{
    EXPECT_EQ(DecodeSignInResponse(200, "<html>").error_code, "MALFORMED");
    EXPECT_EQ(DecodeSignInResponse(200, R"({"token":"short"})").error_code, "MALFORMED");
    EXPECT_EQ(DecodeSignInResponse(502, "Bad Gateway").error_code, "MALFORMED");
    EXPECT_EQ(DecodeSignInResponse(500, "{}").error_code, "MALFORMED");

    // A token in an error answer is not a session.
    EXPECT_FALSE(DecodeSignInResponse(401, R"({"token":"0123456789abcdefghij"})").ok);
}
