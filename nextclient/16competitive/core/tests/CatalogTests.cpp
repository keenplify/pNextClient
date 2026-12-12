#include <gtest/gtest.h>

#include <competitive16/catalog.h>

using namespace competitive16;

namespace
{
    const std::string kToken = "m_0123456789abcdefghijkl";

    std::string Connection(const std::string& host, const std::string& port, const std::string& password,
        const std::string& token)
    {
        return "{\"host\":\"" + host + "\",\"port\":" + port + ",\"password\":\"" + password + "\",\"manualToken\":\"" +
               token + "\"}";
    }

    bool DecodesConnection(const std::string& body)
    {
        ManualConnection connection;

        return DecodeManualConnection(body, connection);
    }
} // namespace

TEST(Competitive16Catalog, ListsTheModesAWebClientCanPlay)
{
    std::vector<QueueMode> modes;
    std::string body =
        R"({"modeOrder":["ffa","5v5","unrated","cs13_3v3","empty"],"modeNames":{"unrated":"RACE TO 13"},"maps":[)"
        R"({"id":"de_dust2","displayName":"Dust II","game":"cs16","supportedModes":["5v5","unrated","ffa"],"webModes":["unrated","ffa"]},)"
        R"({"id":"de_nuke","game":"cs16","webModes":["unrated"],"feedbackEnabled":true},)"
        R"({"id":"de_old","game":"cs13","webModes":["unrated","cs13_3v3"]}]})";

    ASSERT_TRUE(DecodeCatalog(body, modes));
    ASSERT_EQ(modes.size(), 2u);
    EXPECT_EQ(modes[0].id, "ffa");
    EXPECT_EQ(modes[0].name, "ffa");
    ASSERT_EQ(modes[0].maps.size(), 1u);
    EXPECT_EQ(modes[0].maps[0].name, "Dust II");
    EXPECT_EQ(modes[1].id, "unrated");
    EXPECT_EQ(modes[1].name, "RACE TO 13");
    ASSERT_EQ(modes[1].maps.size(), 2u);
    EXPECT_EQ(modes[1].maps[1].id, "de_nuke");
    EXPECT_EQ(modes[1].maps[1].name, "de_nuke");
    EXPECT_FALSE(modes[1].maps[0].for_review);
    EXPECT_TRUE(modes[1].maps[1].for_review);
}

TEST(Competitive16Catalog, OffersTheWinterPoolApartFromFreeForAll)
{
    std::vector<QueueMode> modes;
    std::string body = R"({"modeOrder":["ffa"],"maps":[{"id":"de_dust2","webModes":["ffa"]},)"
                       R"({"id":"cs_office","webModes":["ffa"]},{"id":"aim_glacier","webModes":["ffa"]}]})";

    ASSERT_TRUE(DecodeCatalog(body, modes));
    ASSERT_EQ(modes.size(), 2u);
    EXPECT_EQ(modes[0].id, "ffa");
    EXPECT_EQ(modes[0].name, "Winter FFA");
    EXPECT_EQ(modes[0].maps.size(), 2u);
    EXPECT_EQ(modes[1].id, "ffa");
    EXPECT_EQ(modes[1].name, "ffa");
    ASSERT_EQ(modes[1].maps.size(), 1u);
    EXPECT_EQ(modes[1].maps[0].id, "de_dust2");
}

TEST(Competitive16Catalog, RejectsAMalformedCatalog)
{
    std::vector<QueueMode> modes;

    EXPECT_FALSE(DecodeCatalog("", modes));
    EXPECT_FALSE(DecodeCatalog(R"({"error":"UNAUTHORIZED"})", modes));
    EXPECT_FALSE(DecodeCatalog(R"({"modeOrder":"ffa","maps":[]})", modes));
    EXPECT_TRUE(DecodeCatalog(R"({"modeOrder":[],"maps":[]})", modes));
    EXPECT_TRUE(modes.empty());
}

TEST(Competitive16Catalog, IgnoresNamesItCannotDraw)
{
    std::vector<QueueMode> modes;
    std::string body = "{\"modeOrder\":[\"ffa\"],\"modeNames\":{\"ffa\":\"a\\nb\"},"
                       "\"maps\":[{\"id\":\"de_dust2\",\"webModes\":[\"ffa\"]},{\"id\":\"Bad Map\",\"webModes\":[\"ffa\"]}]}";

    ASSERT_TRUE(DecodeCatalog(body, modes));
    ASSERT_EQ(modes.size(), 1u);
    EXPECT_EQ(modes[0].name, "ffa");
    EXPECT_EQ(modes[0].maps.size(), 1u);
}

TEST(Competitive16Catalog, TakesPicturesOnlyFromTheBackendsPreviewDirectory)
{
    std::vector<QueueMode> modes;
    std::string body =
        R"({"modeOrder":["ffa"],"maps":[)"
        R"({"id":"a","webModes":["ffa"],"previewUrl":"https://16competitive.papamo.dev/maps/previews/0a1b.webp"},)"
        R"({"id":"b","webModes":["ffa"],"previewUrl":"https://example.com/maps/previews/0a1b.webp"},)"
        R"({"id":"c","webModes":["ffa"],"previewUrl":"https://16competitive.papamo.dev/maps/previews/../x.png"},)"
        R"({"id":"d","webModes":["ffa"],"previewUrl":"https://16competitive.papamo.dev/maps/previews/a.png?x=1"},)"
        R"({"id":"e","webModes":["ffa"],"previewUrl":null}]})";

    ASSERT_TRUE(DecodeCatalog(body, modes));
    ASSERT_EQ(modes[0].maps.size(), 5u);
    EXPECT_EQ(modes[0].maps[0].preview_path, "/maps/previews/0a1b.webp");
    EXPECT_TRUE(modes[0].maps[1].preview_path.empty());
    EXPECT_TRUE(modes[0].maps[2].preview_path.empty());
    EXPECT_TRUE(modes[0].maps[3].preview_path.empty());
    EXPECT_TRUE(modes[0].maps[4].preview_path.empty());
}

TEST(Competitive16Catalog, ReadsTheProfile)
{
    Profile profile;

    ASSERT_TRUE(DecodeProfile(
        R"({"player":{"id":"1","username":"keen","mmr":891,"level":12,"levelTitle":"Gold II","wins":44,"losses":112,)"
        R"("kills":2275,"deaths":1393,"assists":338,"recentMatches":[{"mapId":"de_dust2","mode":"5v5","result":"loss",)"
        R"("score":"9-13","kills":14,"deaths":17,"assists":3,"mmrChange":-12,"completedAt":"2026-12-11T10:20:30.000Z"}],)"
        R"("activity":{"total":2,"modes":[{"id":"ffa","matches":81,"wins":15}],"maps":[{"id":"de_dust2","matches":43,"wins":11}]}}})",
        profile));
    EXPECT_EQ(profile.username, "keen");
    EXPECT_EQ(profile.mmr, 891);
    EXPECT_EQ(profile.level, 12);
    EXPECT_EQ(profile.level_title, "Gold II");
    EXPECT_EQ(profile.wins, 44);
    EXPECT_EQ(profile.losses, 112);
    EXPECT_EQ(profile.kills, 2275);
    EXPECT_EQ(profile.deaths, 1393);
    EXPECT_EQ(profile.assists, 338);
    ASSERT_EQ(profile.recent_matches.size(), 1u);
    EXPECT_EQ(profile.recent_matches[0].map_id, "de_dust2");
    EXPECT_EQ(profile.recent_matches[0].score, "9-13");
    EXPECT_EQ(profile.recent_matches[0].mmr_change, -12);
    EXPECT_EQ(profile.recent_matches[0].date, "2026-12-11");
    ASSERT_EQ(profile.played_modes.size(), 1u);
    EXPECT_EQ(profile.played_modes[0].matches, 81);
    ASSERT_EQ(profile.played_maps.size(), 1u);
    EXPECT_EQ(profile.played_maps[0].wins, 11);
    EXPECT_EQ(ProfilePath("813b177a-f0ac-4a14-8656-cc290823b683"), "/profile/players/813b177a-f0ac-4a14-8656-cc290823b683");
    EXPECT_TRUE(ProfilePath("../../auth/session").empty());
    EXPECT_FALSE(DecodeProfile(R"({"error":"INVALID_CREDENTIALS"})", profile));
}

TEST(Competitive16Catalog, ListsTheRegionsThatTakePlayers)
{
    std::vector<std::string> regions;
    std::string body = R"({"nodes":[{"id":"a","region":"sea","available":true},{"id":"b","region":"sea","available":true},)"
                       R"({"id":"c","region":"europe-east","available":true},{"id":"d","region":"sa","available":false},)"
                       R"({"id":"e","region":"Bad Region","available":true},{"id":"f","region":"-x","available":true}]})";

    ASSERT_TRUE(DecodeRegions(body, regions));
    ASSERT_EQ(regions.size(), 2u);
    EXPECT_EQ(regions[0], "sea");
    EXPECT_EQ(regions[1], "europe-east");
    EXPECT_FALSE(DecodeRegions(R"({"nodes":{}})", regions));
}

TEST(Competitive16Catalog, BuildsTheManualConnectionPath)
{
    EXPECT_EQ(ManualConnectionPath("0b1c-4d_e"), "/matchmaking/matches/0b1c-4d_e/manual-connection");
    EXPECT_TRUE(ManualConnectionPath("").empty());
    EXPECT_TRUE(ManualConnectionPath("a/b").empty());
    EXPECT_TRUE(ManualConnectionPath("a?b").empty());
    EXPECT_TRUE(ManualConnectionPath(std::string(81, 'a')).empty());
}

TEST(Competitive16Catalog, ReadsAManualConnection)
{
    ManualConnection connection;

    ASSERT_TRUE(DecodeManualConnection(Connection("sea-1.example.com", "27015", "Ab-_9", kToken), connection));
    EXPECT_EQ(connection.host, "sea-1.example.com");
    EXPECT_EQ(connection.port, 27015);
    EXPECT_EQ(ConnectCommand(connection),
        "setinfo \"_16c\" \"m_0123456789abcdefghijkl\"; password \"Ab-_9\"; connect sea-1.example.com:27015\n");

    // A server without a password, and the older token form.
    EXPECT_TRUE(DecodesConnection(Connection("1.2.3.4", "27015", "", "m_" + std::string(48, 'a'))));
}

TEST(Competitive16Catalog, RejectsAConnectionThatCouldRunCommands)
{
    std::string quote = "pw\\\";quit";

    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4;quit", "27015", "pw", kToken)));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4 ", "27015", "pw", kToken)));
    EXPECT_FALSE(DecodesConnection(Connection("-host", "27015", "pw", kToken)));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "27015", quote, kToken)));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "27015", "p w", kToken)));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "27015", "pw", "x_0123456789abcdefghijkl")));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "27015", "pw", "m_short")));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "27015", "pw", "m_0123456789abcdefghij;l")));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "0", "pw", kToken)));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "70000", "pw", kToken)));
    EXPECT_FALSE(DecodesConnection(Connection("1.2.3.4", "27015.5", "pw", kToken)));
    EXPECT_FALSE(DecodesConnection(R"({"error":"RANKED_MANUAL_CONNECTION_DISABLED"})"));
}
