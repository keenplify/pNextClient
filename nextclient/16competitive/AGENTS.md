# 1.6 Competitive integration

The in-game side of 1.6 Competitive: signing in, queueing and connecting to a match from a tab of the server browser. It exists only in this fork and is never offered upstream.

## Keep it apart from upstream

`main` is merged with upstream regularly, so everything of this feature lives in this directory. Do not add its code, strings or layouts to an upstream file. The whole contact with upstream is three single lines: `add_subdirectory(nextclient/16competitive)` after `gameui` in the root `CMakeLists.txt`, and in `ServerBrowserDialog.cpp` the include of `competitive16/server_browser_tab.h` and the `competitive16::AddServerBrowserTab` call. Keep each of them one line that can be re-added after a conflict. This directory's `CMakeLists.txt` adds the tab's sources to the `gameui` target itself, so `gameui`'s own build file stays untouched.

The tab's texts are tables in `ui/src/strings.cpp`, registered with VGUI's localization at run time under `#Competitive16_` tokens. Do not add them to `nextclient_<language>.txt` or another upstream resource file, and lay the controls out in code instead of a `.res` file under `assets/`.

## Layout

| Path | What it is |
|---|---|
| `core` | `competitive16::core`: the account requests, the matchmaking socket's messages and the queue's state. No engine, VGUI or network dependency. |
| `net` | `competitive16::net`: HTTPS requests, the WebSocket, the saved session token and picture decoding. Windows only (WinHTTP, the Windows credential store, WIC); it adds no dependency. |
| `ui` | The server browser tabs: `ProfilePage` (sign-in, register, the account) owns `CompetitiveClient`, the one object that talks to the backend, and places a `ModePage` per game mode right after itself. Compiled into `gameui`, because the browser treats every tab as a server list (`IGameList`) and that interface needs `gameui`'s include paths. `ui/previews` holds the stock maps' pictures, built into the module as resources. `MatchFoundDialog` covers the screen for a ready check. |

## Rules

- The backend (`keenplify/16competitive`, `src/matchmaking/matchmaking.contracts.ts`) is the contract and stays authoritative. This client decides nothing about rating, results or ownership.
- Treat every backend message as untrusted. The match server's address, password and token come from the manual connection the backend issues (`DecodeManualConnection`), which accepts only the exact forms the backend generates; they are passed to the engine unchanged: never strip or replace characters. A picture is fetched only from the backend's own preview directory.
- Never print or log a session token, a server password or a join token, and never write one to a file the game or the player reads. The connect command is built, handed to the engine and dropped.
- Never read or write `config.cfg`.
- While the desktop app (`16competitive-client.exe`) is running it answers a found match and joins the server. The tab then shows no match-found screen and sends no connect command; two joins would collide.
- Steam and Discord sign-in finish in the player's web browser. Only an `https://` address the backend returned is handed to the shell (`DecodeSocialStart`, `OpenInBrowser`).
- `COMPETITIVE16_PREVIEW_MATCH_FOUND` is a developer option that opens the match-found screen with made-up figures during a search. It is off by default and never set for a release.
- `BackendConnection` runs its work on its own threads and hands results to whoever polls it. Touch VGUI and the engine only from the page's `OnTick`, never from a worker thread, and keep every queue between them bounded.
- The client reports itself as `web`, the backend's kind for a player without the launcher-installed module. Change it only together with the backend.

## Verification

`competitive16-core-tests` covers the messages and the state machine and needs no game.

## Friends and party rail

`FriendsRail` is a strip on the right edge of the menu, shown on the main menu and the in-game menu while an account is signed in. The profile tab creates it on the browser's parent once the browser has been given to the menu, so it needs no hook of its own in upstream's files. It shows the party (always, alone included), party invitations, friend requests, friends by presence with their rank, and a search by name; chat is left to the desktop app. The rank pictures are one sheet (`ui/previews/ranks.png`) rendered from the launcher's `ProfileRankInsignia`. The backend drops a party member who does not answer `party_presence_ping`, so the client answers it whether or not the rail is shown. Friends and party requests go through the client's one-at-a-time connection as queued actions.
