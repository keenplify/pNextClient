# The 1.6 Competitive integration. It exists only in this fork and is never offered upstream,
# so it stays in this directory and reaches the upstream modules through as few lines as possible.
set(CMAKE_CXX_STANDARD 23)

add_subdirectory(core)

if (NOT TARGET gameui)
    return()
endif ()

# The tab is compiled into gameui instead of a library of its own: a server browser tab has to
# implement gameui's tab interface, which only gameui's own include paths and dependencies provide.
target_sources(gameui PRIVATE
        ui/src/server_browser_tab.cpp
)
target_include_directories(gameui PRIVATE ui/include)
target_link_libraries(gameui PRIVATE competitive16::core)

# The connection uses WinHTTP and the Windows credential store, so the tab is Windows only for now.
if (WIN32)
    add_subdirectory(net)

    target_sources(gameui PRIVATE
            ui/previews/previews.rc
            ui/src/CompetitiveClient.cpp
            ui/src/FriendsRail.cpp
            ui/src/MapTile.cpp
            ui/src/launcher_app.cpp
            ui/src/local_previews.cpp
            ui/src/game_window.cpp
            ui/src/MatchFoundDialog.cpp
            ui/src/ModePage.cpp
            ui/src/ProfilePage.cpp
            ui/src/TabPage.cpp
            ui/src/strings.cpp
            ui/src/web_browser.cpp
    )
    target_link_libraries(gameui PRIVATE competitive16::net)
endif ()

# A developer aid, never set for a release: the match-found screen opens with made-up figures a
# few seconds into a search, so that it can be looked at without a real match.
option(COMPETITIVE16_PREVIEW_MATCH_FOUND "Show the match-found screen during a search" OFF)
if (COMPETITIVE16_PREVIEW_MATCH_FOUND AND TARGET gameui)
    target_compile_definitions(gameui PRIVATE COMPETITIVE16_PREVIEW_MATCH_FOUND)
endif ()
