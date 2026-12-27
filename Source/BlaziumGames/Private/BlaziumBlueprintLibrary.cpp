#include "BlaziumBlueprintLibrary.h"

#include "BlaziumApi.h"
#include "BlaziumEventSender.h"
#include "BlaziumMetrics.h"
#include "BlaziumRemoteConfig.h"
#include "BlaziumWebBackend.h"
#include "BlaziumWebSessions.h"

EBlaziumInitResult UBlaziumBlueprintLibrary::Init(FString& OutError)
{
	return FBlaziumApi::Get().InitClient(OutError);
}

void UBlaziumBlueprintLibrary::Shutdown()
{
	FBlaziumApi::Get().ShutdownClient();
}

bool UBlaziumBlueprintLibrary::IsLoggedOn()
{
	return FBlaziumApi::Get().IsLoggedOn();
}

FString UBlaziumBlueprintLibrary::GetUserUid()
{
	return FBlaziumApi::Get().GetUserUid();
}

FString UBlaziumBlueprintLibrary::GetDisplayName()
{
	return FBlaziumApi::Get().GetDisplayName();
}

FString UBlaziumBlueprintLibrary::GetAvatarUrl()
{
	return FBlaziumApi::Get().GetAvatarUrl();
}

FString UBlaziumBlueprintLibrary::GetUsername()
{
	return FBlaziumApi::Get().GetUsername();
}

FString UBlaziumBlueprintLibrary::GetGameUid()
{
	return FBlaziumApi::Get().GetGameUid();
}

FString UBlaziumBlueprintLibrary::SignInWithSteamTicket(const FString& Ticket)
{
	return FBlaziumApi::Get().SignInWithSteamTicket(Ticket);
}

FString UBlaziumBlueprintLibrary::GetSteamId()
{
	return FBlaziumApi::Get().GetSteamId();
}

FString UBlaziumBlueprintLibrary::GetSteamExpires()
{
	return FBlaziumApi::Get().GetSteamExpires();
}

FString UBlaziumBlueprintLibrary::ReportBug(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId, const FString& ScreenshotPath)
{
	return FBlaziumApi::Get().ReportBug(Message, ClientVersion, OsName, Arch, LogText, BuildId, ScreenshotPath);
}

FString UBlaziumBlueprintLibrary::SaveBugReport(const FString& Message, const FString& ClientVersion, const FString& OsName, const FString& Arch, const FString& LogText, const FString& BuildId, const FString& ScreenshotPath)
{
	return FBlaziumApi::Get().SaveBugReport(Message, ClientVersion, OsName, Arch, LogText, BuildId, ScreenshotPath);
}

FString UBlaziumBlueprintLibrary::SavedBugReports()
{
	return FBlaziumApi::Get().SavedBugReports();
}

FString UBlaziumBlueprintLibrary::ClearSavedBugReports()
{
	return FBlaziumApi::Get().ClearSavedBugReports();
}

FString UBlaziumBlueprintLibrary::BugNotices()
{
	return FBlaziumApi::Get().BugNotices();
}

FString UBlaziumBlueprintLibrary::AckBugNotices(const FString& UidsJson)
{
	return FBlaziumApi::Get().AckBugNotices(UidsJson);
}

FString UBlaziumBlueprintLibrary::Ownership(const FString& Edition, const FString& ListingUid)
{
	return FBlaziumApi::Get().Ownership(Edition, ListingUid);
}

FString UBlaziumBlueprintLibrary::UnlockAchievement(const FString& Slug)
{
	return FBlaziumApi::Get().UnlockAchievement(Slug);
}

FString UBlaziumBlueprintLibrary::SetStat(const FString& Slug, int64 Value)
{
	return FBlaziumApi::Get().SetStat(Slug, Value);
}

FString UBlaziumBlueprintLibrary::RecordEvent(const FString& Name, const FString& FieldsJson)
{
	return FBlaziumApi::Get().RecordEvent(Name, FieldsJson);
}

FString UBlaziumBlueprintLibrary::RecordStandardEvents(const FString& BuildId, const FString& DeviceUid)
{
	return FBlaziumApi::Get().RecordStandardEvents(BuildId, DeviceUid);
}

FString UBlaziumBlueprintLibrary::Progress()
{
	return FBlaziumApi::Get().Progress();
}

FString UBlaziumBlueprintLibrary::SetPresence(const FString& Status)
{
	return FBlaziumApi::Get().SetPresence(Status);
}

FString UBlaziumBlueprintLibrary::PatchNotices()
{
	return FBlaziumApi::Get().PatchNotices();
}

FString UBlaziumBlueprintLibrary::AckPatchNotices(const FString& UidsJson)
{
	return FBlaziumApi::Get().AckPatchNotices(UidsJson);
}

FString UBlaziumBlueprintLibrary::TransferItem(const FString& ItemIdsJson, int64 ItemdefId, int64 Count, const FString& Direction, const FString& RequestId)
{
	return FBlaziumApi::Get().TransferItem(ItemIdsJson, ItemdefId, Count, Direction, RequestId);
}

FString UBlaziumBlueprintLibrary::SocketItem(const FString& ParentId, const FString& ChildId, int64 Index, const FString& RequestId)
{
	return FBlaziumApi::Get().SocketItem(ParentId, ChildId, Index, RequestId);
}

FString UBlaziumBlueprintLibrary::UnsocketItem(const FString& ChildId, const FString& RequestId)
{
	return FBlaziumApi::Get().UnsocketItem(ChildId, RequestId);
}

FString UBlaziumBlueprintLibrary::SetItemStats(const FString& ItemId, const FString& StatsJson, const FString& RequestId)
{
	return FBlaziumApi::Get().SetItemStats(ItemId, StatsJson, RequestId);
}

FString UBlaziumBlueprintLibrary::UseItem(const FString& ItemId, const FString& RequestId)
{
	return FBlaziumApi::Get().UseItem(ItemId, RequestId);
}

FString UBlaziumBlueprintLibrary::ServerUnlockAchievement(const FString& ServerKey, const FString& UserUid, const FString& Slug)
{
#if !UE_SERVER
	return FString();
#else
	return FBlaziumApi::Get().ServerUnlockAchievement(ServerKey, UserUid, Slug);
#endif
}

FString UBlaziumBlueprintLibrary::ServerSetStat(const FString& ServerKey, const FString& UserUid, const FString& Slug, int64 Value)
{
#if !UE_SERVER
	return FString();
#else
	return FBlaziumApi::Get().ServerSetStat(ServerKey, UserUid, Slug, Value);
#endif
}

FString UBlaziumBlueprintLibrary::ServerRecordEvent(const FString& ServerKey, const FString& UserUid, const FString& Name)
{
#if !UE_SERVER
	return FString();
#else
	return FBlaziumApi::Get().ServerRecordEvent(ServerKey, UserUid, Name);
#endif
}

FString UBlaziumBlueprintLibrary::ServerProgressRead(const FString& ServerKey, const FString& UserUid)
{
#if !UE_SERVER
	return FString();
#else
	return FBlaziumApi::Get().ServerProgressRead(ServerKey, UserUid);
#endif
}

FString UBlaziumBlueprintLibrary::CreateLobby(const FString& LobbyType)
{
	return FBlaziumApi::Get().CreateLobby(LobbyType);
}

FString UBlaziumBlueprintLibrary::JoinLobby(const FString& LobbyId)
{
	return FBlaziumApi::Get().JoinLobby(LobbyId);
}

FString UBlaziumBlueprintLibrary::LobbyStatus(const FString& LobbyId)
{
	return FBlaziumApi::Get().LobbyStatus(LobbyId);
}

FString UBlaziumBlueprintLibrary::FetchIce(const FString& SessionId)
{
	return FBlaziumApi::Get().FetchIce(SessionId);
}

FString UBlaziumBlueprintLibrary::LobbySeat()
{
	return FBlaziumApi::Get().LobbySeat();
}

FString UBlaziumBlueprintLibrary::LeaveLobby()
{
	return FBlaziumApi::Get().LeaveLobby();
}

FString UBlaziumBlueprintLibrary::SendAction(const FString& PayloadJson)
{
	return FBlaziumApi::Get().SendAction(PayloadJson);
}

FString UBlaziumBlueprintLibrary::StartGame()
{
	return FBlaziumApi::Get().StartGame();
}

FString UBlaziumBlueprintLibrary::SetReady(bool bReady)
{
	return FBlaziumApi::Get().SetReady(bReady);
}

FString UBlaziumBlueprintLibrary::Kick(const FString& PeerId)
{
	return FBlaziumApi::Get().Kick(PeerId);
}

FString UBlaziumBlueprintLibrary::SendChat(const FString& Text)
{
	return FBlaziumApi::Get().SendChat(Text);
}

FString UBlaziumBlueprintLibrary::GetLobbyData()
{
	return FBlaziumApi::Get().GetLobbyData();
}

void UBlaziumBlueprintLibrary::SetDiscordApplicationId(const FString& ApplicationId)
{
	FBlaziumApi::Get().SetDiscordApplicationId(ApplicationId);
}

void UBlaziumBlueprintLibrary::ForgetTokens()
{
	FBlaziumApi::Get().ForgetTokens();
}

FString UBlaziumBlueprintLibrary::StartLogin()
{
	return FBlaziumApi::Get().StartLogin();
}

FString UBlaziumBlueprintLibrary::LoginState()
{
	return FBlaziumApi::Get().LoginState();
}

FString UBlaziumBlueprintLibrary::CancelLogin()
{
	return FBlaziumApi::Get().CancelLogin();
}

FString UBlaziumBlueprintLibrary::Logout()
{
	return FBlaziumApi::Get().Logout();
}

FString UBlaziumBlueprintLibrary::RestoreSession(const FString& Session)
{
	return FBlaziumApi::Get().RestoreSession(Session);
}

EBlaziumInitResult UBlaziumBlueprintLibrary::ServerInit(int32 GamePort, const FString& Version, FString& OutError)
{
	return FBlaziumApi::Get().InitServer(GamePort, Version, OutError);
}

void UBlaziumBlueprintLibrary::ServerShutdown()
{
	FBlaziumApi::Get().ShutdownServer();
}

bool UBlaziumBlueprintLibrary::ServerLogOn()
{
	return FBlaziumApi::Get().ServerLogOn();
}

void UBlaziumBlueprintLibrary::ServerLogOff()
{
	FBlaziumApi::Get().ServerLogOff();
}

bool UBlaziumBlueprintLibrary::IsServerLoggedOn()
{
	return FBlaziumApi::Get().IsServerLoggedOn();
}

FString UBlaziumBlueprintLibrary::GetServerId()
{
	return FBlaziumApi::Get().GetServerId();
}

FString UBlaziumBlueprintLibrary::TrackEvent(const FString& Name, const FString& FieldsJson)
{
	return FBlaziumApi::Get().TrackEvent(Name, FieldsJson);
}

FString UBlaziumBlueprintLibrary::LevelStart(const FString& Level, const FString& FieldsJson)
{
	return FBlaziumApi::Get().LevelStart(Level, FieldsJson);
}

FString UBlaziumBlueprintLibrary::LevelComplete(const FString& Level, const FString& FieldsJson)
{
	return FBlaziumApi::Get().LevelComplete(Level, FieldsJson);
}

FString UBlaziumBlueprintLibrary::LevelFail(const FString& Level, const FString& FieldsJson)
{
	return FBlaziumApi::Get().LevelFail(Level, FieldsJson);
}

FString UBlaziumBlueprintLibrary::CurrencyEarned(const FString& Currency, double Amount, const FString& FieldsJson)
{
	return FBlaziumApi::Get().CurrencyEarned(Currency, Amount, FieldsJson);
}

FString UBlaziumBlueprintLibrary::CurrencySpent(const FString& Currency, double Amount, const FString& FieldsJson)
{
	return FBlaziumApi::Get().CurrencySpent(Currency, Amount, FieldsJson);
}

FString UBlaziumBlueprintLibrary::ItemAcquired(const FString& ItemId, const FString& FieldsJson)
{
	return FBlaziumApi::Get().ItemAcquired(ItemId, FieldsJson);
}

FString UBlaziumBlueprintLibrary::ItemUsed(const FString& ItemId, const FString& FieldsJson)
{
	return FBlaziumApi::Get().ItemUsed(ItemId, FieldsJson);
}

FString UBlaziumBlueprintLibrary::Purchase(const FString& Currency, int64 AmountCents, const FString& ItemId, const FString& FieldsJson)
{
	return FBlaziumApi::Get().Purchase(Currency, AmountCents, ItemId, FieldsJson);
}

FString UBlaziumBlueprintLibrary::AdEvent(const FString& Action, const FString& AdType, const FString& FieldsJson)
{
	return FBlaziumApi::Get().AdEvent(Action, AdType, FieldsJson);
}

FString UBlaziumBlueprintLibrary::ErrorEvent(const FString& Severity, const FString& Message, const FString& FieldsJson)
{
	return FBlaziumApi::Get().ErrorEvent(Severity, Message, FieldsJson);
}

FString UBlaziumBlueprintLibrary::Screen(const FString& ScreenName, const FString& FieldsJson)
{
	return FBlaziumApi::Get().Screen(ScreenName, FieldsJson);
}

FString UBlaziumBlueprintLibrary::ConfigureAnalytics(const FString& GameUid, const FString& BuildId, bool bRequireConsent)
{
	return FBlaziumApi::Get().ConfigureAnalytics(GameUid, BuildId, bRequireConsent);
}

FString UBlaziumBlueprintLibrary::SetGlobalFields(const FString& FieldsJson)
{
	return FBlaziumApi::Get().SetGlobalFields(FieldsJson);
}

FString UBlaziumBlueprintLibrary::SetPlayerGroup(const FString& Group, const FString& Value)
{
	return FBlaziumApi::Get().SetPlayerGroup(Group, Value);
}

FString UBlaziumBlueprintLibrary::StartSession()
{
	return FBlaziumApi::Get().StartSession();
}

FString UBlaziumBlueprintLibrary::EndSession()
{
	return FBlaziumApi::Get().EndSession();
}

FString UBlaziumBlueprintLibrary::SetConsent(const FString& ChoicesJson)
{
	return FBlaziumApi::Get().SetConsent(ChoicesJson);
}

FString UBlaziumBlueprintLibrary::GetPlaySessionConsentText()
{
	return TEXT("Send play sessions, launch health, and gameplay events with a random ID for this installation. Crash reports you send get the same ID, so a crash can be matched to its play session. If you are signed in, the game can also count your launch for its store page.");
}

FString UBlaziumBlueprintLibrary::SetPlaySessionConsent(const FString& DisplayedText, bool bAllow)
{
	if (bAllow && !DisplayedText.Equals(GetPlaySessionConsentText(), ESearchCase::CaseSensitive))
	{
		return BlaziumEvents::Bad(TEXT("Show the current play session consent text first."));
	}
#if BLAZIUM_WEB
	return FBlaziumWebSessions::SetUsageFromWindowV2(bAllow, FString());
#else
	const TSharedPtr<FBlaziumEventSender> Sender = FBlaziumEventSender::Current;
	if (FBlaziumEventSender::bWithoutLibrary)
	{
		return Sender.IsValid() ? Sender->SetPlaySessionConsent(bAllow) : FBlaziumEventSender::NotConfigured();
	}
	return FBlaziumApi::Get().ChoosePlaySessions(bAllow);
#endif
}

void UBlaziumBlueprintLibrary::SetPlaySessionScene(const FString& Scene)
{
	FBlaziumApi::Get().SetPlaySessionScene(Scene);
}

FString UBlaziumBlueprintLibrary::FlushEvents()
{
	return FBlaziumApi::Get().FlushEvents();
}

FString UBlaziumBlueprintLibrary::ResetInstallId()
{
	return FBlaziumApi::Get().ResetInstallId();
}

FString UBlaziumBlueprintLibrary::DeleteMyData()
{
	return FBlaziumApi::Get().DeleteMyData();
}

FString UBlaziumBlueprintLibrary::FetchRemoteConfig()
{
	return FBlaziumRemoteConfig::Fetch();
}

FString UBlaziumBlueprintLibrary::GetRemoteConfigString(const FString& Name, const FString& Fallback)
{
	return FBlaziumRemoteConfig::GetString(Name, Fallback);
}

double UBlaziumBlueprintLibrary::GetRemoteConfigNumber(const FString& Name, double Fallback)
{
	return FBlaziumRemoteConfig::GetNumber(Name, Fallback);
}

bool UBlaziumBlueprintLibrary::GetRemoteConfigBool(const FString& Name, bool bFallback)
{
	return FBlaziumRemoteConfig::GetBool(Name, bFallback);
}

FString UBlaziumBlueprintLibrary::GetRemoteConfigJson(const FString& Name, const FString& Fallback)
{
	return FBlaziumRemoteConfig::GetJson(Name, Fallback);
}

FString UBlaziumBlueprintLibrary::EnableMetrics(const FString& GameUid, const FString& BuildId)
{
	return FBlaziumMetrics::Enable(GameUid, BuildId);
}

void UBlaziumBlueprintLibrary::DisableMetrics()
{
	FBlaziumMetrics::Disable();
}

bool UBlaziumBlueprintLibrary::CountMetric(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson)
{
	return FBlaziumMetrics::Count(Name, Value, Unit, AttributesJson);
}

bool UBlaziumBlueprintLibrary::GaugeMetric(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson)
{
	return FBlaziumMetrics::Gauge(Name, Value, Unit, AttributesJson);
}

bool UBlaziumBlueprintLibrary::DistributionMetric(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson)
{
	return FBlaziumMetrics::Distribution(Name, Value, Unit, AttributesJson);
}

bool UBlaziumBlueprintLibrary::SetMetricAttributes(const FString& AttributesJson)
{
	return FBlaziumMetrics::SetAttributes(AttributesJson);
}

void UBlaziumBlueprintLibrary::FlushMetrics()
{
	FBlaziumMetrics::Flush();
}
