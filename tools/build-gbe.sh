#!/usr/bin/env bash
# Builds the Goldberg emulator (dep/gbe_fork) for Linux and copies the library into out/gbe,
# where the install manifest picks it up as libsteam_api_gbe.so — the Steam API fallback the
# steam_api proxy loads when Steam is not running. Run once after checking out the submodule
# (and again when the submodule advances); the install step fails loudly if the file is missing.
set -eu

cd "$(dirname "$0")/.."
REPO_ROOT="$PWD"
GBE=dep/gbe_fork
PREMAKE="$REPO_ROOT/$GBE/third-party/common/linux/premake/premake5"
ARTIFACT="$REPO_ROOT/$GBE/build/linux/gmake/release/regular/x86/libsteam_api.so"

if [ ! -f "$PREMAKE" ]; then
    echo "premake5 not found in $GBE. Check out the submodules first (git submodule update --init --recursive)." >&2
    exit 1
fi
chmod +x "$PREMAKE"

cd "$GBE"

# Protobuf's compiler is memory-hungry: too many parallel jobs get the build OOM-killed, and on
# systemd-oomd machines that can take the desktop session with it. Keep the job count low and
# let GBE_BUILD_JOBS raise it on machines with memory to spare.
JOBS="${GBE_BUILD_JOBS:-2}"

# The emulator's own build scripts select all dependency extensions by default, including the
# experimental in-game overlay, which needs XCB development headers this build does not provide.
# The regular API only needs these eight. The 64-bit variants are built for the host tools
# (protoc runs during project generation); the 32-bit libraries are what the emulator links.
"$PREMAKE" --file=premake5-deps.lua --ext-ssq --ext-zlib --ext-curl --ext-protobuf --ext-mbedtls \
    --ext-opus --ext-portaudio --ext-sdl \
    --build-ssq --build-zlib --build-curl --build-protobuf --build-mbedtls \
    --build-opus --build-portaudio --build-sdl \
    --64-build --32-build --verbose --j="$JOBS" --os=linux gmake
"$PREMAKE" --genproto --os=linux gmake
make -C build/project/gmake/linux config=release_x86 api_regular -j"$JOBS"

cd "$REPO_ROOT"
mkdir -p out/gbe
cp "$ARTIFACT" out/gbe/libsteam_api_gbe.so
echo "Built out/gbe/libsteam_api_gbe.so"
