# 1.6 Competitive integration

The in-game side of 1.6 Competitive: signing in, queueing and connecting to a match from a tab of the server browser. It exists only in this fork and is never offered upstream.

## Keep it apart from upstream

`main` is merged with upstream regularly, so everything of this feature lives in this directory. Do not add its code, strings or layouts to an upstream file. The whole contact with upstream is a few single lines: `add_subdirectory(nextclient/16competitive)` in the root `CMakeLists.txt`, and later one link line in `gameui` and the tab's registration in `ServerBrowserDialog.cpp`. Keep each of them one line that can be re-added after a conflict.

Translations go in this feature's own `16competitive_<language>.txt` resource files, not in `nextclient_<language>.txt`.

## Layout

| Path | What it is |
|---|---|
| `core` | `competitive16::core`: the matchmaking socket's messages and the queue's state. No engine, VGUI or network dependency. |

## Rules

- The backend (`keenplify/16competitive`, `src/matchmaking/matchmaking.contracts.ts`) is the contract and stays authoritative. This client decides nothing about rating, results or ownership.
- Treat every backend message as untrusted. A host, port, password or join token reaches the engine only after `IsSafeConnectValue` accepted it, and is passed unchanged: never strip or replace characters in a received credential.
- Never print or log a session token, a server password or a join token, and never write one to a file the game or the player reads. `QueueSession` hands the connect details out once and keeps no copy.
- Never read or write `config.cfg`.
- The client reports itself as `web`, the backend's kind for a player without the launcher-installed module. Change it only together with the backend.

## Verification

`competitive16-core-tests` covers the messages and the state machine and needs no game.
