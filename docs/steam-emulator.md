# Running without Steam

pNextClient ships a Steam API emulator so the game starts without a running Steam client, on Windows and on Linux. It is the [Goldberg emulator](https://github.com/Detanup01/gbe_fork) (LGPLv3), built from source in this repository and installed as `steam_api_gbe.dll` (Windows) or `libsteam_api_gbe.so` (Linux) — a separate library, so the rest of pNextClient keeps its own license.

## How it works

The engine loads NextClient's `steam_api` proxy first. The proxy forwards every call to the original Steam API library (`steam_api_orig.dll` / `libsteam_api_orig.so`) while Steam is running, so players with Steam keep their real identity, avatars, server lists and VAC tickets. When that library is absent, or its `SteamAPI_Init` fails because Steam is not running, the proxy loads the emulator instead and delegates to it for the rest of the process. The emulator answers the engine's ownership and identity checks locally, so the game starts and plays on non-VAC servers.

On Linux the proxy must be the library `hw.so` loads, so the release installs the proxy as `libsteam_api.so` and keeps the original Steam library beside it as `libsteam_api_orig.so`; the launcher loads that same file, so the engine and launcher share one proxy state. The installer renames the stock file before laying the release over the game files, and the marker file `platform/steam/pnextclient-emulator.marker` tells it the rename has already happened. `steam_api.dll` is not installed on Linux.

## Player identity

On the first emulated start the emulator generates a SteamID and stores it in `steam_settings/user_steam_id.txt` next to the game. The same ID is used on every later start, so progress that servers store by SteamID survives restarts. A player who starts the game with Steam running uses their real SteamID, not the generated one.

## Limits

The emulator cannot issue real authentication tickets, so VAC-secured servers reject emulated players, and there are no Steam avatars or Steam-backed server lists while Steam is not running. NextClient's own internet server browser queries the master servers directly and works either way.

## Building the emulator

The emulator's build is separate from CMake. After checking out the submodules, run `tools/build-gbe.sh` on Linux or `tools/build-gbe.ps1` on Windows (needs Visual Studio 2026). Both copy the library into `out/gbe`, where the install manifest picks it up; the install step fails if the library is missing. The release workflows build it the same way.
