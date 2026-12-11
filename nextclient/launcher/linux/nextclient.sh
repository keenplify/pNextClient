#!/bin/bash
# Starts NextClient through the Steam runtime. Steam does not have to be running: without it the
# steam_api proxy falls back to the bundled Goldberg emulator (libsteam_api_gbe.so) and the game
# starts anyway. With Steam running the player keeps their real identity, avatars and VAC tickets.
# Arguments are passed to the game, e.g. ./nextclient.sh -windowed

GAMEROOT=$(cd "${0%/*}" && echo "$PWD")

for steam_home in "$HOME" "$HOME/snap/steam/common"; do
    for steam_dir in "$steam_home/.steam/steam" "$steam_home/.local/share/Steam"; do
        if [ -x "$steam_dir/ubuntu12_32/steam-runtime/run.sh" ]; then
            STEAM_RUNTIME_RUN="$steam_dir/ubuntu12_32/steam-runtime/run.sh"
            STEAM_HOME="$steam_home"
            break 2
        fi
    done
done

if [ -z "$STEAM_RUNTIME_RUN" ]; then
    echo "nextclient.sh: Steam runtime not found, is Steam installed?" >&2
    exit 1
fi

# snap's Steam lives in its own HOME, steamclient.so looks for the running Steam there
export HOME="$STEAM_HOME"

# with SteamAppId set hw.so skips writing steam_appid.txt (10 for cstrike), and Steam
# hands out Half-Life auth tickets that servers reject as STEAM_ID_LAN
unset SteamAppId

# set by the snap VS Code terminal, hides the system locales
unset LOCPATH

cd "$GAMEROOT" || exit 1

# The stock libsteam_api.so beside this script is the original Steam library (libsteam_api_orig.so
# for the proxy); with Steam not running the proxy switches to the Goldberg emulator.
if ! pgrep -x steam >/dev/null 2>&1 && ! pgrep -f steamwebhelper >/dev/null 2>&1; then
    echo "nextclient.sh: Steam is not running; the bundled emulator takes over." >&2
fi

# run.sh sets LD_LIBRARY_PATH itself, so ours is prepended inside it
exec "$STEAM_RUNTIME_RUN" bash -c \
    'export LD_LIBRARY_PATH="$PWD${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"; exec ./cstrike.exe "$@"' \
    nextclient "$@"
