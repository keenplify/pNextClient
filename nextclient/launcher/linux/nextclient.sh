#!/bin/bash
# Starts NextClient through the Steam runtime. Steam has to be running.
# Arguments are passed to the game, e.g. ./nextclient.sh -windowed

GAMEROOT=$(cd "${0%/*}" && echo "$PWD")

# Newer Steam clients replace ubuntu12_32/steam-runtime/run.sh with legacy-run-stub.sh,
# which runs on the host without the runtime's libraries (chromehtml.so then fails to
# load and the engine crashes). The runtime itself moved into the Steam tools
# "Legacy Steam Runtime" and "Steam Linux Runtime 1.0 (scout)", so those are used instead.
is_runtime() {
    [ -x "$1" ] || return 1
    case "$(readlink -f "$1")" in
        *legacy-run-stub.sh) return 1 ;;
    esac
}

for steam_home in "$HOME" "$HOME/snap/steam/common"; do
    for steam_dir in "$steam_home/.steam/steam" "$steam_home/.local/share/Steam"; do
        for run in "$steam_dir/ubuntu12_32/steam-runtime/run.sh" \
                   "$steam_dir/steamapps/common/LegacySteamRuntime/run.sh" \
                   "$steam_dir/steamapps/common/SteamLinuxRuntime/steam-runtime/run.sh"; do
            if is_runtime "$run"; then
                STEAM_RUNTIME_RUN="$run"
                STEAM_HOME="$steam_home"
                break 3
            fi
        done
    done
done

if [ -z "$STEAM_RUNTIME_RUN" ]; then
    echo "nextclient.sh: Steam runtime not found. Install Steam, and in Steam install the tool \"Steam Linux Runtime 1.0 (scout)\"." >&2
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

# run.sh sets LD_LIBRARY_PATH itself, so ours is prepended inside it
exec "$STEAM_RUNTIME_RUN" bash -c \
    'export LD_LIBRARY_PATH="$PWD${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"; exec ./cstrike.exe "$@"' \
    nextclient "$@"
