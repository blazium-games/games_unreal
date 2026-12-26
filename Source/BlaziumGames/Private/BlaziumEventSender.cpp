#include "BlaziumEventSender.h"

#include "BlaziumTestMode.h"
#include "BlaziumWebBackend.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogBlaziumEvents, Log, All);

int32 FBlaziumEventSender::MaxQueueBytes = 5 * 1024 * 1024;
TFunction<int64()> FBlaziumEventSender::Now = []() { return FDateTime::UtcNow().ToUnixTimestamp(); };
TFunction<double()> FBlaziumEventSender::Running = []() { return FPlatformTime::Seconds(); };
TSharedPtr<FBlaziumEventSender> FBlaziumEventSender::Current;
#if PLATFORM_ANDROID || PLATFORM_IOS || PLATFORM_MAC
bool FBlaziumEventSender::bWithoutLibrary = true;
#else
bool FBlaziumEventSender::bWithoutLibrary = false;
#endif

namespace BlaziumEvents
{
const TCHAR* const NoConsent = TEXT("{\"ok\":true,\"queued\":false,\"reason\":\"consent_required\"}");
constexpr int32 SendAtEvents = 50;
constexpr double SendEverySeconds = 30;
constexpr int64 NewSessionAfterSeconds = 1800;

FString Fail(const TCHAR* Code, const FString& Message)
{
	return FString::Printf(TEXT("{\"ok\":false,\"error\":{\"code\":\"%s\",\"message\":\"%s\"}}"), Code, *FBlaziumWebBackend::EscapeJson(Message));
}

FString Bad(const FString& Message)
{
	return Fail(TEXT("BAD_REQUEST"), Message);
}

TSharedPtr<FJsonObject> Parse(const FString& Json)
{
	TSharedPtr<FJsonObject> Object;
	if (Json.IsEmpty() || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object))
	{
		return nullptr;
	}
	return Object;
}

FString ToJson(const TSharedRef<FJsonObject>& Object)
{
	FString Json;
	FJsonSerializer::Serialize(Object, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
	return Json;
}

FString Text(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key)
{
	FString Value;
	if (Object.IsValid())
	{
		Object->TryGetStringField(Key, Value);
	}
	return Value;
}

int64 Number(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key)
{
	double Value = 0;
	return Object.IsValid() && Object->TryGetNumberField(Key, Value) ? static_cast<int64>(Value) : 0;
}

FString Id(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key)
{
	const FString Value = Text(Object, Key);
	return Value.Len() == 32 ? Value : FString();
}

FString NewId()
{
	return FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
}

int32 Utf8Length(const FString& Value)
{
	return FTCHARToUTF8(*Value).Length();
}

int64 Seconds(int64 From, int64 To)
{
	return From > 0 ? FMath::Clamp<int64>(To - From, 0, 86400) : 0;
}

bool ValidName(const FString& Name)
{
	if (Name.IsEmpty() || Name.Len() > 64 || Name[0] < TEXT('a') || Name[0] > TEXT('z'))
	{
		return false;
	}
	for (const TCHAR C : Name)
	{
		if (!((C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('_') || C == TEXT('.') || C == TEXT('-')))
		{
			return false;
		}
	}
	return true;
}

bool HasText(const TSharedRef<FJsonObject>& Fields, const TCHAR* Key, int32 Longest = 128)
{
	if (!Fields->HasTypedField(Key, EJson::String))
	{
		return false;
	}
	const FString Value = Text(Fields, Key);
	return !Value.IsEmpty() && Value.Len() <= Longest;
}

bool OneOf(const TSharedRef<FJsonObject>& Fields, const TCHAR* Key, std::initializer_list<const TCHAR*> Allowed)
{
	const FString Value = Text(Fields, Key);
	for (const TCHAR* Word : Allowed)
	{
		if (Value.Equals(Word, ESearchCase::CaseSensitive))
		{
			return true;
		}
	}
	return false;
}

// Empty when the event may be stored, else what is wrong with it.
FString Check(const FString& Name, const TSharedRef<FJsonObject>& Fields)
{
	double Amount = 0;
	const bool bAmount = Fields->HasTypedField(TEXT("amount"), EJson::Number) && Fields->TryGetNumberField(TEXT("amount"), Amount) && FMath::IsFinite(Amount);
	if (Name == TEXT("level_start") || Name == TEXT("level_complete") || Name == TEXT("level_fail"))
	{
		return HasText(Fields, TEXT("level")) ? FString() : Name + TEXT(" needs a level of 1 to 128 characters");
	}
	if (Name == TEXT("item_acquired") || Name == TEXT("item_used"))
	{
		return HasText(Fields, TEXT("item_id")) ? FString() : Name + TEXT(" needs an item_id of 1 to 128 characters");
	}
	if (Name == TEXT("currency_earned") || Name == TEXT("currency_spent"))
	{
		if (!HasText(Fields, TEXT("currency")))
		{
			return Name + TEXT(" needs a currency");
		}
		return bAmount && Amount > 0 ? FString() : Name + TEXT(" needs an amount above 0");
	}
	if (Name == TEXT("purchase"))
	{
		const FString Currency = Text(Fields, TEXT("currency"));
		bool bCode = Currency.Len() == 3;
		for (const TCHAR C : Currency)
		{
			bCode = bCode && C >= TEXT('A') && C <= TEXT('Z');
		}
		if (!bCode)
		{
			return TEXT("purchase needs a currency of 3 capital letters, such as USD");
		}
		if (!bAmount || Amount < 0 || Amount > 9.0e15 || FMath::Floor(Amount) != Amount)
		{
			return TEXT("purchase needs an amount in cents, 0 or more");
		}
		return HasText(Fields, TEXT("item_id")) ? FString() : FString(TEXT("purchase needs an item_id of 1 to 128 characters"));
	}
	if (Name == TEXT("ad_event"))
	{
		if (!OneOf(Fields, TEXT("action"), { TEXT("request"), TEXT("loaded"), TEXT("shown"), TEXT("clicked"), TEXT("reward_received"), TEXT("failed_show") }))
		{
			return TEXT("ad_event.action must be request, loaded, shown, clicked, reward_received or failed_show");
		}
		return OneOf(Fields, TEXT("ad_type"), { TEXT("video"), TEXT("rewarded_video"), TEXT("playable"), TEXT("interstitial"), TEXT("offer_wall"), TEXT("banner"), TEXT("app_open") })
			? FString() : FString(TEXT("ad_event.ad_type must be video, rewarded_video, playable, interstitial, offer_wall, banner or app_open"));
	}
	if (Name == TEXT("error_event"))
	{
		if (!OneOf(Fields, TEXT("severity"), { TEXT("debug"), TEXT("info"), TEXT("warning"), TEXT("error"), TEXT("critical") }))
		{
			return TEXT("error_event.severity must be debug, info, warning, error or critical");
		}
		return HasText(Fields, TEXT("message"), MAX_int32) ? FString() : FString(TEXT("error_event needs a message"));
	}
	return FString();
}

// 3 is kept longest.
int32 Tier(const FString& Name)
{
	static const TSet<FString> Last = { TEXT("session_start"), TEXT("boot_ok"), TEXT("first_input"), TEXT("session_end"), TEXT("quit"), TEXT("crash"), TEXT("purchase") };
	static const TSet<FString> Second = { TEXT("level_start"), TEXT("level_complete"), TEXT("level_fail"), TEXT("currency_earned"), TEXT("currency_spent"),
		TEXT("item_acquired"), TEXT("item_used"), TEXT("match_start"), TEXT("match_end"), TEXT("tutorial_step"), TEXT("ad_event"), TEXT("error_event") };
	return Last.Contains(Name) ? 3 : Second.Contains(Name) ? 2 : 1;
}

void Http(const FBlaziumEventSender::FRequest& In, TFunction<void(const FBlaziumEventSender::FReply&)> Done)
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(In.Url);
	Request->SetVerb(TEXT("POST"));
	for (const TPair<FString, FString>& Header : In.Headers)
	{
		Request->SetHeader(Header.Key, Header.Value);
	}
	Request->SetContentAsString(In.Body);
	Request->SetTimeout(30.0f);
	Request->OnProcessRequestComplete().BindLambda([Done = MoveTemp(Done)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		FBlaziumEventSender::FReply Reply;
		if (bConnected && Response.IsValid())
		{
			Reply.Status = Response->GetResponseCode();
			Reply.Body = Response->GetContentAsString();
			Reply.RetryAfter = Response->GetHeader(TEXT("Retry-After"));
		}
		Done(Reply);
	});
	Request->ProcessRequest();
}

// What an event says about the device: no serial number, advertising id or other id of the device.
TArray<TPair<FString, FString>> Device()
{
#if PLATFORM_ANDROID
	const FString Os = TEXT("android");
#elif PLATFORM_IOS
	const FString Os = TEXT("ios");
#elif PLATFORM_MAC
	const FString Os = TEXT("macos");
#elif PLATFORM_WINDOWS
	const FString Os = TEXT("windows");
#else
	const FString Os = TEXT("linux");
#endif
#if PLATFORM_CPU_ARM_FAMILY
	const FString Arch = TEXT("arm64");
#else
	const FString Arch = TEXT("x86_64");
#endif
	TArray<TPair<FString, FString>> Fields;
	Fields.Emplace(TEXT("app_version"), GetDefault<UGeneralProjectSettings>()->ProjectVersion.Left(64));
	Fields.Emplace(TEXT("platform"), Os);
	Fields.Emplace(TEXT("os"), Os);
	Fields.Emplace(TEXT("arch"), Arch);
	Fields.Emplace(TEXT("channel"), TEXT("stable"));
	Fields.Emplace(TEXT("os_version"), FPlatformMisc::GetOSVersion().Left(64));
	Fields.Emplace(TEXT("sdk_name"), TEXT("unreal-sdk"));
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("BlaziumGames")); Plugin.IsValid())
	{
		Fields.Emplace(TEXT("sdk_version"), Plugin->GetDescriptor().VersionName.Left(64));
	}
	Fields.Emplace(TEXT("engine_version"), TEXT("Unreal ") + FEngineVersion::Current().ToString(EVersionComponent::Patch));
	const FString Language = FPlatformMisc::GetDefaultLanguage();
	if (Language.Len() <= 16)
	{
		Fields.Emplace(TEXT("language"), Language);
	}
	Fields.RemoveAll([](const TPair<FString, FString>& Field) { return Field.Value.IsEmpty(); });
	return Fields;
}
}

FString FBlaziumEventSender::NotConfigured()
{
	return BlaziumEvents::Fail(TEXT("NOT_CONFIGURED"), TEXT("call ConfigureAnalytics with the game uid and the build id first"));
}

FString FBlaziumEventSender::Configure(const FString& InGame, const FString& InBuild, bool bRequireConsent)
{
	const FString Game = InGame.TrimStartAndEnd();
	const FString Build = InBuild.TrimStartAndEnd();
	if (Game.IsEmpty() || Build.IsEmpty())
	{
		return BlaziumEvents::Bad(TEXT("the game uid and the build id are needed"));
	}
	if (FBlaziumTestMode::GameUid.IsEmpty())
	{
		FBlaziumTestMode::GameUid = Game;
	}
	if (FBlaziumTestMode::BuildId.IsEmpty())
	{
		FBlaziumTestMode::BuildId = Build;
	}
	if (bWithoutLibrary && !Current.IsValid())
	{
		FOptions Options;
		Options.Game = Game;
		Options.Build = Build;
		Options.Folder = FPaths::ProjectSavedDir();
		Options.ApiBase = FBlaziumTestMode::ApiBase;
		Options.Device = BlaziumEvents::Device();
		Options.bRequireConsent = bRequireConsent;
		Options.bDebugBuild = !UE_BUILD_SHIPPING;
		Options.Transport = &BlaziumEvents::Http;
		Options.Warn = [](const FString& Line) { UE_LOG(LogBlaziumEvents, Warning, TEXT("%s"), *Line); };
		Current = MakeShared<FBlaziumEventSender>(MoveTemp(Options));
	}
	return TEXT("{\"ok\":true}");
}

FBlaziumEventSender::FBlaziumEventSender(FOptions&& InOptions)
	: Options(MoveTemp(InOptions))
	, Globals(MakeShared<FJsonObject>())
	, Groups(MakeShared<FJsonObject>())
{
	FString Safe;
	for (const TCHAR C : Options.Game)
	{
		Safe.AppendChar((C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('-') ? C : TEXT('_'));
	}
	Dir = FPaths::Combine(Options.Folder, TEXT("blazium-events"), Safe.IsEmpty() ? FString(TEXT("game")) : Safe);
	Load();
	LastSend = Running();
}

FString FBlaziumEventSender::Record(const FString& Name, const FString& FieldsJson)
{
	if (!BlaziumEvents::ValidName(Name))
	{
		return BlaziumEvents::Bad(TEXT("event names start with a-z and use a-z, 0-9, _, . and -, at most 64 characters"));
	}
	const FString Raw = FieldsJson.TrimStartAndEnd();
	const TSharedPtr<FJsonObject> Parsed = Raw.IsEmpty() || Raw == TEXT("null") ? MakeShared<FJsonObject>() : BlaziumEvents::Parse(Raw);
	if (!Parsed.IsValid())
	{
		return BlaziumEvents::Bad(TEXT("fields must be a JSON object of simple values"));
	}
	const TSharedRef<FJsonObject> Fields = Parsed.ToSharedRef();
	const FString Refused = BlaziumEvents::Check(Name, Fields);
	if (!Refused.IsEmpty())
	{
		return BlaziumEvents::Bad(Refused);
	}
	if (!(Name == TEXT("error_event") ? ErrorsAllowed() : UsageAllowed()))
	{
		return BlaziumEvents::NoConsent;
	}
	if (UsageAllowed() && Name.StartsWith(TEXT("level_"), ESearchCase::CaseSensitive) && Fields->HasTypedField(TEXT("level"), EJson::String) && !Fields->HasField(TEXT("attempt")))
	{
		const FString Level = BlaziumEvents::Text(Fields, TEXT("level"));
		TPair<FString, int64>* Attempt = Attempts.FindByPredicate([&Level](const TPair<FString, int64>& Row) { return Row.Key.Equals(Level, ESearchCase::CaseSensitive); });
		if (Name == TEXT("level_start"))
		{
			if (Attempt == nullptr)
			{
				Attempt = &Attempts.Emplace_GetRef(Level, 0);
			}
			++Attempt->Value;
			SaveState();
		}
		if (Attempt != nullptr)
		{
			Fields->SetNumberField(TEXT("attempt"), static_cast<double>(Attempt->Value));
		}
	}
	return Add(Name, Fields, FString(), 0, true);
}

FString FBlaziumEventSender::StartSession()
{
	bSessionWanted = true;
	if (!UsageAllowed())
	{
		return BlaziumEvents::NoConsent;
	}
	if (bSessionActive)
	{
		return FString::Printf(TEXT("{\"ok\":true,\"session_id\":\"%s\",\"already_active\":true}"), *SessionId);
	}
	EnsureInstallId();
	RecoverSession();
	SessionId = BlaziumEvents::NewId();
	bSessionActive = true;
	SessionStarted = Now();
	PausedAt = 0;
	++SessionCount;
	SaveState();
	const TSharedRef<FJsonObject> Fields = MakeShared<FJsonObject>();
	Fields->SetNumberField(TEXT("session_count"), static_cast<double>(SessionCount));
	const FString Answer = Add(TEXT("session_start"), Fields, SessionId, 0, false);
	if (!bBooted)
	{
		bBooted = true;
		Add(TEXT("boot_ok"), MakeShared<FJsonObject>(), SessionId, 0, false);
	}
	return Answer;
}

FString FBlaziumEventSender::EndSession()
{
	bSessionWanted = false;
	if (!UsageAllowed())
	{
		return BlaziumEvents::NoConsent;
	}
	return bSessionActive ? EndSessionAt(Now()) : FString(TEXT("{\"ok\":true,\"queued\":false,\"reason\":\"no_session\"}"));
}

static TSharedRef<FJsonObject> SessionEnd(int64 Seconds, int64 Played, const TCHAR* Ending)
{
	const TSharedRef<FJsonObject> Fields = MakeShared<FJsonObject>();
	Fields->SetNumberField(TEXT("seconds"), static_cast<double>(Seconds));
	Fields->SetNumberField(TEXT("total_playtime_seconds"), static_cast<double>(Played));
	Fields->SetStringField(TEXT("ending"), Ending);
	return Fields;
}

FString FBlaziumEventSender::EndSessionAt(int64 At)
{
	const int64 Seconds = BlaziumEvents::Seconds(SessionStarted, At);
	PlayedSeconds += Seconds;
	bSessionActive = false;
	SaveState();
	return Add(TEXT("session_end"), SessionEnd(Seconds, PlayedSeconds, TEXT("clean")), SessionId, At, false);
}

void FBlaziumEventSender::RecoverSession()
{
	if (OpenSession.IsEmpty())
	{
		return;
	}
	const FString Session = OpenSession;
	OpenSession.Empty();
	const int64 Time = Now();
	const int64 Seen = FMath::Max(Time - MaxAge + 24 * 3600, FMath::Min(Time, OpenSeen));
	const int64 Seconds = BlaziumEvents::Seconds(OpenStarted, OpenSeen);
	PlayedSeconds += Seconds;
	Add(TEXT("session_end"), SessionEnd(Seconds, PlayedSeconds, TEXT("recovered")), Session, Seen, false);
}

void FBlaziumEventSender::Pause()
{
	if (bSessionActive && PausedAt == 0)
	{
		PausedAt = Now();
		SaveState();
	}
	Flush();
}

void FBlaziumEventSender::Resume()
{
	const int64 Left = PausedAt;
	PausedAt = 0;
	if (Left > 0 && bSessionActive && UsageAllowed() && Now() - Left >= BlaziumEvents::NewSessionAfterSeconds)
	{
		EndSessionAt(Left);
		StartSession();
	}
}

void FBlaziumEventSender::Tick()
{
	const double Time = Running();
	if (bSessionActive && PausedAt == 0 && Time - LastSaved >= 60)
	{
		SaveState();
	}
	if (bSending || Time < NextTry)
	{
		return;
	}
	if (ToDelete.Num() > 0 || (Halted.IsEmpty() && Queue.Num() > 0 && (Queue.Num() >= BlaziumEvents::SendAtEvents || Time - LastSend >= BlaziumEvents::SendEverySeconds)))
	{
		Send();
	}
}

FString FBlaziumEventSender::Flush()
{
	if (!Halted.IsEmpty())
	{
		return BlaziumEvents::Fail(TEXT("REPORTING_OFF"), Halted);
	}
	const int32 Count = Queue.Num();
	if (!bSending && Count > 0 && Running() >= NextTry)
	{
		Send();
	}
	return FString::Printf(TEXT("{\"ok\":true,\"queued\":%d}"), Count);
}

FString FBlaziumEventSender::SetGlobalFields(const FString& FieldsJson)
{
	const FString Raw = FieldsJson.TrimStartAndEnd();
	if (Raw.IsEmpty() || Raw == TEXT("null") || Raw == TEXT("{}"))
	{
		Globals->Values.Empty();
		return TEXT("{\"ok\":true,\"count\":0}");
	}
	const TSharedPtr<FJsonObject> Fields = BlaziumEvents::Parse(Raw);
	if (!Fields.IsValid())
	{
		return BlaziumEvents::Bad(TEXT("fields must be a JSON object of simple values"));
	}
	for (const auto& Field : Fields->Values)
	{
		const FString Key(*Field.Key);
		FString Value;
		if (!Field.Value.IsValid() || Field.Value->IsNull() || (Field.Value->Type == EJson::String && Field.Value->TryGetString(Value) && Value.IsEmpty()))
		{
			Globals->RemoveField(Key);
		}
		else
		{
			Globals->SetField(Key, Field.Value);
		}
	}
	return FString::Printf(TEXT("{\"ok\":true,\"count\":%d}"), Globals->Values.Num());
}

FString FBlaziumEventSender::SetPlayerGroup(const FString& Group, const FString& Value)
{
	if (Group.IsEmpty() || Group.Len() > 64)
	{
		return BlaziumEvents::Bad(TEXT("group must be 1 to 64 characters"));
	}
	if (Value.IsEmpty())
	{
		Groups->RemoveField(Group);
	}
	else
	{
		Groups->SetStringField(Group, Value.Left(64));
	}
	return TEXT("{\"ok\":true}");
}

FString FBlaziumEventSender::SetConsent(const FString& ChoicesJson)
{
	const FString Raw = ChoicesJson.TrimStartAndEnd();
	TSharedPtr<FJsonObject> Choices;
	if (Raw == TEXT("true"))
	{
		Choices = BlaziumEvents::Parse(TEXT("{\"usage\":true}"));
	}
	else if (Raw == TEXT("false"))
	{
		Choices = BlaziumEvents::Parse(TEXT("{\"crashes\":false,\"errors\":false,\"performance\":false,\"usage\":false}"));
	}
	else
	{
		Choices = BlaziumEvents::Parse(Raw);
	}
	if (!Choices.IsValid())
	{
		return BlaziumEvents::Bad(TEXT("choices must be true, false or a JSON object"));
	}
	const TPair<const TCHAR*, bool*> Known[] = {
		TPair<const TCHAR*, bool*>(TEXT("crashes"), &bCrashes), TPair<const TCHAR*, bool*>(TEXT("errors"), &bErrors),
		TPair<const TCHAR*, bool*>(TEXT("performance"), &bPerformance), TPair<const TCHAR*, bool*>(TEXT("usage"), &bUsage) };
	int32 Found = 0;
	for (const TPair<const TCHAR*, bool*>& Choice : Known)
	{
		if (Choices->HasField(Choice.Key))
		{
			++Found;
			if (!Choices->HasTypedField(Choice.Key, EJson::Boolean))
			{
				return BlaziumEvents::Bad(TEXT("consent choices must be booleans"));
			}
		}
	}
	if (Found != Choices->Values.Num())
	{
		return BlaziumEvents::Bad(TEXT("unknown consent choice; use crashes, errors, performance and usage"));
	}
	if (!bDecided && Options.bRequireConsent)
	{
		// Only what the player was asked about is allowed.
		bCrashes = bErrors = bPerformance = bUsage = false;
	}
	for (const TPair<const TCHAR*, bool*>& Choice : Known)
	{
		Choices->TryGetBoolField(Choice.Key, *Choice.Value);
	}
	bDecided = true;
	const bool bSaved = Write(TEXT("consent.json"), ConsentJson());
	if (!bUsage)
	{
		Forget();
	}
	else if (!bErrors)
	{
		Drop([](const FEntry& Entry) { return Entry.Name == TEXT("error_event"); });
	}
	if (bUsage)
	{
		EnsureInstallId();
		if (bSessionWanted)
		{
			StartSession();
		}
	}
	if (!bSaved)
	{
		return BlaziumEvents::Fail(TEXT("NOT_SAVED"), TEXT("the choice applies now but could not be saved for the next start"));
	}
	return FString::Printf(TEXT("{\"ok\":true,\"consent\":%s,\"has_install_id\":%s}"), *ConsentJson(), InstallId.IsEmpty() ? TEXT("false") : TEXT("true"));
}

FString FBlaziumEventSender::ResetInstallId()
{
	Forget();
	if (UsageAllowed())
	{
		EnsureInstallId();
	}
	return FString::Printf(TEXT("{\"ok\":true,\"has_install_id\":%s}"), InstallId.IsEmpty() ? TEXT("false") : TEXT("true"));
}

// Deletes everything here at once and asks the service to delete its part, again after a restart if needed.
FString FBlaziumEventSender::DeleteMyData()
{
	const FString Id = InstallId;
	Forget();
	if (Id.IsEmpty())
	{
		return TEXT("{\"ok\":true,\"deleted_local\":true}");
	}
	ToDelete.Add(Id);
	SaveState();
	if (!bSending)
	{
		Send();
	}
	return TEXT("{\"ok\":true,\"deleted_local\":true,\"remote_requested\":true}");
}

void FBlaziumEventSender::Forget()
{
	Queue.Empty();
	QueueBytes = 0;
	InstallId.Empty();
	SessionId.Empty();
	bSessionActive = false;
	SessionStarted = 0;
	PausedAt = 0;
	SessionCount = 0;
	PlayedSeconds = 0;
	OpenSession.Empty();
	Attempts.Empty();
	Delete(TEXT("events.jsonl"));
	if (ToDelete.Num() > 0)
	{
		SaveState();
	}
	else
	{
		Delete(TEXT("state.json"));
	}
}

FString FBlaziumEventSender::Add(const FString& Name, const TSharedRef<FJsonObject>& Fields, const FString& InSession, int64 At, bool bWithGlobals)
{
	if (!Halted.IsEmpty())
	{
		return TEXT("{\"ok\":true,\"queued\":false,\"reason\":\"reporting_paused\"}");
	}
	if (UsageAllowed())
	{
		EnsureInstallId();
	}
	FString Session = InSession;
	if (Session.IsEmpty())
	{
		if (SessionId.IsEmpty())
		{
			SessionId = BlaziumEvents::NewId();
		}
		Session = SessionId;
	}
	FEntry Entry;
	Entry.Name = Name;
	Entry.Id = BlaziumEvents::NewId();
	const TSharedRef<FJsonObject> Event = MakeShared<FJsonObject>();
	Event->SetStringField(TEXT("event"), Name);
	Event->SetStringField(TEXT("event_id"), Entry.Id);
	Event->SetStringField(TEXT("session_id"), Session);
	Event->SetNumberField(TEXT("client_time"), static_cast<double>(At > 0 ? At : Now()));
	Event->SetBoolField(TEXT("anonymous"), true);
	if (UsageAllowed())
	{
		Event->SetStringField(TEXT("install_id"), InstallId);
	}
	Event->SetStringField(TEXT("build_id"), Options.Build.Left(64));
	for (const TPair<FString, FString>& Field : Options.Device)
	{
		Event->SetStringField(Field.Key, Field.Value);
	}
	// The game cannot replace the fields above.
	const auto Free = [&Event](const FString& Key)
	{
		return !Event->HasField(Key) && Key != TEXT("install_id") && Key != TEXT("device_uid");
	};
	const int32 Room = MaxFields - Event->Values.Num();
	TArray<TPair<FString, TSharedPtr<FJsonValue>>> Own;
	for (const auto& Field : Fields->Values)
	{
		const FString Key(*Field.Key);
		if (Field.Value.IsValid() && !Field.Value->IsNull() && Free(Key))
		{
			Own.Emplace(Key, Field.Value);
		}
	}
	if (Own.Num() > Room)
	{
		return BlaziumEvents::Bad(FString::Printf(TEXT("an event takes at most %d fields of your own"), Room));
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Own)
	{
		Event->SetField(Field.Key, Field.Value);
	}
	if (bWithGlobals)
	{
		for (const TSharedRef<FJsonObject>& Extra : { Globals, Groups })
		{
			for (const auto& Field : Extra->Values)
			{
				const FString Key(*Field.Key);
				if (Event->Values.Num() < MaxFields && Free(Key))
				{
					Event->SetField(Key, Field.Value);
				}
			}
		}
	}
	Entry.Json = BlaziumEvents::ToJson(Event);
	Entry.Bytes = BlaziumEvents::Utf8Length(Entry.Json);
	if (Entry.Bytes > MaxEventBytes)
	{
		return BlaziumEvents::Fail(TEXT("TOO_LARGE"), TEXT("event is larger than 4 KiB"));
	}
	QueueBytes += Entry.Bytes + 1;
	const FString Answer = FString::Printf(TEXT("{\"ok\":true,\"event_id\":\"%s\",\"session_id\":\"%s\",\"queued\":true,\"queue_size\":%d}"), *Entry.Id, *Session, Queue.Num() + 1);
	const FString Line = Entry.Json + TEXT("\n");
	Queue.Add(MoveTemp(Entry));
	if (QueueBytes > MaxQueueBytes)
	{
		MakeRoom();
		SaveQueue();
	}
	else
	{
		// When this fails, the event stays in memory and is sent from there.
		FFileHelper::SaveStringToFile(Line, *Path(TEXT("events.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	return Answer;
}

// The game's own events go first, then those of the built-in calls, then sessions and purchases. Oldest first.
void FBlaziumEventSender::MakeRoom()
{
	const int32 Limit = MaxQueueBytes - MaxQueueBytes / 10; // so that the file is not written again for each event
	for (int32 Tier = 1; Tier <= 3 && QueueBytes > Limit; ++Tier)
	{
		Drop([this, Limit, Tier](const FEntry& Entry) { return QueueBytes > Limit && BlaziumEvents::Tier(Entry.Name) == Tier; }, false);
	}
}

void FBlaziumEventSender::Drop(TFunctionRef<bool(const FEntry&)> Which, bool bSave)
{
	TArray<FEntry> Kept;
	Kept.Reserve(Queue.Num());
	for (FEntry& Entry : Queue)
	{
		if (Which(Entry))
		{
			QueueBytes -= Entry.Bytes + 1;
		}
		else
		{
			Kept.Add(MoveTemp(Entry));
		}
	}
	Queue = MoveTemp(Kept);
	if (bSave)
	{
		SaveQueue();
	}
}

void FBlaziumEventSender::EnsureInstallId()
{
	if (InstallId.IsEmpty())
	{
		InstallId = BlaziumEvents::NewId();
		SaveState();
	}
}

void FBlaziumEventSender::Send()
{
	if (!bSending)
	{
		bSending = true;
		SendNext();
	}
}

void FBlaziumEventSender::SendNext()
{
	const TWeakPtr<FBlaziumEventSender> Weak = AsShared();
	if (ToDelete.Num() > 0)
	{
		Options.Transport(Request(TEXT("/public/telemetry/delete"), FString::Printf(TEXT("{\"install_id\":\"%s\"}"), *ToDelete[0])), [Weak](const FReply& Reply)
		{
			if (const TSharedPtr<FBlaziumEventSender> Self = Weak.Pin())
			{
				Self->OnDeleted(Reply);
			}
		});
		return;
	}
	if (Queue.Num() == 0 || !Halted.IsEmpty())
	{
		bSending = false;
		return;
	}
	TArray<FString> Ids;
	FString FirstName;
	const FRequest Next = Request(TEXT("/public/events"), Batch(Ids, FirstName));
	Options.Transport(Next, [Weak, Ids = MoveTemp(Ids), FirstName](const FReply& Reply)
	{
		if (const TSharedPtr<FBlaziumEventSender> Self = Weak.Pin())
		{
			Self->OnBatch(Ids, FirstName, Reply);
		}
	});
}

void FBlaziumEventSender::OnDeleted(const FReply& Reply)
{
	if (Reply.Status == 0 || Reply.Status == 429 || Reply.Status >= 500)
	{
		Wait(Reply);
		return;
	}
	if (Reply.Status >= 300)
	{
		Options.Warn(FString::Printf(TEXT("The service did not delete the analytics of this player: HTTP %d."), Reply.Status));
	}
	if (ToDelete.Num() > 0)
	{
		ToDelete.RemoveAt(0);
	}
	if (ToDelete.Num() == 0 && !UsageAllowed() && !ErrorsAllowed())
	{
		Delete(TEXT("state.json"));
	}
	else
	{
		SaveState();
	}
	SendNext();
}

void FBlaziumEventSender::OnBatch(const TArray<FString>& Ids, const FString& FirstName, const FReply& Reply)
{
	LastSend = Running();
	const TSharedPtr<FJsonObject> Answer = BlaziumEvents::Parse(Reply.Body);
	const TSharedPtr<FJsonObject>* Error = nullptr;
	if (Answer.IsValid())
	{
		Answer->TryGetObjectField(TEXT("error"), Error);
	}
	const int64 Code = Error != nullptr ? BlaziumEvents::Number(*Error, TEXT("code")) : 0;
	const FString Message = Error != nullptr ? BlaziumEvents::Text(*Error, TEXT("message")) : FString();
	const auto Sent = [&Ids](const FEntry& Entry) { return Ids.Contains(Entry.Id); };
	// The sign-in page of a hotel network also answers 200, but without a count.
	if (Reply.Status >= 200 && Reply.Status < 300 && Answer.IsValid() && Answer->HasTypedField(TEXT("count"), EJson::Number))
	{
		Failures = 0;
		NextTry = 0;
		BatchLimit = MaxBatch;
		for (const TCHAR* List : { TEXT("rejected"), TEXT("warnings") })
		{
			const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
			if (Answer->TryGetArrayField(List, Rows))
			{
				for (const TSharedPtr<FJsonValue>& Row : *Rows)
				{
					const TSharedPtr<FJsonObject>* Problem = nullptr;
					if (Row.IsValid() && Row->TryGetObject(Problem) && !BlaziumEvents::Text(*Problem, TEXT("message")).IsEmpty())
					{
						Options.Warn(BlaziumEvents::Text(*Problem, TEXT("message")));
					}
				}
			}
		}
		Drop(Sent);
	}
	else if (Reply.Status == 403 && (Code == 4030 || Code == 4033))
	{
		// An unknown game or build, or reporting is off. Nothing more is sent in this run.
		Halted = Message.IsEmpty() ? FString(TEXT("The service does not accept events of this game or build.")) : Message;
		Options.Warn(Halted);
	}
	else if (Reply.Status == 400 || Reply.Status == 413)
	{
		if (Ids.Num() > 1)
		{
			BatchLimit = Ids.Num() / 2; // find the event that is wrong
		}
		else
		{
			Options.Warn(FirstName + TEXT(" was refused and dropped. ") + Message);
			BatchLimit = MaxBatch;
			Drop(Sent);
		}
	}
	else
	{
		Wait(Reply);
		return;
	}
	SendNext();
}

void FBlaziumEventSender::Wait(const FReply& Reply)
{
	bSending = false;
	++Failures;
	const FString Asked = Reply.RetryAfter.TrimStartAndEnd();
	double Delay = Asked.IsNumeric() ? FCString::Atod(*Asked) : 0;
	if (Delay <= 0)
	{
		Delay = FMath::Min(300, 1 << FMath::Min(Failures, 9));
		Delay += Delay * FMath::FRand() / 4; // so that devices do not come back together
	}
	NextTry = Running() + FMath::Min(Delay, 24.0 * 3600);
}

FBlaziumEventSender::FRequest FBlaziumEventSender::Request(const TCHAR* InPath, const FString& Body) const
{
	FRequest Out;
	Out.Url = Options.ApiBase + InPath;
	Out.Headers.Add(TEXT("Content-Type"), TEXT("application/json"));
	Out.Headers.Add(TEXT("X-App-Id"), Options.Game);
	Out.Headers.Add(TEXT("X-Build-Id"), Options.Build);
	Out.Body = Body;
	return Out;
}

FString FBlaziumEventSender::Batch(TArray<FString>& Ids, FString& FirstName) const
{
	FString Body = TEXT("{");
	for (const TPair<FString, FString>& Field : Options.Device)
	{
		if (Field.Key == TEXT("os") || Field.Key == TEXT("arch") || Field.Key == TEXT("channel"))
		{
			Body += FString::Printf(TEXT("\"%s\":\"%s\","), *Field.Key, *FBlaziumWebBackend::EscapeJson(Field.Value));
		}
	}
	Body += FString::Printf(TEXT("\"sent_at\":%lld,\"partial\":true"), Now());
	if (Options.bDebugBuild)
	{
		Body += TEXT(",\"debug_build\":true");
	}
	Body += TEXT(",\"events\":[");
	int32 Bytes = 512;
	for (const FEntry& Entry : Queue)
	{
		if (Ids.Num() >= BatchLimit || (Ids.Num() > 0 && Bytes + Entry.Bytes + 1 > MaxRequestBytes))
		{
			break;
		}
		if (Ids.Num() == 0)
		{
			FirstName = Entry.Name;
		}
		else
		{
			Body += TEXT(",");
		}
		Body += Entry.Json;
		Bytes += Entry.Bytes + 1;
		Ids.Add(Entry.Id);
	}
	return Body + TEXT("]}");
}

FString FBlaziumEventSender::ConsentJson() const
{
	const auto Word = [](bool bValue) { return bValue ? TEXT("true") : TEXT("false"); };
	return FString::Printf(TEXT("{\"crashes\":%s,\"errors\":%s,\"performance\":%s,\"usage\":%s}"), Word(bCrashes), Word(bErrors), Word(bPerformance), Word(bUsage));
}

void FBlaziumEventSender::Load()
{
	if (const TSharedPtr<FJsonObject> Choices = BlaziumEvents::Parse(Read(TEXT("consent.json"))); Choices.IsValid())
	{
		bDecided = true;
		Choices->TryGetBoolField(TEXT("crashes"), bCrashes);
		Choices->TryGetBoolField(TEXT("errors"), bErrors);
		Choices->TryGetBoolField(TEXT("performance"), bPerformance);
		Choices->TryGetBoolField(TEXT("usage"), bUsage);
	}
	const TSharedPtr<FJsonObject> State = BlaziumEvents::Parse(Read(TEXT("state.json")));
	if (State.IsValid())
	{
		State->TryGetStringArrayField(TEXT("delete"), ToDelete);
	}
	if (!UsageAllowed() && !ErrorsAllowed())
	{
		Forget();
		return;
	}
	if (UsageAllowed() && State.IsValid())
	{
		InstallId = BlaziumEvents::Id(State, TEXT("install_id"));
		SessionCount = BlaziumEvents::Number(State, TEXT("session_count"));
		PlayedSeconds = BlaziumEvents::Number(State, TEXT("played_seconds"));
		OpenSession = BlaziumEvents::Id(State, TEXT("session_id"));
		OpenStarted = BlaziumEvents::Number(State, TEXT("session_started"));
		OpenSeen = BlaziumEvents::Number(State, TEXT("session_seen"));
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (State->TryGetArrayField(TEXT("attempts"), Rows))
		{
			for (const TSharedPtr<FJsonValue>& Row : *Rows)
			{
				const TSharedPtr<FJsonObject>* Level = nullptr;
				if (Row.IsValid() && Row->TryGetObject(Level))
				{
					Attempts.Emplace(BlaziumEvents::Text(*Level, TEXT("level")), BlaziumEvents::Number(*Level, TEXT("attempt")));
				}
			}
		}
	}
	const int64 Oldest = Now() - MaxAge;
	bool bChanged = false;
	TArray<FString> Lines;
	Read(TEXT("events.jsonl")).ParseIntoArray(Lines, TEXT("\n"));
	for (FString& Line : Lines)
	{
		// The last line is cut off when the game was killed while it wrote.
		const TSharedPtr<FJsonObject> Fields = BlaziumEvents::Parse(Line);
		if (BlaziumEvents::Id(Fields, TEXT("event_id")).IsEmpty() || BlaziumEvents::Number(Fields, TEXT("client_time")) < Oldest)
		{
			bChanged = true;
			continue;
		}
		FEntry Entry;
		Entry.Name = BlaziumEvents::Text(Fields, TEXT("event"));
		Entry.Id = BlaziumEvents::Id(Fields, TEXT("event_id"));
		Entry.Bytes = BlaziumEvents::Utf8Length(Line);
		Entry.Json = MoveTemp(Line);
		QueueBytes += Entry.Bytes + 1;
		Queue.Add(MoveTemp(Entry));
	}
	if (bChanged)
	{
		SaveQueue();
	}
}

void FBlaziumEventSender::SaveState()
{
	LastSaved = Running();
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	State->SetStringField(TEXT("install_id"), InstallId);
	State->SetNumberField(TEXT("session_count"), static_cast<double>(SessionCount));
	State->SetNumberField(TEXT("played_seconds"), static_cast<double>(PlayedSeconds));
	if (bSessionActive || !OpenSession.IsEmpty())
	{
		State->SetStringField(TEXT("session_id"), bSessionActive ? SessionId : OpenSession);
		State->SetNumberField(TEXT("session_started"), static_cast<double>(bSessionActive ? SessionStarted : OpenStarted));
		State->SetNumberField(TEXT("session_seen"), static_cast<double>(!bSessionActive ? OpenSeen : PausedAt > 0 ? PausedAt : Now()));
	}
	TArray<TSharedPtr<FJsonValue>> Levels;
	for (const TPair<FString, int64>& Attempt : Attempts)
	{
		const TSharedRef<FJsonObject> Level = MakeShared<FJsonObject>();
		Level->SetStringField(TEXT("level"), Attempt.Key);
		Level->SetNumberField(TEXT("attempt"), static_cast<double>(Attempt.Value));
		Levels.Add(MakeShared<FJsonValueObject>(Level));
	}
	State->SetArrayField(TEXT("attempts"), Levels);
	TArray<TSharedPtr<FJsonValue>> Deletions;
	for (const FString& Id : ToDelete)
	{
		Deletions.Add(MakeShared<FJsonValueString>(Id));
	}
	State->SetArrayField(TEXT("delete"), Deletions);
	Write(TEXT("state.json"), BlaziumEvents::ToJson(State));
}

void FBlaziumEventSender::SaveQueue()
{
	if (Queue.Num() == 0)
	{
		Delete(TEXT("events.jsonl"));
		return;
	}
	FString Lines;
	Lines.Reserve(QueueBytes);
	for (const FEntry& Entry : Queue)
	{
		Lines += Entry.Json;
		Lines += TEXT("\n");
	}
	Write(TEXT("events.jsonl"), Lines);
}

FString FBlaziumEventSender::Path(const TCHAR* Name) const
{
	return FPaths::Combine(Dir, Name);
}

FString FBlaziumEventSender::Read(const TCHAR* Name) const
{
	FString File = Path(Name);
	if (!FPaths::FileExists(File))
	{
		File += TEXT(".new"); // the game was killed between the two steps of Write
	}
	FString Text;
	if (FPaths::FileExists(File))
	{
		FFileHelper::LoadFileToString(Text, *File);
	}
	return Text;
}

bool FBlaziumEventSender::Write(const TCHAR* Name, const FString& Text) const
{
	const FString File = Path(Name);
	const FString New = File + TEXT(".new");
	return FFileHelper::SaveStringToFile(Text, *New, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && IFileManager::Get().Move(*File, *New, true, true);
}

void FBlaziumEventSender::Delete(const TCHAR* Name) const
{
	const FString File = Path(Name);
	IFileManager::Get().Delete(*File, false, true, true);
	IFileManager::Get().Delete(*(File + TEXT(".new")), false, true, true);
}
