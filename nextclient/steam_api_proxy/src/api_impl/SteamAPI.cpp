#ifndef _WINDOWS
#include <tier0/platform.h>
#endif
#include <steam/steam_api.h>
#include <steam/steam_gameserver.h>
#include <steam_api_proxy/next_steam_api_proxy.h>

#ifdef _WINDOWS
#include <cstdio>
#include <Windows.h>
#include <nitro_utils/platform.h>
#else
#include <fstream>
#include <climits>
#include <iostream>

#include <signal.h>
#include <execinfo.h>

#include <nitroapi/NitroApiInterface.h>
#include <next_client_mini/client_mini.h>
#undef GetProcAddress
#include <nitro_utils/platform.h>
#endif

using namespace nitro_utils;

typedef bool (*Bool_NoParams_Func) ();
typedef void (*Void_NoParams_Func) ();
typedef void (*Void_CCallbackBase_int_Func) (class CCallbackBase* pCallback, int iCallback);
typedef void (*Void_CCallbackBase_Func) (class CCallbackBase* pCallback);
typedef void (*Void_CCallbackBase_SteamAPICall_t_Func) (class CCallbackBase* pCallback, SteamAPICall_t hAPICall);

typedef bool (*SteamGameServer_Init_Func) (uint32 unIP, uint16 usSteamPort, uint16 usGamePort, uint16 usQueryPort, EServerMode eServerMode, const char* pchVersionString);
typedef ISteamGameServer* (*SteamGameServer_Func) ();

typedef void (*SteamAPI_UseBreakpadCrashHandler_Func) (char const* pchVersion, char const* pchDate, char const* pchTime, bool bFullMemoryDumps, void* pvContext, PFNPreMinidumpCallback m_pfnPreMinidumpCallback);
typedef void (*SteamAPI_SetBreakpadAppID_Func) (uint32 unAppID);
typedef void (*SteamAPI_WriteMiniDump_Func) (uint32 uStructuredExceptionCode, void* pvExceptionInfo, uint32 uBuildID);
typedef void (*SteamAPI_SetMiniDumpComment_Func) (const char* pchMsg);

typedef ISteamUser* (*SteamUser_Func) ();
typedef ISteamFriends* (*SteamFriends_Func) ();
typedef ISteamUtils* (*SteamUtils_Func) ();
typedef ISteamMatchmaking* (*SteamMatchmaking_Func) ();
typedef ISteamUserStats* (*SteamUserStats_Func) ();
typedef ISteamApps* (*SteamApps_Func) ();
typedef ISteamNetworking* (*SteamNetworking_Func) ();
typedef ISteamMatchmakingServers* (*SteamMatchmakingServers_Func) ();
typedef ISteamRemoteStorage* (*SteamRemoteStorage_Func) ();
typedef ISteamScreenshots* (*SteamScreenshots_Func) ();
typedef ISteamHTTP* (*SteamHTTP_Func) ();
typedef ISteamUnifiedMessages* (*SteamUnifiedMessages_Func) ();

// The Steam API provider the proxy currently delegates to. The stock library is preferred so
// players with a running Steam client keep their real identity and features. When the stock
// library is absent, or its SteamAPI_Init fails (Steam is not running), the proxy switches to
// the Goldberg emulator (Detanup01/gbe_fork), which answers every call locally.
enum class SteamApiProvider
{
    None,
    Stock,
    Emulator
};

// Resolved per provider, because the two libraries expose the same functions.
struct SteamApiFuncs
{
    Bool_NoParams_Func SteamAPI_Init_func = nullptr;
    Void_NoParams_Func SteamAPI_Shutdown_func = nullptr;
    Void_NoParams_Func SteamAPI_RunCallbacks_func = nullptr;
    Void_CCallbackBase_int_Func SteamAPI_RegisterCallback_func = nullptr;
    Void_CCallbackBase_Func SteamAPI_UnregisterCallback_func = nullptr;
    Void_CCallbackBase_SteamAPICall_t_Func SteamAPI_RegisterCallResult_func = nullptr;
    Void_CCallbackBase_SteamAPICall_t_Func SteamAPI_UnregisterCallResult_func = nullptr;
    SteamAPI_UseBreakpadCrashHandler_Func SteamAPI_UseBreakpadCrashHandler_func = nullptr;
    SteamAPI_SetBreakpadAppID_Func SteamAPI_SetBreakpadAppID_func = nullptr;
    SteamAPI_WriteMiniDump_Func SteamAPI_WriteMiniDump_func = nullptr;
    SteamAPI_SetMiniDumpComment_Func SteamAPI_SetMiniDumpComment_func = nullptr;
    SteamUser_Func SteamUser_func = nullptr;
    SteamFriends_Func SteamFriends_func = nullptr;
    SteamUtils_Func SteamUtils_func = nullptr;
    SteamMatchmaking_Func SteamMatchmaking_func = nullptr;
    SteamUserStats_Func SteamUserStats_func = nullptr;
    SteamApps_Func SteamApps_func = nullptr;
    SteamNetworking_Func SteamNetworking_func = nullptr;
    SteamMatchmakingServers_Func SteamMatchmakingServers_func = nullptr;
    SteamRemoteStorage_Func SteamRemoteStorage_func = nullptr;
    SteamScreenshots_Func SteamScreenshots_func = nullptr;
    SteamHTTP_Func SteamHTTP_func = nullptr;
    SteamUnifiedMessages_Func SteamUnifiedMessages_func = nullptr;
    SteamGameServer_Init_Func SteamGameServer_Init_func = nullptr;
    Void_NoParams_Func SteamGameServer_Shutdown_func = nullptr;
    Void_NoParams_Func SteamGameServer_RunCallbacks_func = nullptr;
    SteamGameServer_Func SteamGameServer_func = nullptr;
};

static SysModule g_StockModule = nullptr;
static SysModule g_EmulatorModule = nullptr;

static SteamApiProvider g_Provider = SteamApiProvider::None;
static bool g_Initialized = false;

static SteamApiFuncs g_StockFuncs;
static SteamApiFuncs g_EmulatorFuncs;

static NextSteamProxy_ExceptionFunc g_ExceptionCallback = nullptr;

template <typename TFunc>
TFunc ResolveFunc(SysModule module, TFunc& cached, const char* name)
{
    if (cached == nullptr)
        cached = reinterpret_cast<TFunc>(GetProcAddress(module, name));

    return cached;
}

#define RESOLVE_FUNC(funcs, member, name) ResolveFunc(module, funcs.member, name)
#define RESOLVE_ALL_FUNCS(funcs) \
    RESOLVE_FUNC(funcs, SteamAPI_Init_func, "SteamAPI_Init"); \
    RESOLVE_FUNC(funcs, SteamAPI_Shutdown_func, "SteamAPI_Shutdown"); \
    RESOLVE_FUNC(funcs, SteamAPI_RunCallbacks_func, "SteamAPI_RunCallbacks"); \
    RESOLVE_FUNC(funcs, SteamAPI_RegisterCallback_func, "SteamAPI_RegisterCallback"); \
    RESOLVE_FUNC(funcs, SteamAPI_UnregisterCallback_func, "SteamAPI_UnregisterCallback"); \
    RESOLVE_FUNC(funcs, SteamAPI_RegisterCallResult_func, "SteamAPI_RegisterCallResult"); \
    RESOLVE_FUNC(funcs, SteamAPI_UnregisterCallResult_func, "SteamAPI_UnregisterCallResult"); \
    RESOLVE_FUNC(funcs, SteamAPI_UseBreakpadCrashHandler_func, "SteamAPI_UseBreakpadCrashHandler"); \
    RESOLVE_FUNC(funcs, SteamAPI_SetBreakpadAppID_func, "SteamAPI_SetBreakpadAppID"); \
    RESOLVE_FUNC(funcs, SteamAPI_WriteMiniDump_func, "SteamAPI_WriteMiniDump"); \
    RESOLVE_FUNC(funcs, SteamAPI_SetMiniDumpComment_func, "SteamAPI_SetMiniDumpComment"); \
    RESOLVE_FUNC(funcs, SteamUser_func, "SteamUser"); \
    RESOLVE_FUNC(funcs, SteamFriends_func, "SteamFriends"); \
    RESOLVE_FUNC(funcs, SteamUtils_func, "SteamUtils"); \
    RESOLVE_FUNC(funcs, SteamMatchmaking_func, "SteamMatchmaking"); \
    RESOLVE_FUNC(funcs, SteamUserStats_func, "SteamUserStats"); \
    RESOLVE_FUNC(funcs, SteamApps_func, "SteamApps"); \
    RESOLVE_FUNC(funcs, SteamNetworking_func, "SteamNetworking"); \
    RESOLVE_FUNC(funcs, SteamMatchmakingServers_func, "SteamMatchmakingServers"); \
    RESOLVE_FUNC(funcs, SteamRemoteStorage_func, "SteamRemoteStorage"); \
    RESOLVE_FUNC(funcs, SteamScreenshots_func, "SteamScreenshots"); \
    RESOLVE_FUNC(funcs, SteamHTTP_func, "SteamHTTP"); \
    RESOLVE_FUNC(funcs, SteamUnifiedMessages_func, "SteamUnifiedMessages"); \
    RESOLVE_FUNC(funcs, SteamGameServer_Init_func, "SteamGameServer_Init"); \
    RESOLVE_FUNC(funcs, SteamGameServer_Shutdown_func, "SteamGameServer_Shutdown"); \
    RESOLVE_FUNC(funcs, SteamGameServer_RunCallbacks_func, "SteamGameServer_RunCallbacks"); \
    RESOLVE_FUNC(funcs, SteamGameServer_func, "SteamGameServer")

static void ResolveAllFuncs(SysModule module, SteamApiFuncs& funcs)
{
    RESOLVE_ALL_FUNCS(funcs);
}

#ifdef _WINDOWS
static SysModule LoadStockModule()
{
    SysModule module = LoadSysModule("steam_api_orig.dll");
    if (module != nullptr)
        return module;

    return LoadSysModule("platform\\steam\\steam_api_orig.dll");
}

static SysModule LoadEmulatorModule()
{
    return LoadSysModule("steam_api_gbe.dll");
}
#else
static SysModule LoadStockModule()
{
    return LoadSysModule("libsteam_api_orig.so");
}

static SysModule LoadEmulatorModule()
{
    return LoadSysModule("libsteam_api_gbe.so");
}
#endif

#ifndef _WINDOWS
void SigHandler(int signum)
{
    std::cerr << "Crash! signal " << signum << "\n";
    std::cerr << "See backtrace in crash_backtrace.txt\n";

    void* array[100];
    size_t size = backtrace(array, sizeof(array));
    char** strings = backtrace_symbols(array, size);

    std::ofstream outfile("crash_backtrace.txt", std::ios_base::app);
    if (outfile.is_open())
    {
        outfile << "Signal " << signum << "\n";
        if (strings != nullptr)
        {
            for (size_t i = 0; i < size; i++) {
                outfile << strings[i] << "\n";
            }
        }
        outfile.close();
    }

    fflush(stdout);
    fflush(stderr);

    signal(signum, SIG_DFL);
    exit(3);
}

void SetSigHandlers()
{
    signal(SIGSEGV, SigHandler);
    signal(SIGFPE, SigHandler);
    signal(SIGILL, SigHandler);
    signal(SIGABRT, SigHandler);
}
#endif

// Loads the modules and, on Linux, initializes NitroApi and client_mini early, as the engine
// expects the first loaded Steam API library to do. The emulator is not loaded here: the stock
// library stays the first choice and the emulator is only pulled in when Steam is unavailable.
void Initialize()
{
    if (g_Initialized)
        return;

    g_Initialized = true;

#ifndef _WINDOWS
    remove("crash_backtrace.txt");
    SetSigHandlers();
#endif

    g_StockModule = LoadStockModule();
    if (g_StockModule == nullptr)
    {
#ifndef _WINDOWS
        std::cerr << "libsteam_api_orig.so not found, the emulator will be used\n";
#else
        fprintf(stderr, "steam_api_orig.dll not found, the emulator will be used\n");
#endif
    }

#ifndef _WINDOWS
    CSysModule* nitro_module = Sys_LoadModule("nitro_api2.so");
    CreateInterfaceFn nitro_factory = Sys_GetFactory(nitro_module);
    if (nitro_factory == nullptr)
        std::cerr << "nitro_factory is null\n";
    nitroapi::NitroApiInterface* nitroapi = (nitroapi::NitroApiInterface*)nitro_factory(NITROAPI_INTERFACE_VERSION, nullptr);

    CSysModule* client_mini_module = Sys_LoadModule("cstrike/cl_dlls/client_mini.so");
    CreateInterfaceFn client_mini_factory = Sys_GetFactory(client_mini_module);
    if (client_mini_factory == nullptr)
        std::cerr << "client_mini_factory is null\n";
    ClientMiniInterface* client_mini = (ClientMiniInterface*)client_mini_factory(CLIENT_MINI_INTERFACE_VERSION, nullptr);

    nitroapi->Initialize(nullptr, nullptr, nullptr);
    client_mini->Init(nitroapi);
#endif

    if (g_StockModule != nullptr)
    {
        g_Provider = SteamApiProvider::Stock;
        ResolveAllFuncs(g_StockModule, g_StockFuncs);
    }
}

// Loads the emulator and makes it the provider. Returns false when the emulator library is not
// installed, in which case SteamAPI_Init reports failure and the engine shows its own error.
bool EnsureEmulator()
{
    if (g_Provider == SteamApiProvider::Emulator)
        return true;

    if (g_EmulatorModule == nullptr)
        g_EmulatorModule = LoadEmulatorModule();

    if (g_EmulatorModule == nullptr)
    {
#ifndef _WINDOWS
        std::cerr << "libsteam_api_gbe.so not found\n";
#else
        fprintf(stderr, "steam_api_gbe.dll not found\n");
#endif
        return false;
    }

    g_Provider = SteamApiProvider::Emulator;
    ResolveAllFuncs(g_EmulatorModule, g_EmulatorFuncs);
    return true;
}

const SteamApiFuncs& ActiveFuncs()
{
    if (!g_Initialized)
        Initialize();

    if (g_Provider == SteamApiProvider::Emulator)
        return g_EmulatorFuncs;

    // Without the stock library, serve the emulator even when SteamAPI_Init has not run yet.
    if (g_Provider == SteamApiProvider::None)
        EnsureEmulator();

    return g_Provider == SteamApiProvider::Emulator ? g_EmulatorFuncs : g_StockFuncs;
}

void UnInitialize()
{
    if (!g_Initialized)
        return;

    if (g_StockModule != nullptr)
    {
        UnloadSysModule(g_StockModule);
        g_StockModule = nullptr;
    }

    if (g_EmulatorModule != nullptr)
    {
        UnloadSysModule(g_EmulatorModule);
        g_EmulatorModule = nullptr;
    }

    g_Provider = SteamApiProvider::None;
    g_Initialized = false;

    g_ExceptionCallback = nullptr;

    g_StockFuncs = SteamApiFuncs();
    g_EmulatorFuncs = SteamApiFuncs();
}

bool IsInitialized() { return g_Initialized; }

S_API void NextSteamProxy_SetSEH(NextSteamProxy_ExceptionFunc exception_callback)
{
    g_ExceptionCallback = exception_callback;
}

S_API bool SteamAPI_Init()
{
    if (!IsInitialized())
        Initialize();

    if (g_Provider == SteamApiProvider::Emulator)
        return g_EmulatorFuncs.SteamAPI_Init_func();

    if (g_Provider == SteamApiProvider::Stock && g_StockFuncs.SteamAPI_Init_func())
        return true;

    // The stock library is absent, or Steam is not running. Switch to the emulator for the rest
    // of the process: the engine must see a successful init to start without Steam.
    if (!EnsureEmulator())
        return false;

    return g_EmulatorFuncs.SteamAPI_Init_func();
}

S_API void SteamAPI_Shutdown()
{
    if (g_Provider == SteamApiProvider::Stock && g_StockFuncs.SteamAPI_Shutdown_func != nullptr)
    {
        g_StockFuncs.SteamAPI_Shutdown_func();
    }
    else if (g_Provider == SteamApiProvider::Emulator && g_EmulatorFuncs.SteamAPI_Shutdown_func != nullptr)
    {
        g_EmulatorFuncs.SteamAPI_Shutdown_func();
    }

    UnInitialize();
}

S_API void SteamAPI_RunCallbacks()
{
    ActiveFuncs().SteamAPI_RunCallbacks_func();
}

S_API void SteamAPI_RegisterCallback(class CCallbackBase* pCallback, int iCallback)
{
    ActiveFuncs().SteamAPI_RegisterCallback_func(pCallback, iCallback);
}

S_API void SteamAPI_UnregisterCallback(class CCallbackBase* pCallback)
{
    ActiveFuncs().SteamAPI_UnregisterCallback_func(pCallback);
}

S_API void SteamAPI_RegisterCallResult(class CCallbackBase* pCallback, SteamAPICall_t hAPICall)
{
    ActiveFuncs().SteamAPI_RegisterCallResult_func(pCallback, hAPICall);
}

S_API void SteamAPI_UnregisterCallResult(class CCallbackBase* pCallback, SteamAPICall_t hAPICall)
{
    ActiveFuncs().SteamAPI_UnregisterCallResult_func(pCallback, hAPICall);
}

S_API void SteamAPI_UseBreakpadCrashHandler(char const* pchVersion, char const* pchDate, char const* pchTime, bool bFullMemoryDumps, void* pvContext, PFNPreMinidumpCallback m_pfnPreMinidumpCallback)
{
    ActiveFuncs().SteamAPI_UseBreakpadCrashHandler_func(pchVersion, pchDate, pchTime, bFullMemoryDumps, pvContext, m_pfnPreMinidumpCallback);
}

S_API void SteamAPI_SetBreakpadAppID(uint32 unAppID)
{
    ActiveFuncs().SteamAPI_SetBreakpadAppID_func(unAppID);

#ifndef _WINDOWS
    SetSigHandlers();
#endif
}

S_API void SteamAPI_WriteMiniDump(uint32 uStructuredExceptionCode, void* pvExceptionInfo, uint32 uBuildID)
{
    if (g_ExceptionCallback != nullptr)
        g_ExceptionCallback(pvExceptionInfo);

    ActiveFuncs().SteamAPI_WriteMiniDump_func(uStructuredExceptionCode, pvExceptionInfo, uBuildID);
}

S_API void SteamAPI_SetMiniDumpComment(const char* pchMsg)
{
    ActiveFuncs().SteamAPI_SetMiniDumpComment_func(pchMsg);
}

S_API ISteamUser* SteamUser()
{
    return ActiveFuncs().SteamUser_func();
}

S_API ISteamFriends* SteamFriends()
{
    return ActiveFuncs().SteamFriends_func();
}

S_API ISteamUtils* SteamUtils()
{
    return ActiveFuncs().SteamUtils_func();
}

S_API ISteamMatchmaking* SteamMatchmaking()
{
    return ActiveFuncs().SteamMatchmaking_func();
}

S_API ISteamUserStats* SteamUserStats()
{
    return ActiveFuncs().SteamUserStats_func();
}

S_API ISteamApps* SteamApps()
{
    return ActiveFuncs().SteamApps_func();
}

S_API ISteamNetworking* SteamNetworking()
{
    return ActiveFuncs().SteamNetworking_func();
}

S_API ISteamMatchmakingServers* SteamMatchmakingServers()
{
    return ActiveFuncs().SteamMatchmakingServers_func();
}

S_API ISteamRemoteStorage* SteamRemoteStorage()
{
    return ActiveFuncs().SteamRemoteStorage_func();
}

S_API ISteamScreenshots* SteamScreenshots()
{
    return ActiveFuncs().SteamScreenshots_func();
}

S_API ISteamHTTP* SteamHTTP()
{
    return ActiveFuncs().SteamHTTP_func();
}

S_API ISteamUnifiedMessages* SteamUnifiedMessages()
{
    return ActiveFuncs().SteamUnifiedMessages_func();
}

S_API bool SteamGameServer_Init(uint32 unIP, uint16 usSteamPort, uint16 usGamePort, uint16 usQueryPort, EServerMode eServerMode, const char* pchVersionString)
{
    return ActiveFuncs().SteamGameServer_Init_func(unIP, usSteamPort, usGamePort, usQueryPort, eServerMode, pchVersionString);
}

S_API void SteamGameServer_Shutdown()
{
    ActiveFuncs().SteamGameServer_Shutdown_func();
}

S_API void SteamGameServer_RunCallbacks()
{
    ActiveFuncs().SteamGameServer_RunCallbacks_func();
}

S_API ISteamGameServer* SteamGameServer()
{
    return ActiveFuncs().SteamGameServer_func();
}
