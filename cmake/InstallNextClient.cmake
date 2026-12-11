cmake_minimum_required(VERSION 3.21)

if (NOT DEFINED INSTALL_MANIFEST OR NOT EXISTS "${INSTALL_MANIFEST}")
    message(FATAL_ERROR "InstallNextClient: INSTALL_MANIFEST must name a prepared path manifest")
endif ()
include("${INSTALL_MANIFEST}")

if (NOT INSTALL_PLATFORM STREQUAL Windows AND NOT INSTALL_PLATFORM STREQUAL Linux)
    message(FATAL_ERROR "InstallNextClient: unsupported INSTALL_PLATFORM '${INSTALL_PLATFORM}'")
endif ()
list(LENGTH INSTALL_LIBRARY_SOURCES library_count)
if (NOT library_count EQUAL 9)
    message(FATAL_ERROR "InstallNextClient: expected nine shipping library sources")
endif ()

set(DIRECTORY "${INSTALL_ASSETS_DIRECTORY}/cstrike/materials")
include("${CMAKE_CURRENT_LIST_DIR}/CheckLfsPointers.cmake")

set(destinations cstrike.exe next_engine_mini.dll FileSystem_Proxy.dll cstrike/cl_dlls/client_mini.dll)
if (INSTALL_PLATFORM STREQUAL Windows)
    list(APPEND destinations cstrike/cl_dlls/GameUI.dll steam_api.dll nitro_api2.dll vgui2.dll steam_api_gbe.dll)
else ()
    # hw.so loads GameUI by this exact name; preserve Valve's original VGUI library. hw.so loads
    # the Steam API by the name libsteam_api.so, where the proxy takes the place of the stock
    # library and forwards to it as libsteam_api_orig.so while Steam runs; the launcher loads the
    # same file, so both share one module state. steam_api.dll is deliberately not installed.
    list(APPEND destinations cstrike/cl_dlls/gameui.so libsteam_api.so nitro_api2.dll vgui2.so libsteam_api_gbe.so)
    set(VGUI2_PATH "${INSTALL_DIRECTORY}/vgui2.so")
    include("${CMAKE_CURRENT_LIST_DIR}/BackupValveVgui2.cmake")
endif ()

# The Goldberg emulator fallback the steam_api proxy loads when Steam is not running (last entry
# of the destinations) is built outside CMake by tools/build-gbe.sh / tools/build-gbe.ps1; a
# missing artifact is an installation error, not a silent loss of the emulator.
list(GET INSTALL_LIBRARY_SOURCES 8 gbe_source)
if (NOT EXISTS "${gbe_source}")
    message(FATAL_ERROR "InstallNextClient: ${gbe_source} is missing. Build the Goldberg emulator first (tools/build-gbe.sh or tools/build-gbe.ps1).")
endif ()

file(MAKE_DIRECTORY "${INSTALL_DIRECTORY}/cstrike/cl_dlls")
foreach (index RANGE 0 8)
    list(GET INSTALL_LIBRARY_SOURCES ${index} source)
    list(GET destinations ${index} destination)
    file(COPY_FILE "${source}" "${INSTALL_DIRECTORY}/${destination}")
endforeach ()

if (INSTALL_PLATFORM STREQUAL Linux)
    # The release carries the marker so the installer's update path knows not to rename the
    # proxy (libsteam_api.so) over the stock library a second time.
    file(MAKE_DIRECTORY "${INSTALL_DIRECTORY}/platform/steam")
    file(WRITE "${INSTALL_DIRECTORY}/platform/steam/pnextclient-emulator.marker" "pNextClient ships a Steam API emulator: the game does not need Steam to run.\n")
endif ()

if (INSTALL_PLATFORM STREQUAL Windows)
    file(COPY_FILE "${INSTALL_CRASHPAD_SOURCE}" "${INSTALL_DIRECTORY}/crashpad_handler.exe")
else ()
    file(COPY_FILE "${INSTALL_LINUX_LAUNCHER_SOURCE}" "${INSTALL_DIRECTORY}/nextclient.sh")
endif ()
file(COPY "${INSTALL_ASSETS_DIRECTORY}/" DESTINATION "${INSTALL_DIRECTORY}")

if (INSTALL_TRACY_SOURCE)
    get_filename_component(tracy_filename "${INSTALL_TRACY_SOURCE}" NAME)
    file(COPY_FILE "${INSTALL_TRACY_SOURCE}" "${INSTALL_DIRECTORY}/${tracy_filename}")
endif ()
