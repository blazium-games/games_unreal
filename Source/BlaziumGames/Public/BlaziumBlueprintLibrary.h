#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BlaziumTypes.h"
#include "BlaziumBlueprintLibrary.generated.h"

UCLASS()
class BLAZIUMGAMES_API UBlaziumBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static EBlaziumInitResult Init(FString& OutError);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static void Shutdown();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static bool IsLoggedOn();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString GetUserUid();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString GetDisplayName();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString GetAvatarUrl();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString GetUsername();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString GetGameUid();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString SignInWithSteamTicket(const FString& Ticket);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString GetSteamId();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString GetSteamExpires();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString ReportBug(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId, const FString& ScreenshotPath);
	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString SaveBugReport(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId, const FString& ScreenshotPath);
	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString SavedBugReports();
	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString ClearSavedBugReports();
	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString BugNotices();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString AckBugNotices(const FString& UidsJson);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString Ownership(const FString& Edition, const FString& ListingUid);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString UnlockAchievement(const FString& Slug);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString SetStat(const FString& Slug, int64 Value);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString RecordEvent(const FString& Name, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString RecordStandardEvents(const FString& BuildId, const FString& DeviceUid);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString TrackEvent(const FString& Name, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString LevelStart(const FString& Level, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString LevelComplete(const FString& Level, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString LevelFail(const FString& Level, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString CurrencyEarned(const FString& Currency, double Amount, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString CurrencySpent(const FString& Currency, double Amount, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString ItemAcquired(const FString& ItemId, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString ItemUsed(const FString& ItemId, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString Purchase(const FString& Currency, int64 AmountCents, const FString& ItemId, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString AdEvent(const FString& Action, const FString& AdType, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString ErrorEvent(const FString& Severity, const FString& Message, const FString& FieldsJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString Screen(const FString& ScreenName, const FString& FieldsJson = TEXT(""));

	// For Android, iOS and macOS. Not needed when the game uid and the build id are in the project settings.
	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString ConfigureAnalytics(const FString& GameUid, const FString& BuildId, bool bRequireConsent = true);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString SetGlobalFields(const FString& FieldsJson);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString SetPlayerGroup(const FString& Group, const FString& Value);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString StartSession();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString EndSession();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString SetConsent(const FString& ChoicesJson);

	// Show this text beside an unchecked usage choice on desktop and mobile.
	UFUNCTION(BlueprintPure, Category = "Blazium|Analytics")
	static FString GetPlaySessionConsentText();

	// Only call from that prompt. Pass the text the player saw and the choice they made.
	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString SetPlaySessionConsent(const FString& DisplayedText, bool bAllow);

	// Use a level label without player input. This call never grants consent.
	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static void SetPlaySessionScene(const FString& Scene);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString FlushEvents();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString ResetInstallId();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Analytics")
	static FString DeleteMyData();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Remote Config")
	static FString FetchRemoteConfig();

	UFUNCTION(BlueprintPure, Category = "Blazium|Remote Config")
	static FString GetRemoteConfigString(const FString& Name, const FString& Fallback);

	UFUNCTION(BlueprintPure, Category = "Blazium|Remote Config")
	static double GetRemoteConfigNumber(const FString& Name, double Fallback);

	UFUNCTION(BlueprintPure, Category = "Blazium|Remote Config")
	static bool GetRemoteConfigBool(const FString& Name, bool bFallback);

	UFUNCTION(BlueprintPure, Category = "Blazium|Remote Config")
	static FString GetRemoteConfigJson(const FString& Name, const FString& Fallback);

	// See FBlaziumMetrics. Off until the game calls this, and only with the player's yes to "performance".
	UFUNCTION(BlueprintCallable, Category = "Blazium|Metrics")
	static FString EnableMetrics(const FString& GameUid, const FString& BuildId);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Metrics")
	static void DisableMetrics();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Metrics")
	static bool CountMetric(const FString& Name, double Value = 1, const FString& Unit = TEXT("count"), const FString& AttributesJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Metrics")
	static bool GaugeMetric(const FString& Name, double Value, const FString& Unit = TEXT("count"), const FString& AttributesJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Metrics")
	static bool DistributionMetric(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Blazium|Metrics")
	static bool SetMetricAttributes(const FString& AttributesJson);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Metrics")
	static void FlushMetrics();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString Progress();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString SetPresence(const FString& Status);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString PatchNotices();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString AckPatchNotices(const FString& UidsJson);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString TransferItem(const FString& ItemIdsJson, int64 ItemdefId, int64 Count, const FString& Direction, const FString& RequestId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString SocketItem(const FString& ParentId, const FString& ChildId, int64 Index, const FString& RequestId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString UnsocketItem(const FString& ChildId, const FString& RequestId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString SetItemStats(const FString& ItemId, const FString& StatsJson, const FString& RequestId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString UseItem(const FString& ItemId, const FString& RequestId);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static FString ServerUnlockAchievement(const FString& ServerKey, const FString& UserUid, const FString& Slug);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static FString ServerSetStat(const FString& ServerKey, const FString& UserUid, const FString& Slug, int64 Value);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static FString ServerRecordEvent(const FString& ServerKey, const FString& UserUid, const FString& Name);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static FString ServerProgressRead(const FString& ServerKey, const FString& UserUid);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString CreateLobby(const FString& LobbyType);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString JoinLobby(const FString& LobbyId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString LobbyStatus(const FString& LobbyId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString FetchIce(const FString& SessionId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString LobbySeat();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString LeaveLobby();

	// Live sockets: send action, start game, ready, kick, chat, get lobby data.
	UFUNCTION(BlueprintCallable, Category = "Blazium|Lobby")
	static FString SendAction(const FString& PayloadJson);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Lobby")
	static FString StartGame();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Lobby")
	static FString SetReady(bool bReady);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Lobby")
	static FString Kick(const FString& PeerId);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Lobby")
	static FString SendChat(const FString& Text);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Lobby")
	static FString GetLobbyData();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static void SetDiscordApplicationId(const FString& ApplicationId);

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static void ForgetTokens();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString StartLogin();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString LoginState();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString CancelLogin();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString Logout();

	UFUNCTION(BlueprintCallable, Category = "Blazium")
	static FString RestoreSession(const FString& Session);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static EBlaziumInitResult ServerInit(int32 GamePort, const FString& Version, FString& OutError);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static void ServerShutdown();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static bool ServerLogOn();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static void ServerLogOff();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static bool IsServerLoggedOn();

	UFUNCTION(BlueprintCallable, Category = "Blazium|Server")
	static FString GetServerId();
};
