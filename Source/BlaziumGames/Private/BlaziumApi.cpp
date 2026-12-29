#include "BlaziumApi.h"
#include "BlaziumNativeCrashes.h"
#include "BlaziumNativeWindows.h"

#include "BlaziumEventSender.h"
#include "BlaziumLogText.h"
#include "BlaziumMetricSender.h"
#include "BlaziumPlayerSession.h"
#include "BlaziumScreenshot.h"
#include "BlaziumTestMode.h"
#include "BlaziumWebBackend.h"
#include "BlaziumWebSessions.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

#if PLATFORM_WINDOWS
#define BLAZIUM_CALL __cdecl
#else
#define BLAZIUM_CALL
#endif

struct FBlaziumApi::FNative
{
	typedef int (BLAZIUM_CALL* InitFlatFn)(char* Err);
	typedef void (BLAZIUM_CALL* VoidFn)();
	typedef int (BLAZIUM_CALL* IntFn)();
	typedef const char* (BLAZIUM_CALL* CStrFn)();
	typedef int (BLAZIUM_CALL* ServerInitFn)(uint16 Port, const char* Version, char* Err);
	typedef const char* (BLAZIUM_CALL* CStrArgFn)(const char* Arg);
	typedef const char* (BLAZIUM_CALL* ReportBugFn)(const char* Message, const char* ClientVersion, const char* OsName, const char* Arch, const char* LogText);
	typedef const char* (BLAZIUM_CALL* ReportInGameBugFn)(const char* Message, const char* ClientVersion, const char* OsName, const char* Arch, const char* LogText, const char* BuildId, const char* ScreenshotPath);
	typedef const char* (BLAZIUM_CALL* TwoStrFn)(const char* A, const char* B);
	typedef const char* (BLAZIUM_CALL* SetStatFn)(const char* Slug, int64 Value);
	typedef const char* (BLAZIUM_CALL* ThreeStrFn)(const char* A, const char* B, const char* C);
	typedef const char* (BLAZIUM_CALL* TransferItemFn)(const char* ItemIds, int64 ItemdefId, int64 Count, const char* Direction, const char* RequestId);
	typedef const char* (BLAZIUM_CALL* SocketItemFn)(const char* ParentId, const char* ChildId, int64 Index, const char* RequestId);
	typedef const char* (BLAZIUM_CALL* ServerStatFn)(const char* Key, const char* User, const char* Slug, int64 Value);
	typedef const char* (BLAZIUM_CALL* CurrencyFn)(const char* Currency, double Amount, const char* FieldsJson);
	typedef const char* (BLAZIUM_CALL* PurchaseFn)(const char* Currency, int64 AmountCents, const char* ItemId, const char* FieldsJson);

	InitFlatFn BlaziumAPI_InitFlat = nullptr;
	VoidFn BlaziumAPI_Shutdown = nullptr;
	VoidFn BlaziumAPI_RunCallbacks = nullptr;
	IntFn BlaziumAPI_IBlaziumUser_BLoggedOn = nullptr;
	CStrFn BlaziumAPI_IBlaziumUser_GetUserUid = nullptr;
	CStrFn BlaziumAPI_IBlaziumUser_GetDisplayName = nullptr;
	CStrFn BlaziumAPI_IBlaziumUser_GetAvatarUrl = nullptr;
	CStrFn BlaziumAPI_IBlaziumUser_GetUsername = nullptr;
	CStrFn BlaziumAPI_IBlaziumUser_GetGameUid = nullptr;
	ServerInitFn BlaziumGameServer_InitFlat = nullptr;
	VoidFn BlaziumGameServer_Shutdown = nullptr;
	VoidFn BlaziumGameServer_RunCallbacks = nullptr;
	IntFn BlaziumGameServer_LogOn = nullptr;
	VoidFn BlaziumGameServer_LogOff = nullptr;
	IntFn BlaziumGameServer_BLoggedOn = nullptr;
	CStrFn BlaziumGameServer_GetServerId = nullptr;
	CStrArgFn BlaziumAPI_CreateLobby = nullptr;
	CStrArgFn BlaziumAPI_JoinLobby = nullptr;
	CStrArgFn BlaziumAPI_LobbyStatus = nullptr;
	CStrArgFn BlaziumAPI_FetchIce = nullptr;
	CStrFn BlaziumAPI_LobbySeat = nullptr;
	CStrFn BlaziumAPI_LeaveLobby = nullptr;
	CStrArgFn BlaziumAPI_SignInWithSteamTicket = nullptr;
	CStrFn BlaziumAPI_GetSteamId = nullptr;
	CStrFn BlaziumAPI_GetSteamExpires = nullptr;
	ReportBugFn BlaziumAPI_ReportBug = nullptr;
	ReportInGameBugFn BlaziumAPI_ReportInGameBug = nullptr;
	CStrFn BlaziumAPI_BugNotices = nullptr;
	CStrArgFn BlaziumAPI_AckBugNotices = nullptr;
	TwoStrFn BlaziumAPI_Ownership = nullptr;
	CStrArgFn BlaziumAPI_UnlockAchievement = nullptr;
	SetStatFn BlaziumAPI_SetStat = nullptr;
	CStrArgFn BlaziumAPI_RecordEvent = nullptr;
	TwoStrFn BlaziumAPI_RecordStandardEvents = nullptr;
	CStrFn BlaziumAPI_Progress = nullptr;
	CStrArgFn BlaziumAPI_SetPresence = nullptr;
	CStrFn BlaziumAPI_PatchNotices = nullptr;
	CStrArgFn BlaziumAPI_AckPatchNotices = nullptr;
	TransferItemFn BlaziumAPI_TransferItem = nullptr;
	SocketItemFn BlaziumAPI_SocketItem = nullptr;
	TwoStrFn BlaziumAPI_UnsocketItem = nullptr;
	ThreeStrFn BlaziumAPI_SetItemStats = nullptr;
	TwoStrFn BlaziumAPI_UseItem = nullptr;
	ThreeStrFn BlaziumGameServer_UnlockAchievement = nullptr;
	ServerStatFn BlaziumGameServer_SetStat = nullptr;
	ThreeStrFn BlaziumGameServer_RecordEvent = nullptr;
	TwoStrFn BlaziumAPI_ServerProgressRead = nullptr;
	// Added in SDK 2.1.0. Optional, so an older library still loads.
	CStrArgFn BlaziumAPI_RequestToken = nullptr;
	VoidFn BlaziumAPI_ForgetTokens = nullptr;
	// Added in SDK 2.2.0 (launcher-less sign-in). Optional, so an older library still loads.
	CStrFn BlaziumAPI_StartLogin = nullptr;
	CStrFn BlaziumAPI_LoginState = nullptr;
	CStrFn BlaziumAPI_CancelLogin = nullptr;
	CStrFn BlaziumAPI_Logout = nullptr;
	CStrFn BlaziumAPI_ExportSession = nullptr;
	CStrArgFn BlaziumAPI_RestoreSession = nullptr;
	TwoStrFn BlaziumGameServer_VerifyPlayer = nullptr;
	// Added in SDK 2.4.0 (native analytics queue & typed calls). Optional, so an older library still loads.
	TwoStrFn BlaziumAPI_TrackEvent = nullptr;
	TwoStrFn BlaziumAPI_LevelStart = nullptr;
	TwoStrFn BlaziumAPI_LevelComplete = nullptr;
	TwoStrFn BlaziumAPI_LevelFail = nullptr;
	CurrencyFn BlaziumAPI_CurrencyEarned = nullptr;
	CurrencyFn BlaziumAPI_CurrencySpent = nullptr;
	TwoStrFn BlaziumAPI_ItemAcquired = nullptr;
	TwoStrFn BlaziumAPI_ItemUsed = nullptr;
	PurchaseFn BlaziumAPI_Purchase = nullptr;
	ThreeStrFn BlaziumAPI_AdEvent = nullptr;
	ThreeStrFn BlaziumAPI_ErrorEvent = nullptr;
	TwoStrFn BlaziumAPI_Screen = nullptr;
	CStrArgFn BlaziumAPI_SetGlobalFields = nullptr;
	TwoStrFn BlaziumAPI_SetPlayerGroup = nullptr;
	CStrFn BlaziumAPI_StartSession = nullptr;
	CStrFn BlaziumAPI_EndSession = nullptr;
	CStrArgFn BlaziumAPI_SetConsent = nullptr;
	typedef const char* (BLAZIUM_CALL* ConsentTextFn)(const char* Choices, int32 Text);
	ConsentTextFn BlaziumAPI_SetConsentForText = nullptr;
	CStrArgFn BlaziumAPI_SetScene = nullptr;
	CStrArgFn BlaziumAPI_SetUserDir = nullptr;
	bool bWarnedAboutSessions = false;
	bool bAutomaticSessionRequested = false;
	CStrFn BlaziumAPI_FlushEvents = nullptr;
	CStrFn BlaziumAPI_ResetInstallId = nullptr;
	CStrFn BlaziumAPI_DeleteMyData = nullptr;
	CStrFn BlaziumAPI_FetchRemoteConfig = nullptr;
	CStrFn BlaziumAPI_RemoteConfig = nullptr;
	// Added in SDK 2.4.9.
	ReportInGameBugFn BlaziumAPI_SaveBugReport = nullptr;
	CStrFn BlaziumAPI_SavedBugReports = nullptr;
	CStrFn BlaziumAPI_ClearSavedBugReports = nullptr;
};

namespace
{
class FUtf8Arg
{
public:
	explicit FUtf8Arg(const FString& Value)
		: Converted(*Value)
	{
	}

	const char* Get() const
	{
		return reinterpret_cast<const char*>(Converted.Get());
	}

private:
	FTCHARToUTF8 Converted;
};

FString CopyUtf8(const char* Text)
{
	if (Text == nullptr || Text[0] == '\0')
	{
		return FString();
	}
	constexpr int32 MaxBytes = 1 << 20;
	int32 Len = 0;
	while (Len < MaxBytes && Text[Len] != '\0')
	{
		++Len;
	}
	if (Len >= MaxBytes)
	{
		return FString();
	}
	return FString(UTF8_TO_TCHAR(Text));
}

template <typename T>
bool BindExport(void* Dll, const TCHAR* Name, T& Out)
{
	Out = reinterpret_cast<T>(FPlatformProcess::GetDllExport(Dll, Name));
	return Out != nullptr;
}

#if BLAZIUM_WEB
FString WebCall(const TCHAR* Name, const FString& Params = TEXT("{}"))
{
	return FBlaziumWebBackend::Get().Dispatch(Name, Params);
}

FString WebField(const TCHAR* Key, const FString& Value)
{
	return FString(TEXT("{\"")) + Key + TEXT("\":\"") + FBlaziumWebBackend::EscapeJson(Value) + TEXT("\"}");
}
#endif
}

FBlaziumApi& FBlaziumApi::Get()
{
	static FBlaziumApi Instance;
	return Instance;
}

bool FBlaziumApi::EnsureLoaded()
{
	if (Dll != nullptr && Native != nullptr)
	{
		return true;
	}
#if PLATFORM_WINDOWS
	const TCHAR* FileName = TEXT("blazium_api64.dll");
#else
	const TCHAR* FileName = TEXT("libblazium_api.so");
#endif
	FString BaseDir = FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("BlaziumGames"));
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("BlaziumGames")); Plugin.IsValid())
	{
		BaseDir = Plugin->GetBaseDir();
	}
	const FString Directory = FPaths::Combine(BaseDir, TEXT("Binaries"), FPlatformProcess::GetBinariesSubdirectory());
	const FString LibraryPath = FPaths::Combine(Directory, FileName);
	LibraryPathChecked = LibraryPath;
	if (!FPaths::FileExists(LibraryPath))
	{
		return false;
	}
	Dll = FPlatformProcess::GetDllHandle(*LibraryPath);
	if (Dll == nullptr)
	{
		return false;
	}
	Native = new FNative();
	const bool Bound =
		BindExport(Dll, TEXT("BlaziumAPI_InitFlat"), Native->BlaziumAPI_InitFlat) &&
		BindExport(Dll, TEXT("BlaziumAPI_Shutdown"), Native->BlaziumAPI_Shutdown) &&
		BindExport(Dll, TEXT("BlaziumAPI_RunCallbacks"), Native->BlaziumAPI_RunCallbacks) &&
		BindExport(Dll, TEXT("BlaziumAPI_IBlaziumUser_BLoggedOn"), Native->BlaziumAPI_IBlaziumUser_BLoggedOn) &&
		BindExport(Dll, TEXT("BlaziumAPI_IBlaziumUser_GetUserUid"), Native->BlaziumAPI_IBlaziumUser_GetUserUid) &&
		BindExport(Dll, TEXT("BlaziumAPI_IBlaziumUser_GetDisplayName"), Native->BlaziumAPI_IBlaziumUser_GetDisplayName) &&
		BindExport(Dll, TEXT("BlaziumAPI_IBlaziumUser_GetAvatarUrl"), Native->BlaziumAPI_IBlaziumUser_GetAvatarUrl) &&
		BindExport(Dll, TEXT("BlaziumAPI_IBlaziumUser_GetUsername"), Native->BlaziumAPI_IBlaziumUser_GetUsername) &&
		BindExport(Dll, TEXT("BlaziumAPI_IBlaziumUser_GetGameUid"), Native->BlaziumAPI_IBlaziumUser_GetGameUid) &&
		BindExport(Dll, TEXT("BlaziumGameServer_InitFlat"), Native->BlaziumGameServer_InitFlat) &&
		BindExport(Dll, TEXT("BlaziumGameServer_Shutdown"), Native->BlaziumGameServer_Shutdown) &&
		BindExport(Dll, TEXT("BlaziumGameServer_RunCallbacks"), Native->BlaziumGameServer_RunCallbacks) &&
		BindExport(Dll, TEXT("BlaziumGameServer_LogOn"), Native->BlaziumGameServer_LogOn) &&
		BindExport(Dll, TEXT("BlaziumGameServer_LogOff"), Native->BlaziumGameServer_LogOff) &&
		BindExport(Dll, TEXT("BlaziumGameServer_BLoggedOn"), Native->BlaziumGameServer_BLoggedOn) &&
		BindExport(Dll, TEXT("BlaziumGameServer_GetServerId"), Native->BlaziumGameServer_GetServerId) &&
		BindExport(Dll, TEXT("BlaziumAPI_CreateLobby"), Native->BlaziumAPI_CreateLobby) &&
		BindExport(Dll, TEXT("BlaziumAPI_JoinLobby"), Native->BlaziumAPI_JoinLobby) &&
		BindExport(Dll, TEXT("BlaziumAPI_LobbyStatus"), Native->BlaziumAPI_LobbyStatus) &&
		BindExport(Dll, TEXT("BlaziumAPI_FetchIce"), Native->BlaziumAPI_FetchIce) &&
		BindExport(Dll, TEXT("BlaziumAPI_LobbySeat"), Native->BlaziumAPI_LobbySeat) &&
		BindExport(Dll, TEXT("BlaziumAPI_LeaveLobby"), Native->BlaziumAPI_LeaveLobby) &&
		BindExport(Dll, TEXT("BlaziumAPI_SignInWithSteamTicket"), Native->BlaziumAPI_SignInWithSteamTicket) &&
		BindExport(Dll, TEXT("BlaziumAPI_GetSteamId"), Native->BlaziumAPI_GetSteamId) &&
		BindExport(Dll, TEXT("BlaziumAPI_GetSteamExpires"), Native->BlaziumAPI_GetSteamExpires) &&
		BindExport(Dll, TEXT("BlaziumAPI_ReportBug"), Native->BlaziumAPI_ReportBug) &&
		BindExport(Dll, TEXT("BlaziumAPI_ReportInGameBug"), Native->BlaziumAPI_ReportInGameBug) &&
		BindExport(Dll, TEXT("BlaziumAPI_BugNotices"), Native->BlaziumAPI_BugNotices) &&
		BindExport(Dll, TEXT("BlaziumAPI_AckBugNotices"), Native->BlaziumAPI_AckBugNotices) &&
		BindExport(Dll, TEXT("BlaziumAPI_Ownership"), Native->BlaziumAPI_Ownership) &&
		BindExport(Dll, TEXT("BlaziumAPI_UnlockAchievement"), Native->BlaziumAPI_UnlockAchievement) &&
		BindExport(Dll, TEXT("BlaziumAPI_SetStat"), Native->BlaziumAPI_SetStat) &&
		BindExport(Dll, TEXT("BlaziumAPI_RecordEvent"), Native->BlaziumAPI_RecordEvent) &&
		BindExport(Dll, TEXT("BlaziumAPI_RecordStandardEvents"), Native->BlaziumAPI_RecordStandardEvents) &&
		BindExport(Dll, TEXT("BlaziumAPI_Progress"), Native->BlaziumAPI_Progress) &&
		BindExport(Dll, TEXT("BlaziumAPI_SetPresence"), Native->BlaziumAPI_SetPresence) &&
		BindExport(Dll, TEXT("BlaziumAPI_PatchNotices"), Native->BlaziumAPI_PatchNotices) &&
		BindExport(Dll, TEXT("BlaziumAPI_AckPatchNotices"), Native->BlaziumAPI_AckPatchNotices) &&
		BindExport(Dll, TEXT("BlaziumAPI_TransferItem"), Native->BlaziumAPI_TransferItem) &&
		BindExport(Dll, TEXT("BlaziumAPI_SocketItem"), Native->BlaziumAPI_SocketItem) &&
		BindExport(Dll, TEXT("BlaziumAPI_UnsocketItem"), Native->BlaziumAPI_UnsocketItem) &&
		BindExport(Dll, TEXT("BlaziumAPI_SetItemStats"), Native->BlaziumAPI_SetItemStats) &&
		BindExport(Dll, TEXT("BlaziumAPI_UseItem"), Native->BlaziumAPI_UseItem) &&
		BindExport(Dll, TEXT("BlaziumGameServer_UnlockAchievement"), Native->BlaziumGameServer_UnlockAchievement) &&
		BindExport(Dll, TEXT("BlaziumGameServer_SetStat"), Native->BlaziumGameServer_SetStat) &&
		BindExport(Dll, TEXT("BlaziumGameServer_RecordEvent"), Native->BlaziumGameServer_RecordEvent) &&
		BindExport(Dll, TEXT("BlaziumAPI_ServerProgressRead"), Native->BlaziumAPI_ServerProgressRead);
	if (!Bound)
	{
		Release();
		return false;
	}
	BindExport(Dll, TEXT("BlaziumAPI_RequestToken"), Native->BlaziumAPI_RequestToken);
	BindExport(Dll, TEXT("BlaziumAPI_ForgetTokens"), Native->BlaziumAPI_ForgetTokens);
	BindExport(Dll, TEXT("BlaziumAPI_StartLogin"), Native->BlaziumAPI_StartLogin);
	BindExport(Dll, TEXT("BlaziumAPI_LoginState"), Native->BlaziumAPI_LoginState);
	BindExport(Dll, TEXT("BlaziumAPI_CancelLogin"), Native->BlaziumAPI_CancelLogin);
	BindExport(Dll, TEXT("BlaziumAPI_Logout"), Native->BlaziumAPI_Logout);
	BindExport(Dll, TEXT("BlaziumAPI_ExportSession"), Native->BlaziumAPI_ExportSession);
	BindExport(Dll, TEXT("BlaziumAPI_RestoreSession"), Native->BlaziumAPI_RestoreSession);
	BindExport(Dll, TEXT("BlaziumGameServer_VerifyPlayer"), Native->BlaziumGameServer_VerifyPlayer);
	BindExport(Dll, TEXT("BlaziumAPI_TrackEvent"), Native->BlaziumAPI_TrackEvent);
	BindExport(Dll, TEXT("BlaziumAPI_LevelStart"), Native->BlaziumAPI_LevelStart);
	BindExport(Dll, TEXT("BlaziumAPI_LevelComplete"), Native->BlaziumAPI_LevelComplete);
	BindExport(Dll, TEXT("BlaziumAPI_LevelFail"), Native->BlaziumAPI_LevelFail);
	BindExport(Dll, TEXT("BlaziumAPI_CurrencyEarned"), Native->BlaziumAPI_CurrencyEarned);
	BindExport(Dll, TEXT("BlaziumAPI_CurrencySpent"), Native->BlaziumAPI_CurrencySpent);
	BindExport(Dll, TEXT("BlaziumAPI_ItemAcquired"), Native->BlaziumAPI_ItemAcquired);
	BindExport(Dll, TEXT("BlaziumAPI_ItemUsed"), Native->BlaziumAPI_ItemUsed);
	BindExport(Dll, TEXT("BlaziumAPI_Purchase"), Native->BlaziumAPI_Purchase);
	BindExport(Dll, TEXT("BlaziumAPI_AdEvent"), Native->BlaziumAPI_AdEvent);
	BindExport(Dll, TEXT("BlaziumAPI_ErrorEvent"), Native->BlaziumAPI_ErrorEvent);
	BindExport(Dll, TEXT("BlaziumAPI_Screen"), Native->BlaziumAPI_Screen);
	BindExport(Dll, TEXT("BlaziumAPI_SetGlobalFields"), Native->BlaziumAPI_SetGlobalFields);
	BindExport(Dll, TEXT("BlaziumAPI_SetPlayerGroup"), Native->BlaziumAPI_SetPlayerGroup);
	BindExport(Dll, TEXT("BlaziumAPI_StartSession"), Native->BlaziumAPI_StartSession);
	BindExport(Dll, TEXT("BlaziumAPI_EndSession"), Native->BlaziumAPI_EndSession);
	BindExport(Dll, TEXT("BlaziumAPI_SetConsent"), Native->BlaziumAPI_SetConsent);
	BindExport(Dll, TEXT("BlaziumAPI_SetConsentForText"), Native->BlaziumAPI_SetConsentForText);
	BindExport(Dll, TEXT("BlaziumAPI_SetScene"), Native->BlaziumAPI_SetScene);
	BindExport(Dll, TEXT("BlaziumAPI_SetUserDir"), Native->BlaziumAPI_SetUserDir);
	BindExport(Dll, TEXT("BlaziumAPI_FlushEvents"), Native->BlaziumAPI_FlushEvents);
	BindExport(Dll, TEXT("BlaziumAPI_ResetInstallId"), Native->BlaziumAPI_ResetInstallId);
	BindExport(Dll, TEXT("BlaziumAPI_DeleteMyData"), Native->BlaziumAPI_DeleteMyData);
	BindExport(Dll, TEXT("BlaziumAPI_FetchRemoteConfig"), Native->BlaziumAPI_FetchRemoteConfig);
	BindExport(Dll, TEXT("BlaziumAPI_RemoteConfig"), Native->BlaziumAPI_RemoteConfig);
	BindExport(Dll, TEXT("BlaziumAPI_SaveBugReport"), Native->BlaziumAPI_SaveBugReport);
	BindExport(Dll, TEXT("BlaziumAPI_SavedBugReports"), Native->BlaziumAPI_SavedBugReports);
	BindExport(Dll, TEXT("BlaziumAPI_ClearSavedBugReports"), Native->BlaziumAPI_ClearSavedBugReports);
	return true;
}

void FBlaziumApi::Release()
{
	UBlaziumNativeCrashes::EndNativeCrashSession();
	if (Mode == EMode::Client && Native != nullptr && Native->BlaziumAPI_Shutdown != nullptr)
	{
		Native->BlaziumAPI_Shutdown();
	}
	else if (Mode == EMode::Server && Native != nullptr && Native->BlaziumGameServer_Shutdown != nullptr)
	{
		Native->BlaziumGameServer_Shutdown();
	}
	Mode = EMode::None;
	if (Dll != nullptr)
	{
		FPlatformProcess::FreeDllHandle(Dll);
		Dll = nullptr;
	}
	delete Native;
	Native = nullptr;
}

EBlaziumInitResult FBlaziumApi::InitClient(FString& OutError)
{
#if BLAZIUM_WEB
	if (!FBlaziumWebBackend::Get().HasHost())
	{
		OutError = TEXT("NO_HOST");
		return EBlaziumInitResult::NoHost;
	}
	OutError.Reset();
	return EBlaziumInitResult::OK;
#else
	if (Mode == EMode::Server)
	{
		OutError = TEXT("Do not call client init and dedicated-server init in the same process.");
		return EBlaziumInitResult::FailedGeneric;
	}
	if (!EnsureLoaded())
	{
		OutError = FString::Printf(TEXT("blazium_api64.dll or libblazium_api.so is missing (%s)"), *LibraryPathChecked);
		return EBlaziumInitResult::FailedGeneric;
	}
	char Err[1024] = {};
	const int Result = Native->BlaziumAPI_InitFlat(Err);
	OutError = CopyUtf8(Err);
	if (Result == static_cast<int>(EBlaziumInitResult::OK))
	{
		Mode = EMode::Client;
		if (Native->BlaziumAPI_SetUserDir)
		{
			// The launcher takes the picture of a bug report only from here or from the temporary folder.
			const FUtf8Arg SavedDir(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()));
			Native->BlaziumAPI_SetUserDir(SavedDir.Get());
		}
	}
	if (Result < 0 || Result > static_cast<int>(EBlaziumInitResult::NotOwned))
	{
		return EBlaziumInitResult::FailedGeneric;
	}
	return static_cast<EBlaziumInitResult>(Result);
#endif
}

void FBlaziumApi::ShutdownClient()
{
	UBlaziumNativeCrashes::EndNativeCrashSession();
	if (Mode != EMode::Client || Native == nullptr)
	{
		return;
	}
	Native->bAutomaticSessionRequested = false;
	Native->BlaziumAPI_Shutdown();
	Mode = EMode::None;
}

void FBlaziumApi::RunClientCallbacks()
{
	if (Mode != EMode::Client || Native == nullptr)
	{
		return;
	}
	Native->BlaziumAPI_RunCallbacks();
}

EBlaziumInitResult FBlaziumApi::InitServer(int32 GamePort, const FString& Version, FString& OutError)
{
#if BLAZIUM_WEB
	(void)GamePort;
	(void)Version;
	OutError = WebCall(TEXT("ServerInit"));
	return EBlaziumInitResult::FailedGeneric;
#else
	if (Mode == EMode::Client)
	{
		OutError = TEXT("Do not call client init and dedicated-server init in the same process.");
		return EBlaziumInitResult::FailedGeneric;
	}
	if (GamePort < 0 || GamePort > 65535)
	{
		OutError = TEXT("game port is out of range");
		return EBlaziumInitResult::FailedGeneric;
	}
	if (!EnsureLoaded())
	{
		OutError = FString::Printf(TEXT("blazium_api64.dll or libblazium_api.so is missing (%s)"), *LibraryPathChecked);
		return EBlaziumInitResult::FailedGeneric;
	}
	const FUtf8Arg VersionUtf8(Version);
	char Err[1024] = {};
	const int Result = Native->BlaziumGameServer_InitFlat(static_cast<uint16>(GamePort), VersionUtf8.Get(), Err);
	OutError = CopyUtf8(Err);
	if (Result == static_cast<int>(EBlaziumInitResult::OK))
	{
		Mode = EMode::Server;
	}
	if (Result < 0 || Result > static_cast<int>(EBlaziumInitResult::NotOwned))
	{
		return EBlaziumInitResult::FailedGeneric;
	}
	return static_cast<EBlaziumInitResult>(Result);
#endif
}

void FBlaziumApi::ShutdownServer()
{
#if BLAZIUM_WEB
	WebCall(TEXT("ServerShutdown"));
	return;
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return;
	}
	Native->BlaziumGameServer_Shutdown();
	Mode = EMode::None;
#endif
}

void FBlaziumApi::RunServerCallbacks()
{
	if (Mode != EMode::Server || Native == nullptr)
	{
		return;
	}
	Native->BlaziumGameServer_RunCallbacks();
}

bool FBlaziumApi::ServerLogOn()
{
#if BLAZIUM_WEB
	WebCall(TEXT("ServerLogOn"));
	return false;
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return false;
	}
	return Native->BlaziumGameServer_LogOn() != 0;
#endif
}

void FBlaziumApi::ServerLogOff()
{
#if BLAZIUM_WEB
	WebCall(TEXT("ServerLogOff"));
	return;
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return;
	}
	Native->BlaziumGameServer_LogOff();
#endif
}

bool FBlaziumApi::IsServerLoggedOn()
{
#if BLAZIUM_WEB
	WebCall(TEXT("IsServerLoggedOn"));
	return false;
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return false;
	}
	return Native->BlaziumGameServer_BLoggedOn() != 0;
#endif
}

FString FBlaziumApi::GetServerId()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("GetServerId"));
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumGameServer_GetServerId());
#endif
}

bool FBlaziumApi::IsClientSession() const
{
	return Mode == EMode::Client;
}

bool FBlaziumApi::IsServerSession() const
{
	return Mode == EMode::Server;
}

bool FBlaziumApi::IsLoggedOn()
{
#if BLAZIUM_WEB
	return FBlaziumSessionRules::JsonField(WebCall(TEXT("LoginState")), TEXT("signed_in")) == TEXT("true");
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return false;
	}
	return Native->BlaziumAPI_IBlaziumUser_BLoggedOn() != 0;
#endif
}

FString FBlaziumApi::GetUserUid()
{
#if BLAZIUM_WEB
	return FBlaziumSessionRules::JsonField(WebCall(TEXT("LoginState")), TEXT("user_id"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_IBlaziumUser_GetUserUid());
#endif
}

FString FBlaziumApi::GetDisplayName()
{
#if BLAZIUM_WEB
	return FBlaziumSessionRules::JsonField(WebCall(TEXT("LoginState")), TEXT("display_name"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_IBlaziumUser_GetDisplayName());
#endif
}

FString FBlaziumApi::GetAvatarUrl()
{
#if BLAZIUM_WEB
	return FBlaziumSessionRules::JsonField(WebCall(TEXT("LoginState")), TEXT("avatar_url"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_IBlaziumUser_GetAvatarUrl());
#endif
}

FString FBlaziumApi::GetUsername()
{
#if BLAZIUM_WEB
	return FBlaziumSessionRules::JsonField(WebCall(TEXT("LoginState")), TEXT("username"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_IBlaziumUser_GetUsername());
#endif
}

FString FBlaziumApi::GetGameUid()
{
#if BLAZIUM_WEB
	return FBlaziumSessionRules::JsonField(WebCall(TEXT("LoginState")), TEXT("game_uid"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_IBlaziumUser_GetGameUid());
#endif
}

FString FBlaziumApi::SignInWithSteamTicket(const FString& Ticket)
{
#if BLAZIUM_WEB
	(void)Ticket;
	return WebCall(TEXT("SignInWithSteamTicket"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg TicketUtf8(Ticket);
	return CopyUtf8(Native->BlaziumAPI_SignInWithSteamTicket(TicketUtf8.Get()));
#endif
}

FString FBlaziumApi::GetSteamId()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("GetSteamId"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_GetSteamId());
#endif
}

FString FBlaziumApi::GetSteamExpires()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("GetSteamExpires"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_GetSteamExpires());
#endif
}

FString FBlaziumApi::ReportBug(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId, const FString& ScreenshotPath)
{
	FString Missing;
#if BLAZIUM_WEB
	const FString Picture = BlaziumScreenshot::Check(ScreenshotPath, 2 * 1024 * 1024, true, Missing);
	const FString Reply = WebCall(TEXT("ReportBug"), FString::Printf(TEXT("{\"message\":\"%s\",\"client_version\":\"%s\",\"os\":\"%s\",\"arch\":\"%s\",\"log\":\"%s\",\"build_id\":\"%s\"%s}"),
		*FBlaziumWebBackend::EscapeJson(Message), *FBlaziumWebBackend::EscapeJson(ClientVersion), *FBlaziumWebBackend::EscapeJson(OsName), *FBlaziumWebBackend::EscapeJson(Arch), *FBlaziumWebBackend::EscapeJson(BlaziumLogText::CleanNames(LogText)), *FBlaziumWebBackend::EscapeJson(BuildId),
		Picture.IsEmpty() ? TEXT("") : *(TEXT(",\"screenshot\":\"") + Picture + TEXT("\""))));
	return BlaziumScreenshot::Note(Reply, Missing);
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg MessageUtf8(Message);
	const FUtf8Arg VersionUtf8(ClientVersion);
	const FUtf8Arg OsUtf8(OsName);
	const FUtf8Arg ArchUtf8(Arch);
	const FUtf8Arg LogUtf8(BlaziumLogText::CleanNames(LogText));
	const FUtf8Arg BuildUtf8(BuildId);
	const FUtf8Arg ShotUtf8(BlaziumScreenshot::Check(ScreenshotPath, 32 * 1024 * 1024, false, Missing));
	return BlaziumScreenshot::Note(CopyUtf8(Native->BlaziumAPI_ReportInGameBug(MessageUtf8.Get(), VersionUtf8.Get(), OsUtf8.Get(), ArchUtf8.Get(), LogUtf8.Get(), BuildUtf8.Get(), ShotUtf8.Get())), Missing);
#endif
}

FString FBlaziumApi::BugNotices()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("BugNotices"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_BugNotices());
#endif
}

FString FBlaziumApi::AckBugNotices(const FString& UidsJson)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("AckBugNotices"), UidsJson.IsEmpty() ? FString(TEXT("{}")) : UidsJson);
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg UidsUtf8(UidsJson);
	return CopyUtf8(Native->BlaziumAPI_AckBugNotices(UidsUtf8.Get()));
#endif
}

FString FBlaziumApi::Ownership(const FString& Edition, const FString& ListingUid)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("Ownership"), FString::Printf(TEXT("{\"edition\":\"%s\",\"listing\":\"%s\"}"), *FBlaziumWebBackend::EscapeJson(Edition), *FBlaziumWebBackend::EscapeJson(ListingUid)));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg EditionUtf8(Edition);
	const FUtf8Arg ListingUtf8(ListingUid);
	return CopyUtf8(Native->BlaziumAPI_Ownership(EditionUtf8.Get(), ListingUtf8.Get()));
#endif
}

FString FBlaziumApi::UnlockAchievement(const FString& Slug)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("UnlockAchievement"), WebField(TEXT("slug"), Slug));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg SlugUtf8(Slug);
	return CopyUtf8(Native->BlaziumAPI_UnlockAchievement(SlugUtf8.Get()));
#endif
}

FString FBlaziumApi::SetStat(const FString& Slug, int64 Value)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("SetStat"), FString::Printf(TEXT("{\"slug\":\"%s\",\"value\":%lld}"), *FBlaziumWebBackend::EscapeJson(Slug), Value));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg SlugUtf8(Slug);
	return CopyUtf8(Native->BlaziumAPI_SetStat(SlugUtf8.Get(), Value));
#endif
}

#if !BLAZIUM_WEB
namespace
{
// The answer of test mode, or of the sender on a platform without the library. Empty when the library takes the event.
FString RecordWithoutLibrary(const FString& Name, const FString& FieldsJson)
{
	const FString Tested = FBlaziumTestMode::Record(Name, FieldsJson);
	if (!Tested.IsEmpty() || !FBlaziumEventSender::bWithoutLibrary)
	{
		return Tested;
	}
	return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->Record(Name, FieldsJson) : FBlaziumEventSender::NotConfigured();
}
}
#endif

FString FBlaziumApi::ConfigureAnalytics(const FString& GameUid, const FString& BuildId, bool bRequireConsent)
{
	return FBlaziumEventSender::Configure(GameUid, BuildId, bRequireConsent);
}

FString FBlaziumApi::RecordEvent(const FString& Name, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().RecordEvent(Name, FieldsJson);
#else
	const FString Answer = RecordWithoutLibrary(Name, FieldsJson);
	if (!Answer.IsEmpty())
	{
		return Answer;
	}
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	if (!FieldsJson.TrimStartAndEnd().IsEmpty())
	{
		if (Native->BlaziumAPI_TrackEvent == nullptr)
		{
			return FBlaziumWebBackend::FieldsUnsupported();
		}
		const FUtf8Arg NameUtf8(Name);
		const FUtf8Arg FieldsUtf8(FieldsJson);
		return CopyUtf8(Native->BlaziumAPI_TrackEvent(NameUtf8.Get(), FieldsUtf8.Get()));
	}
	const FUtf8Arg NameUtf8(Name);
	return CopyUtf8(Native->BlaziumAPI_RecordEvent(NameUtf8.Get()));
#endif
}

FString FBlaziumApi::RecordStandardEvents(const FString& BuildId, const FString& DeviceUid)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().RecordStandardEvents(BuildId);
#else
	const FString Tested = FBlaziumTestMode::Record(TEXT("session_start"), FString(), BuildId);
	if (Tested.IsEmpty() && FBlaziumEventSender::bWithoutLibrary)
	{
		return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->StartSession() : FBlaziumEventSender::NotConfigured();
	}
	if (!Tested.IsEmpty())
	{
		return Tested;
	}
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg BuildUtf8(BuildId);
	const FUtf8Arg DeviceUtf8(DeviceUid);
	return CopyUtf8(Native->BlaziumAPI_RecordStandardEvents(BuildUtf8.Get(), DeviceUtf8.Get()));
#endif
}

FString FBlaziumApi::Progress()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("Progress"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_Progress());
#endif
}

FString FBlaziumApi::SetPresence(const FString& Status)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("SetPresence"), WebField(TEXT("status"), Status));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg StatusUtf8(Status);
	return CopyUtf8(Native->BlaziumAPI_SetPresence(StatusUtf8.Get()));
#endif
}

FString FBlaziumApi::PatchNotices()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("PatchNotices"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_PatchNotices());
#endif
}

FString FBlaziumApi::AckPatchNotices(const FString& UidsJson)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("AckPatchNotices"), UidsJson.IsEmpty() ? FString(TEXT("{}")) : UidsJson);
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg UidsUtf8(UidsJson);
	return CopyUtf8(Native->BlaziumAPI_AckPatchNotices(UidsUtf8.Get()));
#endif
}

FString FBlaziumApi::TransferItem(const FString& ItemIdsJson, int64 ItemdefId, int64 Count, const FString& Direction, const FString& RequestId)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("TransferItem"), FString::Printf(TEXT("{\"item_ids\":%s,\"itemdef_id\":%lld,\"count\":%lld,\"direction\":\"%s\",\"request_id\":\"%s\"}"),
		ItemIdsJson.IsEmpty() ? TEXT("[]") : *ItemIdsJson, ItemdefId, Count, *FBlaziumWebBackend::EscapeJson(Direction), *FBlaziumWebBackend::EscapeJson(RequestId)));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg IdsUtf8(ItemIdsJson);
	const FUtf8Arg DirectionUtf8(Direction);
	const FUtf8Arg RequestUtf8(RequestId);
	return CopyUtf8(Native->BlaziumAPI_TransferItem(IdsUtf8.Get(), ItemdefId, Count, DirectionUtf8.Get(), RequestUtf8.Get()));
#endif
}

FString FBlaziumApi::SocketItem(const FString& ParentId, const FString& ChildId, int64 Index, const FString& RequestId)
{
#if BLAZIUM_WEB
	(void)ParentId;
	(void)ChildId;
	(void)Index;
	(void)RequestId;
	return WebCall(TEXT("SocketItem"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg ParentUtf8(ParentId);
	const FUtf8Arg ChildUtf8(ChildId);
	const FUtf8Arg RequestUtf8(RequestId);
	return CopyUtf8(Native->BlaziumAPI_SocketItem(ParentUtf8.Get(), ChildUtf8.Get(), Index, RequestUtf8.Get()));
#endif
}

FString FBlaziumApi::UnsocketItem(const FString& ChildId, const FString& RequestId)
{
#if BLAZIUM_WEB
	(void)ChildId;
	(void)RequestId;
	return WebCall(TEXT("UnsocketItem"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg ChildUtf8(ChildId);
	const FUtf8Arg RequestUtf8(RequestId);
	return CopyUtf8(Native->BlaziumAPI_UnsocketItem(ChildUtf8.Get(), RequestUtf8.Get()));
#endif
}

FString FBlaziumApi::SetItemStats(const FString& ItemId, const FString& StatsJson, const FString& RequestId)
{
#if BLAZIUM_WEB
	(void)ItemId;
	(void)StatsJson;
	(void)RequestId;
	return WebCall(TEXT("SetItemStats"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg ItemUtf8(ItemId);
	const FUtf8Arg StatsUtf8(StatsJson);
	const FUtf8Arg RequestUtf8(RequestId);
	return CopyUtf8(Native->BlaziumAPI_SetItemStats(ItemUtf8.Get(), StatsUtf8.Get(), RequestUtf8.Get()));
#endif
}

FString FBlaziumApi::UseItem(const FString& ItemId, const FString& RequestId)
{
#if BLAZIUM_WEB
	(void)ItemId;
	(void)RequestId;
	return WebCall(TEXT("UseItem"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg ItemUtf8(ItemId);
	const FUtf8Arg RequestUtf8(RequestId);
	return CopyUtf8(Native->BlaziumAPI_UseItem(ItemUtf8.Get(), RequestUtf8.Get()));
#endif
}

FString FBlaziumApi::ServerUnlockAchievement(const FString& ServerKey, const FString& UserUid, const FString& Slug)
{
#if BLAZIUM_WEB
	(void)ServerKey;
	(void)UserUid;
	(void)Slug;
	return WebCall(TEXT("ServerUnlockAchievement"));
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg KeyUtf8(ServerKey);
	const FUtf8Arg UserUtf8(UserUid);
	const FUtf8Arg SlugUtf8(Slug);
	return CopyUtf8(Native->BlaziumGameServer_UnlockAchievement(KeyUtf8.Get(), UserUtf8.Get(), SlugUtf8.Get()));
#endif
}

FString FBlaziumApi::ServerSetStat(const FString& ServerKey, const FString& UserUid, const FString& Slug, int64 Value)
{
#if BLAZIUM_WEB
	(void)ServerKey;
	(void)UserUid;
	(void)Slug;
	(void)Value;
	return WebCall(TEXT("ServerSetStat"));
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg KeyUtf8(ServerKey);
	const FUtf8Arg UserUtf8(UserUid);
	const FUtf8Arg SlugUtf8(Slug);
	return CopyUtf8(Native->BlaziumGameServer_SetStat(KeyUtf8.Get(), UserUtf8.Get(), SlugUtf8.Get(), Value));
#endif
}

FString FBlaziumApi::ServerRecordEvent(const FString& ServerKey, const FString& UserUid, const FString& Name)
{
#if BLAZIUM_WEB
	(void)ServerKey;
	(void)UserUid;
	(void)Name;
	return WebCall(TEXT("ServerRecordEvent"));
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg KeyUtf8(ServerKey);
	const FUtf8Arg UserUtf8(UserUid);
	const FUtf8Arg NameUtf8(Name);
	return CopyUtf8(Native->BlaziumGameServer_RecordEvent(KeyUtf8.Get(), UserUtf8.Get(), NameUtf8.Get()));
#endif
}

FString FBlaziumApi::ServerProgressRead(const FString& ServerKey, const FString& UserUid)
{
#if BLAZIUM_WEB
	(void)ServerKey;
	(void)UserUid;
	return WebCall(TEXT("ServerProgressRead"));
#else
	if (Mode != EMode::Server || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg KeyUtf8(ServerKey);
	const FUtf8Arg UserUtf8(UserUid);
	return CopyUtf8(Native->BlaziumAPI_ServerProgressRead(KeyUtf8.Get(), UserUtf8.Get()));
#endif
}

FString FBlaziumApi::CreateLobby(const FString& LobbyType)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("CreateLobby"), WebField(TEXT("lobby_type"), LobbyType));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg TypeUtf8(LobbyType);
	return CopyUtf8(Native->BlaziumAPI_CreateLobby(TypeUtf8.Get()));
#endif
}

FString FBlaziumApi::JoinLobby(const FString& LobbyId)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("JoinLobby"), WebField(TEXT("lobby_id"), LobbyId));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg IdUtf8(LobbyId);
	return CopyUtf8(Native->BlaziumAPI_JoinLobby(IdUtf8.Get()));
#endif
}

FString FBlaziumApi::LobbyStatus(const FString& LobbyId)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("LobbyStatus"), WebField(TEXT("lobby_id"), LobbyId));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg IdUtf8(LobbyId);
	return CopyUtf8(Native->BlaziumAPI_LobbyStatus(IdUtf8.Get()));
#endif
}

FString FBlaziumApi::FetchIce(const FString& SessionId)
{
#if BLAZIUM_WEB
	return WebCall(TEXT("FetchIce"), WebField(TEXT("session_id"), SessionId));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	const FUtf8Arg SessionUtf8(SessionId);
	return CopyUtf8(Native->BlaziumAPI_FetchIce(SessionUtf8.Get()));
#endif
}

FString FBlaziumApi::LobbySeat()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("LobbySeat"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_LobbySeat());
#endif
}

FString FBlaziumApi::LeaveLobby()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("LeaveLobby"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString();
	}
	return CopyUtf8(Native->BlaziumAPI_LeaveLobby());
#endif
}

FString FBlaziumApi::RequestToken(const FString& Audience)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().RequestToken(Audience);
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		return FString(TEXT("{\"ok\":false,\"code\":\"no_host\",\"error\":\"Blazium is not initialized\"}"));
	}
	if (Native->BlaziumAPI_RequestToken == nullptr)
	{
		return FString(TEXT("{\"ok\":false,\"code\":\"sdk_too_old\",\"error\":\"the Blazium library is older than SDK 2.1.0\"}"));
	}
	const FUtf8Arg AudienceUtf8(Audience);
	return CopyUtf8(Native->BlaziumAPI_RequestToken(AudienceUtf8.Get()));
#endif
}

void FBlaziumApi::ForgetTokens()
{
#if BLAZIUM_WEB
	FBlaziumWebBackend::Get().ForgetTokens();
#endif
	if (Mode == EMode::Client && Native != nullptr && Native->BlaziumAPI_ForgetTokens != nullptr)
	{
		Native->BlaziumAPI_ForgetTokens();
	}
}

namespace
{
FString NoStandalone(bool bInitialized)
{
	return bInitialized
		? FString(TEXT("{\"ok\":false,\"code\":\"sdk_too_old\",\"error\":\"the Blazium library is older than SDK 2.2.0\"}"))
		: FString(TEXT("{\"ok\":false,\"code\":\"no_host\",\"error\":\"Blazium is not initialized\"}"));
}
}

// Launcher-less sign-in through the native library (SDK 2.2.0). A game with no native library uses
// UBlaziumPlayerSession instead, which needs only the HTTP module.
FString FBlaziumApi::StartLogin()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("StartLogin"), TEXT("{\"reason\":\"\"}"));
#else
	if (Mode == EMode::Client && Native != nullptr && Native->BlaziumAPI_StartLogin != nullptr)
	{
		return CopyUtf8(Native->BlaziumAPI_StartLogin());
	}
	if (Mode == EMode::Client && Native != nullptr)
	{
		return NoStandalone(true);
	}
	if (UBlaziumPlayerSession* Session = UBlaziumPlayerSession::Active())
	{
		Session->StartSignIn();
		return FString::Printf(TEXT("{\"ok\":true,\"state\":\"starting\",\"login_url\":\"%s\",\"user_code\":\"%s\"}"), *FBlaziumWebBackend::EscapeJson(Session->GetLoginUrl()), *FBlaziumWebBackend::EscapeJson(Session->GetUserCode()));
	}
	return NoStandalone(false);
#endif
}

FString FBlaziumApi::LoginState()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("LoginState"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		if (UBlaziumPlayerSession* Session = UBlaziumPlayerSession::Active())
		{
			return FString::Printf(TEXT("{\"ok\":true,\"state\":\"%d\",\"login_url\":\"%s\",\"user_code\":\"%s\",\"signed_in\":%s}"),
				static_cast<int32>(Session->GetState()), *FBlaziumWebBackend::EscapeJson(Session->GetLoginUrl()), *FBlaziumWebBackend::EscapeJson(Session->GetUserCode()), Session->IsSignedIn() ? TEXT("true") : TEXT("false"));
		}
		return NoStandalone(false);
	}
	if (Native->BlaziumAPI_LoginState == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_LoginState());
#endif
}

FString FBlaziumApi::CancelLogin()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("CancelLogin"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		if (UBlaziumPlayerSession* Session = UBlaziumPlayerSession::Active())
		{
			Session->CancelSignIn();
			return TEXT("{\"ok\":true,\"state\":\"cancelled\"}");
		}
		return NoStandalone(false);
	}
	if (Native->BlaziumAPI_CancelLogin == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_CancelLogin());
#endif
}

FString FBlaziumApi::Logout()
{
	BlaziumNative::ForgetPlayer();
#if BLAZIUM_WEB
	return WebCall(TEXT("Logout"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		if (UBlaziumPlayerSession* Session = UBlaziumPlayerSession::Active())
		{
			Session->SignOut();
			return TEXT("{\"ok\":true}");
		}
		return NoStandalone(false);
	}
	if (Native->BlaziumAPI_Logout == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_Logout());
#endif
}

FString FBlaziumApi::ExportSession()
{
#if BLAZIUM_WEB
	return WebCall(TEXT("ExportSession"));
#else
	if (Mode != EMode::Client || Native == nullptr)
	{
		if (UBlaziumPlayerSession* Session = UBlaziumPlayerSession::Active())
		{
			return Session->ExportSession();
		}
		return NoStandalone(false);
	}
	if (Native->BlaziumAPI_ExportSession == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_ExportSession());
#endif
}

FString FBlaziumApi::RestoreSession(const FString& Session)
{
	// Stop an active player. Before startup the previous marker is still
	// subject to the fresh app, build, player and eligibility checks in Begin.
	UBlaziumNativeCrashes::EndNativeCrashSession();
#if BLAZIUM_WEB
	(void)Session;
	return WebCall(TEXT("RestoreSession"));
#else
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_RestoreSession == nullptr) { return NoStandalone(true); }
	const FUtf8Arg SessionUtf8(Session);
	return CopyUtf8(Native->BlaziumAPI_RestoreSession(SessionUtf8.Get()));
#endif
}

FString FBlaziumApi::VerifyPlayer(const FString& ServerKey, const FString& PlayerToken)
{
#if BLAZIUM_WEB
	(void)ServerKey;
	(void)PlayerToken;
	return WebCall(TEXT("VerifyPlayer"));
#else
	if (Mode != EMode::Server || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumGameServer_VerifyPlayer == nullptr) { return NoStandalone(true); }
	const FUtf8Arg KeyUtf8(ServerKey);
	const FUtf8Arg TokenUtf8(PlayerToken);
	return CopyUtf8(Native->BlaziumGameServer_VerifyPlayer(KeyUtf8.Get(), TokenUtf8.Get()));
#endif
}

void FBlaziumApi::SetDiscordApplicationId(const FString& ApplicationId)
{
	FBlaziumWebBackend::Get().SetApplicationId(ApplicationId);
}

FString FBlaziumApi::SendAction(const FString& PayloadJson)
{
	return FBlaziumWebBackend::Get().Dispatch(TEXT("SendAction"), PayloadJson.IsEmpty() ? FString(TEXT("{}")) : PayloadJson);
}

FString FBlaziumApi::StartGame()
{
	return FBlaziumWebBackend::Get().Dispatch(TEXT("StartGame"), TEXT("{}"));
}

FString FBlaziumApi::SetReady(bool bReady)
{
	return FBlaziumWebBackend::Get().Dispatch(TEXT("SetReady"), bReady ? TEXT("{\"ready\":true}") : TEXT("{\"ready\":false}"));
}

FString FBlaziumApi::Kick(const FString& PeerId)
{
	return FBlaziumWebBackend::Get().Dispatch(TEXT("Kick"), FString(TEXT("{\"peer_id\":\"")) + FBlaziumWebBackend::EscapeJson(PeerId) + TEXT("\"}"));
}

FString FBlaziumApi::SendChat(const FString& Text)
{
	return FBlaziumWebBackend::Get().Dispatch(TEXT("SendChat"), FString(TEXT("{\"message\":\"")) + FBlaziumWebBackend::EscapeJson(Text) + TEXT("\"}"));
}

FString FBlaziumApi::GetLobbyData()
{
	return FBlaziumWebBackend::Get().Dispatch(TEXT("GetLobbyData"), TEXT("{}"));
}

namespace
{
FString MergeAnalyticsFields(const FString& RequiredPairs, const FString& FieldsJson)
{
	const FString Trimmed = FieldsJson.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return FString(TEXT("{")) + RequiredPairs + TEXT("}");
	}
	if (Trimmed.StartsWith(TEXT("{")) && Trimmed.EndsWith(TEXT("}")))
	{
		const FString Inner = Trimmed.Mid(1, Trimmed.Len() - 2).TrimStartAndEnd();
		if (Inner.IsEmpty())
		{
			return FString(TEXT("{")) + RequiredPairs + TEXT("}");
		}
		return FString(TEXT("{")) + RequiredPairs + TEXT(",") + Inner + TEXT("}");
	}
	return Trimmed;
}
}

FString FBlaziumApi::TrackEvent(const FString& Name, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(Name, FieldsJson);
#else
	const FString Answer = RecordWithoutLibrary(Name, FieldsJson);
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_TrackEvent == nullptr) { return NoStandalone(true); }
	const FUtf8Arg NameUtf8(Name);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_TrackEvent(NameUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::LevelStart(const FString& Level, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("level_start"), MergeAnalyticsFields(FString::Printf(TEXT("\"level\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Level)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("level_start"), MergeAnalyticsFields(FString::Printf(TEXT("\"level\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Level)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_LevelStart == nullptr) { return NoStandalone(true); }
	const FUtf8Arg LevelUtf8(Level);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_LevelStart(LevelUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::LevelComplete(const FString& Level, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("level_complete"), MergeAnalyticsFields(FString::Printf(TEXT("\"level\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Level)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("level_complete"), MergeAnalyticsFields(FString::Printf(TEXT("\"level\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Level)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_LevelComplete == nullptr) { return NoStandalone(true); }
	const FUtf8Arg LevelUtf8(Level);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_LevelComplete(LevelUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::LevelFail(const FString& Level, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("level_fail"), MergeAnalyticsFields(FString::Printf(TEXT("\"level\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Level)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("level_fail"), MergeAnalyticsFields(FString::Printf(TEXT("\"level\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Level)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_LevelFail == nullptr) { return NoStandalone(true); }
	const FUtf8Arg LevelUtf8(Level);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_LevelFail(LevelUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::CurrencyEarned(const FString& Currency, double Amount, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("currency_earned"), MergeAnalyticsFields(FString::Printf(TEXT("\"currency\":\"%s\",\"amount\":%.15g"), *FBlaziumWebBackend::EscapeJson(Currency), Amount), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("currency_earned"), MergeAnalyticsFields(FString::Printf(TEXT("\"currency\":\"%s\",\"amount\":%.15g"), *FBlaziumWebBackend::EscapeJson(Currency), Amount), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_CurrencyEarned == nullptr) { return NoStandalone(true); }
	const FUtf8Arg CurrencyUtf8(Currency);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_CurrencyEarned(CurrencyUtf8.Get(), Amount, FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::CurrencySpent(const FString& Currency, double Amount, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("currency_spent"), MergeAnalyticsFields(FString::Printf(TEXT("\"currency\":\"%s\",\"amount\":%.15g"), *FBlaziumWebBackend::EscapeJson(Currency), Amount), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("currency_spent"), MergeAnalyticsFields(FString::Printf(TEXT("\"currency\":\"%s\",\"amount\":%.15g"), *FBlaziumWebBackend::EscapeJson(Currency), Amount), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_CurrencySpent == nullptr) { return NoStandalone(true); }
	const FUtf8Arg CurrencyUtf8(Currency);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_CurrencySpent(CurrencyUtf8.Get(), Amount, FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::ItemAcquired(const FString& ItemId, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("item_acquired"), MergeAnalyticsFields(FString::Printf(TEXT("\"item_id\":\"%s\""), *FBlaziumWebBackend::EscapeJson(ItemId)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("item_acquired"), MergeAnalyticsFields(FString::Printf(TEXT("\"item_id\":\"%s\""), *FBlaziumWebBackend::EscapeJson(ItemId)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_ItemAcquired == nullptr) { return NoStandalone(true); }
	const FUtf8Arg ItemUtf8(ItemId);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_ItemAcquired(ItemUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::ItemUsed(const FString& ItemId, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("item_used"), MergeAnalyticsFields(FString::Printf(TEXT("\"item_id\":\"%s\""), *FBlaziumWebBackend::EscapeJson(ItemId)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("item_used"), MergeAnalyticsFields(FString::Printf(TEXT("\"item_id\":\"%s\""), *FBlaziumWebBackend::EscapeJson(ItemId)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_ItemUsed == nullptr) { return NoStandalone(true); }
	const FUtf8Arg ItemUtf8(ItemId);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_ItemUsed(ItemUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::Purchase(const FString& Currency, int64 AmountCents, const FString& ItemId, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("purchase"), MergeAnalyticsFields(FString::Printf(TEXT("\"currency\":\"%s\",\"amount\":%lld,\"item_id\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Currency), AmountCents, *FBlaziumWebBackend::EscapeJson(ItemId)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("purchase"), MergeAnalyticsFields(FString::Printf(TEXT("\"currency\":\"%s\",\"amount\":%lld,\"item_id\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Currency), AmountCents, *FBlaziumWebBackend::EscapeJson(ItemId)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_Purchase == nullptr) { return NoStandalone(true); }
	const FUtf8Arg CurrencyUtf8(Currency);
	const FUtf8Arg ItemUtf8(ItemId);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_Purchase(CurrencyUtf8.Get(), AmountCents, ItemUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::AdEvent(const FString& Action, const FString& AdType, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("ad_event"), MergeAnalyticsFields(FString::Printf(TEXT("\"action\":\"%s\",\"ad_type\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Action), *FBlaziumWebBackend::EscapeJson(AdType)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("ad_event"), MergeAnalyticsFields(FString::Printf(TEXT("\"action\":\"%s\",\"ad_type\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Action), *FBlaziumWebBackend::EscapeJson(AdType)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_AdEvent == nullptr) { return NoStandalone(true); }
	const FUtf8Arg ActionUtf8(Action);
	const FUtf8Arg TypeUtf8(AdType);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_AdEvent(ActionUtf8.Get(), TypeUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::ErrorEvent(const FString& Severity, const FString& Message, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("error_event"), MergeAnalyticsFields(FString::Printf(TEXT("\"severity\":\"%s\",\"message\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Severity), *FBlaziumWebBackend::EscapeJson(Message)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("error_event"), MergeAnalyticsFields(FString::Printf(TEXT("\"severity\":\"%s\",\"message\":\"%s\""), *FBlaziumWebBackend::EscapeJson(Severity), *FBlaziumWebBackend::EscapeJson(Message)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_ErrorEvent == nullptr) { return NoStandalone(true); }
	const FUtf8Arg SevUtf8(Severity);
	const FUtf8Arg MsgUtf8(Message);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_ErrorEvent(SevUtf8.Get(), MsgUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::Screen(const FString& ScreenName, const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().TrackEvent(TEXT("ui_action"), MergeAnalyticsFields(FString::Printf(TEXT("\"name\":\"screen_view\",\"screen\":\"%s\""), *FBlaziumWebBackend::EscapeJson(ScreenName)), FieldsJson));
#else
	const FString Answer = RecordWithoutLibrary(TEXT("ui_action"), MergeAnalyticsFields(FString::Printf(TEXT("\"name\":\"screen_view\",\"screen\":\"%s\""), *FBlaziumWebBackend::EscapeJson(ScreenName)), FieldsJson));
	if (!Answer.IsEmpty()) { return Answer; }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_Screen == nullptr) { return NoStandalone(true); }
	const FUtf8Arg ScreenUtf8(ScreenName);
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_Screen(ScreenUtf8.Get(), FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::SetGlobalFields(const FString& FieldsJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().SetGlobalFields(FieldsJson);
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->SetGlobalFields(FieldsJson) : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_SetGlobalFields == nullptr) { return NoStandalone(true); }
	const FUtf8Arg FieldsUtf8(FieldsJson);
	return CopyUtf8(Native->BlaziumAPI_SetGlobalFields(FieldsUtf8.Get()));
#endif
}

FString FBlaziumApi::SetPlayerGroup(const FString& Group, const FString& Value)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("SetPlayerGroup"), FString::Printf(TEXT("{\"group\":\"%s\"}"), *FBlaziumWebBackend::EscapeJson(Value)));
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->SetPlayerGroup(Group, Value) : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_SetPlayerGroup == nullptr) { return NoStandalone(true); }
	const FUtf8Arg GroupUtf8(Group);
	const FUtf8Arg ValueUtf8(Value);
	return CopyUtf8(Native->BlaziumAPI_SetPlayerGroup(GroupUtf8.Get(), ValueUtf8.Get()));
#endif
}

bool FBlaziumApi::StartAutomaticSession()
{
	const bool bAccepted = StartSession().StartsWith(TEXT("{\"ok\":true"));
#if !BLAZIUM_WEB
	if (Native != nullptr && Mode == EMode::Client && !FBlaziumEventSender::bWithoutLibrary)
	{
		// The SDK accepts a request before consent without starting a session.
		Native->bAutomaticSessionRequested = bAccepted && !bTestSession;
	}
#endif
	return bAccepted;
}

void FBlaziumApi::EndAutomaticSession()
{
#if !BLAZIUM_WEB
	// An explicit End Session already closed the native run. A second end at
	// teardown would extend its recorded duration to the time of shutdown.
	if (!FBlaziumEventSender::bWithoutLibrary && Native && !Native->bAutomaticSessionRequested)
	{
		return;
	}
#endif
	EndSession();
}

FString FBlaziumApi::StartSession()
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("StartSession"), TEXT("{}"));
#else
	const FString Tested = FBlaziumTestMode::Record(TEXT("session_start"), FString());
	bTestSession = !Tested.IsEmpty();
	if (bTestSession) { return Tested; }
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->StartSession() : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_StartSession == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_StartSession());
#endif
}

FString FBlaziumApi::EndSession()
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("EndSession"), TEXT("{}"));
#else
	// The library does not know a session that test mode started.
	if (bTestSession) { return TEXT("{\"ok\":true,\"data\":{\"test\":true}}"); }
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->EndSession() : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	Native->bAutomaticSessionRequested = false;
	if (Native->BlaziumAPI_EndSession == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_EndSession());
#endif
}

FString FBlaziumApi::SetConsent(const FString& ChoicesJson)
{
	BlaziumNative::ApplyConsent(ChoicesJson);
	const FString Answer = Choose(ChoicesJson);
	FBlaziumMetricSender::Get().Consent(ChoicesJson, Answer);
	return Answer;
}

FString FBlaziumApi::Choose(const FString& ChoicesJson)
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().SetConsent(ChoicesJson);
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->SetConsent(ChoicesJson) : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_SetConsent == nullptr) { return NoStandalone(true); }
	const FUtf8Arg ChoicesUtf8(ChoicesJson);
	return CopyUtf8(Native->BlaziumAPI_SetConsent(ChoicesUtf8.Get()));
#endif
}

bool FBlaziumApi::HasPlaySessionApi()
{
	if (Native == nullptr || Mode != EMode::Client)
	{
		return false;
	}
	if (Native->BlaziumAPI_SetConsentForText && Native->BlaziumAPI_SetScene)
	{
		return true;
	}
	if (!Native->bWarnedAboutSessions)
	{
		Native->bWarnedAboutSessions = true;
		UE_LOG(LogTemp, Warning, TEXT("Blazium play sessions require Games SDK 2.4.11 or later. Play sessions are disabled."));
	}
	return false;
}

FString FBlaziumApi::ChoosePlaySessions(bool bAllow)
{
	if (Mode != EMode::Client || Native == nullptr)
	{
		return NoStandalone(false);
	}
	if (!HasPlaySessionApi())
	{
		// A refusal must still turn off usage on a library without versioned consent.
		return bAllow ? BlaziumEvents::Fail(TEXT("sdk_too_old"), TEXT("Play sessions require Games SDK 2.4.11.")) : SetConsent(TEXT("{\"usage\":false}"));
	}
	const FString Result = CopyUtf8(Native->BlaziumAPI_SetConsentForText(bAllow ? "{\"usage\":true}" : "{\"usage\":false}", FBlaziumEventSender::PlaySessionText));
	if (bAllow && Native->bAutomaticSessionRequested && Result.StartsWith(TEXT("{\"ok\":true")) && Native->BlaziumAPI_StartSession)
	{
		// The SDK returns already_active if it renewed a running session itself.
		Native->BlaziumAPI_StartSession();
	}
	return Result;
}

void FBlaziumApi::SetPlaySessionScene(const FString& Scene)
{
#if BLAZIUM_WEB
	FBlaziumWebSessions::SetPlayScene(Scene);
#else
	if (FBlaziumEventSender::bWithoutLibrary)
	{
		if (FBlaziumEventSender::Current.IsValid())
		{
			FBlaziumEventSender::Current->SetScene(Scene);
		}
		return;
	}
	if (HasPlaySessionApi())
	{
		const FUtf8Arg Name(Scene);
		Native->BlaziumAPI_SetScene(Name.Get());
	}
#endif
}

FString FBlaziumApi::FlushEvents()
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("FlushEvents"), TEXT("{}"));
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->Flush() : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_FlushEvents == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_FlushEvents());
#endif
}

FString FBlaziumApi::ResetInstallId()
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("ResetInstallId"), TEXT("{}"));
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->ResetInstallId() : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_ResetInstallId == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_ResetInstallId());
#endif
}

FString FBlaziumApi::DeleteMyData()
{
	BlaziumNative::ForgetPlayer();
	FBlaziumMetricSender::Get().Forget();
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("DeleteMyData"), TEXT("{}"));
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->DeleteMyData() : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_DeleteMyData == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_DeleteMyData());
#endif
}

FString FBlaziumApi::FetchRemoteConfig()
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("FetchRemoteConfig"), TEXT("{}"));
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->FetchConfig() : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_FetchRemoteConfig == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_FetchRemoteConfig());
#endif
}

FString FBlaziumApi::RemoteConfig()
{
#if BLAZIUM_WEB
	return FBlaziumWebBackend::Get().Send(TEXT("RemoteConfig"), TEXT("{}"));
#else
	if (FBlaziumEventSender::bWithoutLibrary) { return FBlaziumEventSender::Current.IsValid() ? FBlaziumEventSender::Current->ConfigState() : FBlaziumEventSender::NotConfigured(); }
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_RemoteConfig == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_RemoteConfig());
#endif
}

FString FBlaziumApi::SaveBugReport(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId, const FString& ScreenshotPath)
{
#if BLAZIUM_WEB
	return NoStandalone(false);
#else
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_SaveBugReport == nullptr) { return NoStandalone(true); }
	FString Missing;
	const FUtf8Arg MessageUtf8(Message);
	const FUtf8Arg VersionUtf8(ClientVersion);
	const FUtf8Arg OsUtf8(OsName);
	const FUtf8Arg ArchUtf8(Arch);
	const FUtf8Arg LogUtf8(BlaziumLogText::CleanNames(LogText));
	const FUtf8Arg BuildUtf8(BuildId);
	const FUtf8Arg ShotUtf8(BlaziumScreenshot::Check(ScreenshotPath, 2 * 1024 * 1024, false, Missing));
	return BlaziumScreenshot::Note(CopyUtf8(Native->BlaziumAPI_SaveBugReport(MessageUtf8.Get(), VersionUtf8.Get(), OsUtf8.Get(), ArchUtf8.Get(), LogUtf8.Get(), BuildUtf8.Get(), ShotUtf8.Get())), Missing);
#endif
}

FString FBlaziumApi::SavedBugReports()
{
#if BLAZIUM_WEB
	return NoStandalone(false);
#else
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_SavedBugReports == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_SavedBugReports());
#endif
}

FString FBlaziumApi::ClearSavedBugReports()
{
#if BLAZIUM_WEB
	return NoStandalone(false);
#else
	if (Mode != EMode::Client || Native == nullptr) { return NoStandalone(false); }
	if (Native->BlaziumAPI_ClearSavedBugReports == nullptr) { return NoStandalone(true); }
	return CopyUtf8(Native->BlaziumAPI_ClearSavedBugReports());
#endif
}

#if WITH_DEV_AUTOMATION_TESTS && !BLAZIUM_WEB
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumNativePlaySessionTest, "Blazium.NativePlaySession",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlaziumNativePlaySessionTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	FBlaziumApi Api;
	FBlaziumApi::FNative Library;
	Api.Native = &Library;
	TestTrue(TEXT("No choice before initialization"), Api.ChoosePlaySessions(true).Contains(TEXT("no_host")));
	Api.Mode = FBlaziumApi::EMode::Client;
	AddExpectedError(TEXT("Blazium play sessions require Games SDK"), EAutomationExpectedErrorFlags::Contains, 1);
	TestTrue(TEXT("An older library cannot grant sessions"), Api.ChoosePlaySessions(true).Contains(TEXT("sdk_too_old")));
	Api.SetPlaySessionScene(TEXT("Canyon"));
	Library.BlaziumAPI_SetConsentForText = [](const char* Choices, int32 Version) -> const char* {
		if (Version != 2) { return "unexpected"; }
		if (FCStringAnsi::Strcmp(Choices, "{\"usage\":true}") == 0) { return "approved"; }
		if (FCStringAnsi::Strcmp(Choices, "{\"usage\":false}") == 0) { return "declined"; }
		return "unexpected";
	};
	TestTrue(TEXT("Both exports are required"), Api.ChoosePlaySessions(true).Contains(TEXT("sdk_too_old")));
	static FString LastScene;
	LastScene.Reset();
	Library.BlaziumAPI_SetScene = [](const char* Scene) -> const char* {
		LastScene = UTF8_TO_TCHAR(Scene);
		return "{}";
	};
	TestEqual(TEXT("Usage approved with text 2"), Api.ChoosePlaySessions(true), FString(TEXT("approved")));
	TestEqual(TEXT("Usage refused with text 2"), Api.ChoosePlaySessions(false), FString(TEXT("declined")));
	Api.SetPlaySessionScene(TEXT("Canyon"));
	TestEqual(TEXT("Level reaches the library"), LastScene, FString(TEXT("Canyon")));
	TGuardValue<bool> UseNative(FBlaziumEventSender::bWithoutLibrary, false);
	static int32 StartCalls;
	StartCalls = 0;
	Library.BlaziumAPI_StartSession = []() -> const char* {
		++StartCalls;
		return "{\"ok\":true}";
	};
	Library.BlaziumAPI_SetConsentForText = [](const char*, int32) -> const char* { return "{\"ok\":true}"; };
	Api.ChoosePlaySessions(true);
	TestEqual(TEXT("Manual mode waits for Start Session"), StartCalls, 0);
	Library.bAutomaticSessionRequested = true;
	Library.BlaziumAPI_SetConsentForText = [](const char*, int32) -> const char* { return "{\"ok\":false}"; };
	Api.ChoosePlaySessions(true);
	TestEqual(TEXT("A failed consent call cannot start a session"), StartCalls, 0);
	Library.BlaziumAPI_SetConsentForText = [](const char*, int32) -> const char* { return "{\"ok\":true}"; };
	Api.ChoosePlaySessions(false);
	TestEqual(TEXT("Declining never starts a session"), StartCalls, 0);
	Api.ChoosePlaySessions(true);
	TestEqual(TEXT("An answer after the first tick starts the automatic session"), StartCalls, 1);
	static int32 EndCalls;
	EndCalls = 0;
	Library.BlaziumAPI_EndSession = []() -> const char* {
		++EndCalls;
		return "{\"ok\":true}";
	};
	Api.EndSession();
	Api.EndAutomaticSession();
	TestEqual(TEXT("Teardown does not repeat an explicit end"), EndCalls, 1);
	Library.bAutomaticSessionRequested = true;
	Api.EndAutomaticSession();
	TestEqual(TEXT("Teardown ends an automatic run"), EndCalls, 2);
	Api.ChoosePlaySessions(true);
	TestEqual(TEXT("Explicitly ended sessions stay ended"), StartCalls, 1);
	Api.SetPlaySessionScene(FString());
	TestTrue(TEXT("Can clear the level"), LastScene.IsEmpty());
	return true;
}
#endif
