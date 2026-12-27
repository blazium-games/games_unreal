#pragma once

#include "CoreMinimal.h"
#include "BlaziumTypes.h"

class BLAZIUMGAMES_API FBlaziumApi
{
public:
	static FBlaziumApi& Get();

	EBlaziumInitResult InitClient(FString& OutError);
	void ShutdownClient();
	void RunClientCallbacks();

	EBlaziumInitResult InitServer(int32 GamePort, const FString& Version, FString& OutError);
	void ShutdownServer();
	void RunServerCallbacks();
	bool ServerLogOn();
	void ServerLogOff();
	bool IsServerLoggedOn();
	FString GetServerId();

	bool IsClientSession() const;
	bool IsServerSession() const;

	bool IsLoggedOn();
	FString GetUserUid();
	FString GetDisplayName();
	FString GetAvatarUrl();
	FString GetUsername();
	FString GetGameUid();
	FString SignInWithSteamTicket(const FString& Ticket);
	FString GetSteamId();
	FString GetSteamExpires();
	FString ReportBug(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId = FString(), const FString& ScreenshotPath = FString());
	// Keeps a report that ReportBug could not send (code "service_unavailable"), and RunClientCallbacks sends it later.
	// Only for a game that signs players in without the launcher.
	FString SaveBugReport(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId = FString(), const FString& ScreenshotPath = FString());
	FString SavedBugReports();
	FString ClearSavedBugReports();
	FString BugNotices();
	FString AckBugNotices(const FString& UidsJson);
	FString Ownership(const FString& Edition, const FString& ListingUid);
	FString UnlockAchievement(const FString& Slug);
	FString SetStat(const FString& Slug, int64 Value);
	// FieldsJson is a JSON object, such as {"score":1200}, of at most 4 KiB.
	FString RecordEvent(const FString& Name, const FString& FieldsJson = FString());
	// Records standard launch/lifecycle events. In the browser it is anonymous and DeviceUid is not sent.
	FString RecordStandardEvents(const FString& BuildId, const FString& DeviceUid);
	FString TrackEvent(const FString& Name, const FString& FieldsJson = FString());
	FString LevelStart(const FString& Level, const FString& FieldsJson = FString());
	FString LevelComplete(const FString& Level, const FString& FieldsJson = FString());
	FString LevelFail(const FString& Level, const FString& FieldsJson = FString());
	FString CurrencyEarned(const FString& Currency, double Amount, const FString& FieldsJson = FString());
	FString CurrencySpent(const FString& Currency, double Amount, const FString& FieldsJson = FString());
	FString ItemAcquired(const FString& ItemId, const FString& FieldsJson = FString());
	FString ItemUsed(const FString& ItemId, const FString& FieldsJson = FString());
	FString Purchase(const FString& Currency, int64 AmountCents, const FString& ItemId, const FString& FieldsJson = FString());
	FString AdEvent(const FString& Action, const FString& AdType, const FString& FieldsJson = FString());
	FString ErrorEvent(const FString& Severity, const FString& Message, const FString& FieldsJson = FString());
	FString Screen(const FString& ScreenName, const FString& FieldsJson = FString());
	// For Android, iOS and macOS, which have no Blazium library: call it before the other analytics calls, or fill
	// in the project settings. With bRequireConsent nothing is stored or sent before SetConsent.
	FString ConfigureAnalytics(const FString& GameUid, const FString& BuildId, bool bRequireConsent = true);
	FString SetGlobalFields(const FString& FieldsJson);
	// The browser page knows one group per player, so there only Value is used.
	FString SetPlayerGroup(const FString& Group, const FString& Value);
	FString StartSession();
	FString EndSession();
	FString SetConsent(const FString& ChoicesJson);
	FString FlushEvents();
	FString ResetInstallId();
	FString DeleteMyData();
	// The raw answers. FBlaziumRemoteConfig reads single values from them.
	FString FetchRemoteConfig();
	FString RemoteConfig();
	FString Progress();
	FString SetPresence(const FString& Status);
	FString PatchNotices();
	FString AckPatchNotices(const FString& UidsJson);
	FString TransferItem(const FString& ItemIdsJson, int64 ItemdefId, int64 Count, const FString& Direction, const FString& RequestId);
	FString SocketItem(const FString& ParentId, const FString& ChildId, int64 Index, const FString& RequestId);
	FString UnsocketItem(const FString& ChildId, const FString& RequestId);
	FString SetItemStats(const FString& ItemId, const FString& StatsJson, const FString& RequestId);
	FString UseItem(const FString& ItemId, const FString& RequestId);
	FString ServerUnlockAchievement(const FString& ServerKey, const FString& UserUid, const FString& Slug);
	FString ServerSetStat(const FString& ServerKey, const FString& UserUid, const FString& Slug, int64 Value);
	FString ServerRecordEvent(const FString& ServerKey, const FString& UserUid, const FString& Name);
	FString ServerProgressRead(const FString& ServerKey, const FString& UserUid);

	FString CreateLobby(const FString& LobbyType);
	FString JoinLobby(const FString& LobbyId);
	FString LobbyStatus(const FString& LobbyId);
	FString FetchIce(const FString& SessionId);
	FString LobbySeat();
	FString LeaveLobby();

	// Live lobby sockets (send action, start game, ready, kick, chat, get lobby data) are not
	// available on an in-page build. Each returns NOT_SUPPORTED there.
	FString SendAction(const FString& PayloadJson);
	FString StartGame();
	FString SetReady(bool bReady);
	FString Kick(const FString& PeerId);
	FString SendChat(const FString& Text);
	FString GetLobbyData();

	// Discord activity id. When set, an in-page build posts tokens through that activity's proxy.
	void SetDiscordApplicationId(const FString& ApplicationId);

	// Asks the host for a short-lived token for this game. Audience is "sapi" or "lobby". Returns the JSON reply
	// ({"ok":true,"token":...} or {"ok":false,"code":...}). Needs SDK 2.1.0 or newer; an older library returns sdk_too_old.
	// The token is a secret: never log it or save it.
	FString RequestToken(const FString& Audience);
	// Drops cached tokens, so the next RequestToken asks again (after a 401).
	void ForgetTokens();

	// Launcher-less sign-in through the native library (SDK 2.2.0 or newer). Each returns JSON:
	// {"ok":true,...} or {"ok":false,"code":...}. StartLogin returns at once; poll LoginState.
	// The session is a secret: never log it. Keep it only in the platform's protected storage.
	FString StartLogin();
	FString LoginState();
	FString CancelLogin();
	FString Logout();
	FString ExportSession();
	FString RestoreSession(const FString& Session);
	// A dedicated server proves who a player is with the key of the server and the player's "server" token.
	FString VerifyPlayer(const FString& ServerKey, const FString& PlayerToken);

	void Release();

private:
	friend class UBlaziumBlueprintLibrary;
	friend class UBlaziumSubsystem;
	friend class FBlaziumNativePlaySessionTest;
	FString ChoosePlaySessions(bool bAllow);
	void SetPlaySessionScene(const FString& Scene);
	bool StartAutomaticSession();
	void EndAutomaticSession();
	bool HasPlaySessionApi();

	FBlaziumApi() = default;
	~FBlaziumApi() = default;

	FString Choose(const FString& ChoicesJson);
	bool EnsureLoaded();
	struct FNative;
	FNative* Native = nullptr;
	void* Dll = nullptr;
	FString LibraryPathChecked;

	enum class EMode : uint8
	{
		None,
		Client,
		Server,
	};
	EMode Mode = EMode::None;
	bool bTestSession = false;
};
