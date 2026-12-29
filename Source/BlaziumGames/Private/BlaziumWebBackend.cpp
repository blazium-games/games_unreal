#include "BlaziumWebBackend.h"
#include "BlaziumWebSessions.h"

#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Misc/Guid.h"
#include "Misc/SecureHash.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
extern "C" {
int BlaziumWeb_HasHost();
int BlaziumWeb_ErrorsRefused(int Value);
char* BlaziumWeb_Origin();
char* BlaziumWeb_HostName();
void BlaziumWeb_Free(void* Ptr);
void BlaziumWeb_GodotCallAsync(const char* Method, const char* Params, int RequestId);
char* BlaziumWeb_PostToken(const char* Url, const char* Audience);
}

static FString TakeCString(char* Ptr)
{
	if (Ptr == nullptr)
	{
		return FString();
	}
	const FString Out(UTF8_TO_TCHAR(Ptr));
	BlaziumWeb_Free(Ptr);
	return Out;
}
#endif

enum class EBlaziumWebRoute : uint8
{
	Call,
	Token,
	Local,
	Unsupported,
};

struct FBlaziumWebRouteRow
{
	const TCHAR* ApiName;
	EBlaziumWebRoute Kind;
	const TCHAR* GodotCall;
};

// Blueprint and C++ names on the left. godotCall names on the right.
static const FBlaziumWebRouteRow GBlaziumWebRoutes[] = {
	{ TEXT("CallLogic"), EBlaziumWebRoute::Call, TEXT("sapi.call") },
	{ TEXT("CreateLobby"), EBlaziumWebRoute::Call, TEXT("lobby.token") },
	{ TEXT("JoinLobby"), EBlaziumWebRoute::Call, TEXT("lobby.token") },
	{ TEXT("LobbyStatus"), EBlaziumWebRoute::Call, TEXT("lobby.config") },
	{ TEXT("LobbySeat"), EBlaziumWebRoute::Call, TEXT("lobby.config") },
	{ TEXT("FetchIce"), EBlaziumWebRoute::Call, TEXT("lobby.iceServers") },
	{ TEXT("LeaveLobby"), EBlaziumWebRoute::Call, TEXT("lobby.forget") },
	{ TEXT("SendAction"), EBlaziumWebRoute::Call, TEXT("lobby.send") },
	{ TEXT("StartGame"), EBlaziumWebRoute::Call, TEXT("lobby.start") },
	{ TEXT("SetReady"), EBlaziumWebRoute::Call, TEXT("lobby.ready") },
	{ TEXT("Kick"), EBlaziumWebRoute::Call, TEXT("lobby.kick") },
	{ TEXT("SendChat"), EBlaziumWebRoute::Call, TEXT("lobby.chat") },
	{ TEXT("GetLobbyData"), EBlaziumWebRoute::Call, TEXT("lobby.data") },
	{ TEXT("SignInWithSteamTicket"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("GetSteamId"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("GetSteamExpires"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerInit"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerShutdown"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerLogOn"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerLogOff"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("IsServerLoggedOn"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("GetServerId"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerUnlockAchievement"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerSetStat"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerRecordEvent"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("ServerProgressRead"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("VerifyPlayer"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("StartLogin"), EBlaziumWebRoute::Call, TEXT("auth.promptSignIn") },
	{ TEXT("LoginState"), EBlaziumWebRoute::Call, TEXT("auth.getState") },
	{ TEXT("RestoreSession"), EBlaziumWebRoute::Call, TEXT("auth.getState") },
	{ TEXT("CancelLogin"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("Logout"), EBlaziumWebRoute::Call, TEXT("auth.logout") },
	{ TEXT("ReportBug"), EBlaziumWebRoute::Call, TEXT("bugs.report") },
	{ TEXT("BugNotices"), EBlaziumWebRoute::Call, TEXT("bugs.notices") },
	{ TEXT("AckBugNotices"), EBlaziumWebRoute::Call, TEXT("bugs.ack") },
	{ TEXT("Ownership"), EBlaziumWebRoute::Call, TEXT("player.ownership") },
	{ TEXT("UnlockAchievement"), EBlaziumWebRoute::Call, TEXT("player.achievement") },
	{ TEXT("SetStat"), EBlaziumWebRoute::Call, TEXT("player.stat") },
	{ TEXT("RecordEvent"), EBlaziumWebRoute::Call, TEXT("player.event") },
	{ TEXT("RecordStandardEvents"), EBlaziumWebRoute::Call, TEXT("player.events") },
	{ TEXT("TrackEvent"), EBlaziumWebRoute::Call, TEXT("analytics.track") },
	{ TEXT("SetGlobalFields"), EBlaziumWebRoute::Call, TEXT("analytics.setGlobalFields") },
	{ TEXT("SetPlayerGroup"), EBlaziumWebRoute::Call, TEXT("analytics.setPlayerGroup") },
	{ TEXT("StartSession"), EBlaziumWebRoute::Call, TEXT("analytics.startSession") },
	{ TEXT("EndSession"), EBlaziumWebRoute::Call, TEXT("analytics.endSession") },
	{ TEXT("SetUsageFromWindowV2"), EBlaziumWebRoute::Call, TEXT("analytics.setConsentFromWindow") },
	{ TEXT("SetPlayScene"), EBlaziumWebRoute::Call, TEXT("analytics.setScene") },
	{ TEXT("SetConsent"), EBlaziumWebRoute::Call, TEXT("analytics.setConsent") },
	{ TEXT("FlushEvents"), EBlaziumWebRoute::Call, TEXT("analytics.flush") },
	{ TEXT("ResetInstallId"), EBlaziumWebRoute::Call, TEXT("analytics.resetInstallId") },
	{ TEXT("DeleteMyData"), EBlaziumWebRoute::Call, TEXT("analytics.deleteMyData") },
	{ TEXT("FetchRemoteConfig"), EBlaziumWebRoute::Call, TEXT("config.configure") },
	{ TEXT("RefreshRemoteConfig"), EBlaziumWebRoute::Call, TEXT("config.refresh") },
	{ TEXT("RemoteConfig"), EBlaziumWebRoute::Call, TEXT("config.getAll") },
	{ TEXT("Progress"), EBlaziumWebRoute::Call, TEXT("player.progress") },
	{ TEXT("SetPresence"), EBlaziumWebRoute::Call, TEXT("social.setPresence") },
	{ TEXT("PatchNotices"), EBlaziumWebRoute::Call, TEXT("patches.notices") },
	{ TEXT("AckPatchNotices"), EBlaziumWebRoute::Call, TEXT("patches.ack") },
	{ TEXT("TransferItem"), EBlaziumWebRoute::Call, TEXT("player.transfer") },
	{ TEXT("RequestChat"), EBlaziumWebRoute::Call, TEXT("chat.token") },
	{ TEXT("ExportSession"), EBlaziumWebRoute::Unsupported, TEXT("") },
	{ TEXT("RequestToken"), EBlaziumWebRoute::Token, TEXT("") },
	{ TEXT("ForgetTokens"), EBlaziumWebRoute::Local, TEXT("") },
	{ TEXT("GetToken"), EBlaziumWebRoute::Token, TEXT("") },
};

static const FBlaziumWebRouteRow* FindRoute(const FString& ApiName)
{
	for (const FBlaziumWebRouteRow& Row : GBlaziumWebRoutes)
	{
		if (ApiName == Row.ApiName)
		{
			return &Row;
		}
	}
	return nullptr;
}

extern "C" void EMSCRIPTEN_KEEPALIVE BlaziumWeb_Complete(int RequestId, const char* Json)
{
	const FString Reply = (Json != nullptr) ? FString(UTF8_TO_TCHAR(Json)) : FString();
#if defined(PLATFORM_WASM) && PLATFORM_WASM
	// The browser callback can run on the page thread. Copy the UTF-8 value
	// before JS frees it, and touch Pending only on the game thread.
	if (!IsInGameThread())
	{
		AsyncTask(ENamedThreads::GameThread, [RequestId, Reply]()
		{
			FBlaziumWebBackend::Get().Complete(RequestId, Reply);
		});
		return;
	}
#endif
	FBlaziumWebBackend::Get().Complete(RequestId, Reply);
}

FBlaziumWebBackend& FBlaziumWebBackend::Get()
{
	static FBlaziumWebBackend Instance;
	return Instance;
}

FString FBlaziumWebBackend::Fail(const FString& Code, const FString& Message)
{
	const FString SafeCode = EscapeJson(Code);
	const FString SafeMessage = EscapeJson(Message);
	return FString::Printf(
		TEXT("{\"ok\":false,\"code\":\"%s\",\"error\":{\"code\":\"%s\",\"message\":\"%s\",\"retryable\":false}}"),
		*SafeCode,
		*SafeCode,
		*SafeMessage);
}

FString FBlaziumWebBackend::EscapeJson(const FString& Value)
{
	FString Out;
	Out.Reserve(Value.Len());
	for (const TCHAR C : Value)
	{
		switch (C)
		{
		case TEXT('\\'): Out += TEXT("\\\\"); break;
		case TEXT('"'): Out += TEXT("\\\""); break;
		case TEXT('\n'): Out += TEXT("\\n"); break;
		case TEXT('\r'): Out += TEXT("\\r"); break;
		default:
			if (static_cast<uint32>(C) < 0x20)
			{
				Out += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(C));
			}
			else
			{
				Out.AppendChar(C);
			}
			break;
		}
	}
	return Out;
}

FString FBlaziumWebBackend::SanitizeAppId(const FString& ApplicationId)
{
	const FString Id = ApplicationId.TrimStartAndEnd();
	if (Id.IsEmpty() || Id.Len() > 32)
	{
		return FString();
	}
	for (const TCHAR C : Id)
	{
		if (C < TEXT('0') || C > TEXT('9'))
		{
			return FString();
		}
	}
	return Id;
}

FString FBlaziumWebBackend::ApplicationIdFromHost(const FString& HostName)
{
	FString Host = HostName.TrimStartAndEnd().ToLower();
	const FString Suffix = TEXT(".discordsays.com");
	if (!Host.EndsWith(Suffix))
	{
		return FString();
	}
	Host.LeftChopInline(Suffix.Len());
	return SanitizeAppId(Host);
}

FString FBlaziumWebBackend::TokenUrl(const FString& Origin, const FString& ApplicationId)
{
	const FString Id = SanitizeAppId(ApplicationId);
	if (!Id.IsEmpty())
	{
		return TEXT("https://") + Id + TEXT(".discordsays.com/.proxy/blazium/token");
	}
	FString Base = Origin.TrimStartAndEnd();
	while (Base.EndsWith(TEXT("/")))
	{
		Base.LeftChopInline(1);
	}
	if (!Base.StartsWith(TEXT("https://")) || Base.Len() <= 8 || Base.Mid(8).Contains(TEXT("/")))
	{
		return FString();
	}
	return Base + TEXT("/blazium/token");
}

bool FBlaziumWebBackend::AllowedAudience(const FString& Audience)
{
	return Audience == TEXT("sapi") || Audience == TEXT("lobby");
}

FString FBlaziumWebBackend::AudienceFrom(const FString& ParamsJson)
{
	TSharedPtr<FJsonObject> Object;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ParamsJson);
	if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
	{
		return FString();
	}
	const TSharedPtr<FJsonValue>* Found = Object->Values.Find(TEXT("audience"));
	if (Found == nullptr || !Found->IsValid() || (*Found)->Type != EJson::String)
	{
		return FString();
	}
	return (*Found)->AsString().TrimStartAndEnd().ToLower();
}

void FBlaziumWebBackend::SetApplicationId(const FString& ApplicationId)
{
	StoredAppId = ApplicationId.TrimStartAndEnd();
}

FString FBlaziumWebBackend::EffectiveAppId() const
{
	const FString Set = SanitizeAppId(StoredAppId);
	if (!Set.IsEmpty())
	{
		return Set;
	}
	return ApplicationIdFromHost(ReadHostName());
}

#if WITH_DEV_AUTOMATION_TESTS
TFunction<void(const FString&, const FString&, int32)> FBlaziumWebBackend::TestHost;
TFunction<int32(int32)> FBlaziumWebBackend::TestErrorsStore;
#endif

bool FBlaziumWebBackend::HasHost() const
{
#if WITH_DEV_AUTOMATION_TESTS
	if (TestHost)
	{
		return true;
	}
#endif
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	return BlaziumWeb_HasHost() != 0;
#else
	return false;
#endif
}

int32 FBlaziumWebBackend::StoreErrorsRefused(int32 Value)
{
#if WITH_DEV_AUTOMATION_TESTS
	if (TestErrorsStore)
	{
		return TestErrorsStore(Value);
	}
#endif
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	return BlaziumWeb_ErrorsRefused(Value);
#else
	return Value == 1 ? 1 : 0;
#endif
}

void FBlaziumWebBackend::RefuseErrors(bool bRefused)
{
	ErrorsRefused = bRefused;
	StoreErrorsRefused(bRefused ? 1 : 0);
}

FString FBlaziumWebBackend::ReadOrigin() const
{
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	return TakeCString(BlaziumWeb_Origin());
#else
	return FString();
#endif
}

FString FBlaziumWebBackend::ReadHostName() const
{
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	return TakeCString(BlaziumWeb_HostName());
#else
	return FString();
#endif
}

FString FBlaziumWebBackend::PostToken(const FString& Url, const FString& Audience) const
{
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	const FTCHARToUTF8 UrlUtf8(*Url);
	const FTCHARToUTF8 AudienceUtf8(*Audience);
	return TakeCString(BlaziumWeb_PostToken(UrlUtf8.Get(), AudienceUtf8.Get()));
#else
	(void)Url;
	(void)Audience;
	return FString();
#endif
}

FString FBlaziumWebBackend::RequestToken(const FString& Audience)
{
	const FBlaziumWebRouteRow* Route = FindRoute(TEXT("RequestToken"));
	if (Route == nullptr || Route->Kind != EBlaziumWebRoute::Token)
	{
		return Fail(TEXT("BAD_REQUEST"), TEXT("unknown method"));
	}
	const FString Want = Audience.TrimStartAndEnd().ToLower();
	if (!AllowedAudience(Want))
	{
		return Fail(TEXT("bad_audience"), TEXT("audience must be sapi or lobby"));
	}
	const int64 Now = FDateTime::UtcNow().ToUnixTimestamp();
	if (const FWebToken* Held = Tokens.Find(Want))
	{
		if (!Held->Token.IsEmpty() && Now < Held->Until)
		{
			return FString::Printf(TEXT("{\"ok\":true,\"token\":\"%s\",\"expires_in\":%d}"), *EscapeJson(Held->Token), Held->ExpiresIn);
		}
	}
	const FString Url = TokenUrl(ReadOrigin(), EffectiveAppId());
	if (Url.IsEmpty())
	{
		return Fail(TEXT("NO_HOST"), TEXT("the play origin is not https"));
	}
	TSharedPtr<FJsonObject> Object;
	const FString Raw = PostToken(Url, Want);
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Raw);
	if (Raw.IsEmpty() || !FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
	{
		return Fail(TEXT("NO_HOST"), TEXT("the play origin is not https"));
	}
	FString Token;
	if (const TSharedPtr<FJsonValue>* Found = Object->Values.Find(TEXT("token")))
	{
		if (Found->IsValid() && (*Found)->Type == EJson::String)
		{
			Token = (*Found)->AsString();
		}
	}
	if (Token.IsEmpty())
	{
		if (Raw.Contains(TEXT("\"ok\":false")) && Raw.Contains(TEXT("\"code\"")))
		{
			return Raw;
		}
		FString Code;
		if (const TSharedPtr<FJsonValue>* CodeValue = Object->Values.Find(TEXT("code")))
		{
			if (CodeValue->IsValid() && (*CodeValue)->Type == EJson::String)
			{
				Code = (*CodeValue)->AsString();
			}
		}
		const TSharedPtr<FJsonObject>* Err = nullptr;
		if (Code.IsEmpty() && Object->TryGetObjectField(TEXT("error"), Err) && Err != nullptr && Err->IsValid())
		{
			if (const TSharedPtr<FJsonValue>* Nested = (*Err)->Values.Find(TEXT("code")))
			{
				if (Nested->IsValid() && (*Nested)->Type == EJson::String)
				{
					Code = (*Nested)->AsString();
				}
			}
		}
		if (Code.IsEmpty())
		{
			Code = TEXT("NO_HOST");
		}
		return Fail(Code, TEXT("the token was refused"));
	}
	int32 Expires = 600;
	if (const TSharedPtr<FJsonValue>* Exp = Object->Values.Find(TEXT("expires_in")))
	{
		if (Exp->IsValid() && (*Exp)->Type == EJson::Number)
		{
			Expires = static_cast<int32>((*Exp)->AsNumber());
		}
	}
	if (Expires < 0)
	{
		Expires = 0;
	}
	const int32 Margin = Expires > 120 ? 60 : Expires / 2;
	FWebToken Entry;
	Entry.Token = Token;
	Entry.ExpiresIn = Expires;
	Entry.Until = Now + FMath::Max(0, Expires - Margin);
	Tokens.Add(Want, Entry);
	return FString::Printf(TEXT("{\"ok\":true,\"token\":\"%s\",\"expires_in\":%d}"), *EscapeJson(Token), Expires);
}

void FBlaziumWebBackend::ForgetTokens()
{
	Tokens.Empty();
	Replies.Empty();
	InFlight.Empty();
	++Epoch;
	if (Epoch <= 0)
	{
		Epoch = 1;
	}
}

FString FBlaziumWebBackend::CallAsync(const FString& Method, const FString& Params, const FString& Key, TFunction<void(const FString&)> UserDone)
{
	if (!Key.IsEmpty())
	{
		InFlight.Add(Key);
	}
	const TSharedPtr<FGate, ESPMode::ThreadSafe> Gate = MakeShareable(new FGate());
	const int32 Id = NextId++;
	if (NextId <= 0)
	{
		NextId = 1;
	}
	const int32 Seen = Epoch;
	FPendingCall Slot;
	Slot.Id = Id;
	Slot.Run = [Gate, UserDone = MoveTemp(UserDone), Key, Seen, this](const FString& Reply) mutable
	{
		auto Apply = [Gate, UserDone, Key, Seen, Reply, this]() mutable
		{
			if (!Key.IsEmpty())
			{
				InFlight.Remove(Key);
			}
			if (Gate->bInside)
			{
				Gate->bDone = true;
				Gate->Reply = Reply;
			}
			else if (!Key.IsEmpty() && Seen == Epoch && !Reply.IsEmpty() && !Reply.Contains(TEXT("\"NO_HOST\"")) && !Reply.Contains(TEXT("\"TIMEOUT\"")))
			{
				Replies.Add(Key, Reply);
			}
			if (UserDone)
			{
				UserDone(Reply);
			}
		};
		if (IsInGameThread())
		{
			Apply();
		}
		else
		{
			AsyncTask(ENamedThreads::GameThread, Apply);
		}
	};
	Pending.Add(MoveTemp(Slot));

#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	// A page host has no native client session to keep the subsystem ticking.
	if (Method == TEXT("lobby.chat"))
	{
		bListeningForChat = true;
	}
	const FTCHARToUTF8 MethodUtf8(*Method);
	const FTCHARToUTF8 ParamsUtf8(*Params);
	BlaziumWeb_GodotCallAsync(MethodUtf8.Get(), ParamsUtf8.Get(), Id);
#else
#if WITH_DEV_AUTOMATION_TESTS
	if (TestHost)
	{
		TestHost(Method, Params, Id);
	}
	else
#endif
	Complete(Id, Fail(TEXT("NO_HOST"), TEXT("window.Blazium is not available")));
#endif
	Gate->bInside = false;
	if (Gate->bDone)
	{
		return Gate->Reply;
	}
	return FString();
}

FString FBlaziumWebBackend::BeginCall(const TCHAR* Godot, const FString& Params)
{
	if (Godot == nullptr || Godot[0] == TEXT('\0'))
	{
		return Fail(TEXT("BAD_REQUEST"), TEXT("unknown method"));
	}
	if (!HasHost())
	{
		return Fail(TEXT("NO_HOST"), TEXT("window.Blazium is not available"));
	}
	// A bug report may carry a picture. Keep its hash as the key, not the megabytes.
	const FString Call = Params.Len() > 4096 ? FMD5::HashBytes(reinterpret_cast<const uint8*>(*Params), Params.Len() * sizeof(TCHAR)) : Params;
	const FString Key = FString::FromInt(Epoch) + TEXT("\n") + Godot + TEXT("\n") + Call;
	if (const FString* Cached = Replies.Find(Key))
	{
		const FString Out = *Cached;
		Replies.Remove(Key);
		return Out;
	}
	if (InFlight.Contains(Key))
	{
		return Fail(TEXT("TIMEOUT"), TEXT("the host did not answer"));
	}
	const FString Sync = CallAsync(FString(Godot), Params, Key, TFunction<void(const FString&)>());
	if (!Sync.IsEmpty())
	{
		return Sync;
	}
	return Fail(TEXT("TIMEOUT"), TEXT("the host did not answer"));
}

void FBlaziumWebBackend::CallMapped(const FString& ApiName, const FString& ParamsJson, TFunction<void(const FString&)> Done)
{
	const FBlaziumWebRouteRow* Route = FindRoute(ApiName);
	if (Route == nullptr || Route->Kind != EBlaziumWebRoute::Call || Route->GodotCall == nullptr || Route->GodotCall[0] == TEXT('\0'))
	{
		Done(Fail(TEXT("NOT_SUPPORTED"), ApiName + TEXT(" is not supported on the web")));
		return;
	}
	if (!HasHost())
	{
		Done(Fail(TEXT("NO_HOST"), TEXT("window.Blazium is not available")));
		return;
	}
	const FString Params = ParamsJson.IsEmpty() ? FString(TEXT("{}")) : ParamsJson;
	CallAsync(FString(Route->GodotCall), Params, FString(), MoveTemp(Done));
}

void FBlaziumWebBackend::Complete(int32 RequestId, const FString& Reply)
{
	for (int32 Index = 0; Index < Pending.Num(); ++Index)
	{
		if (Pending[Index].Id != RequestId)
		{
			continue;
		}
		TFunction<void(const FString&)> Run = MoveTemp(Pending[Index].Run);
		Pending.RemoveAt(Index);
		if (Run)
		{
			Run(Reply);
		}
		return;
	}
}

static FString CondensedJson(const TSharedRef<FJsonObject>& Object)
{
	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Object, Writer);
	return Out;
}

static FString RandomId()
{
	return FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
}

FString FBlaziumWebBackend::FieldsUnsupported()
{
	return Fail(TEXT("NOT_SUPPORTED"), TEXT("event fields need the desktop library of SDK 2.4.0 or newer"));
}

FString FBlaziumWebBackend::RecordEvent(const FString& Name, const FString& FieldsJson)
{
	const TSharedRef<FJsonObject> Event = MakeShared<FJsonObject>();
	Event->SetStringField(TEXT("event"), Name);
	if (!FieldsJson.TrimStartAndEnd().IsEmpty())
	{
		TSharedPtr<FJsonObject> Fields;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(FieldsJson);
		if (!FJsonSerializer::Deserialize(Reader, Fields) || !Fields.IsValid())
		{
			return Fail(TEXT("BAD_REQUEST"), TEXT("fields must be a JSON object"));
		}
		Event->SetObjectField(TEXT("fields"), Fields);
	}
	return Send(TEXT("RecordEvent"), CondensedJson(Event));
}

FString FBlaziumWebBackend::Send(const TCHAR* ApiName, const FString& ParamsJson)
{
	const FBlaziumWebRouteRow* Route = FindRoute(ApiName);
	if (Route == nullptr || !HasHost())
	{
		return Fail(TEXT("NO_HOST"), TEXT("window.Blazium is not available"));
	}
	const FString Reply = CallAsync(FString(Route->GodotCall), ParamsJson, FString(), TFunction<void(const FString&)>());
	return Reply.IsEmpty() ? Fail(TEXT("TIMEOUT"), TEXT("the host did not answer")) : Reply;
}

FString FBlaziumWebBackend::TrackEvent(const FString& Name, const FString& FieldsJson)
{
	if (!ErrorsRefused.IsSet())
	{
		ErrorsRefused = StoreErrorsRefused(-1) == 1;
	}
	if (ErrorsRefused.GetValue() && Name == TEXT("error_event"))
	{
		return TEXT("{\"ok\":true,\"queued\":false,\"reason\":\"consent_required\"}");
	}
	TSharedPtr<FJsonObject> Fields = MakeShared<FJsonObject>();
	if (!FieldsJson.TrimStartAndEnd().IsEmpty() && (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FieldsJson), Fields) || !Fields.IsValid()))
	{
		return Fail(TEXT("BAD_REQUEST"), TEXT("fields must be a JSON object"));
	}
	const TSharedRef<FJsonObject> Event = MakeShared<FJsonObject>();
	Event->SetStringField(TEXT("name"), Name);
	Event->SetObjectField(TEXT("fields"), Fields);
	return Send(TEXT("TrackEvent"), CondensedJson(Event));
}

FString FBlaziumWebBackend::SetGlobalFields(const FString& FieldsJson)
{
	const FString Trimmed = FieldsJson.TrimStartAndEnd();
	const TSharedRef<FJsonObject> Params = MakeShared<FJsonObject>();
	if (Trimmed.IsEmpty() || Trimmed == TEXT("{}") || Trimmed == TEXT("null"))
	{
		Params->SetBoolField(TEXT("clear"), true);
	}
	else
	{
		TSharedPtr<FJsonObject> Fields;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Trimmed), Fields) || !Fields.IsValid())
		{
			return Fail(TEXT("BAD_REQUEST"), TEXT("fields must be a JSON object"));
		}
		Params->SetObjectField(TEXT("fields"), Fields);
	}
	return Send(TEXT("SetGlobalFields"), CondensedJson(Params));
}

FString FBlaziumWebSessions::SetUsageFromWindowV2(bool bUsage, const FString& Scene)
{
	const TSharedRef<FJsonObject> Params = MakeShared<FJsonObject>();
	Params->SetNumberField(TEXT("text_version"), 2);
	Params->SetBoolField(TEXT("usage"), bUsage);
	Params->SetStringField(TEXT("scene"), bUsage ? Scene : FString());
	return FBlaziumWebBackend::Get().Send(TEXT("SetUsageFromWindowV2"), CondensedJson(Params));
}

FString FBlaziumWebSessions::SetPlayScene(const FString& Scene)
{
	const TSharedRef<FJsonObject> Params = MakeShared<FJsonObject>();
	Params->SetStringField(TEXT("scene"), Scene);
	return FBlaziumWebBackend::Get().Send(TEXT("SetPlayScene"), CondensedJson(Params));
}

FString FBlaziumWebBackend::SetConsent(const FString& ChoicesJson)
{
	const FString Trimmed = ChoicesJson.TrimStartAndEnd();
	bool bUsage = Trimmed == TEXT("true");
	if (bUsage || Trimmed == TEXT("false"))
	{
		RefuseErrors(!bUsage);
	}
	else
	{
		TSharedPtr<FJsonObject> Choices;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Trimmed), Choices) || !Choices.IsValid())
		{
			return Fail(TEXT("BAD_REQUEST"), TEXT("choices must be true, false or a JSON object"));
		}
		for (const TCHAR* Key : { TEXT("errors"), TEXT("usage") })
		{
			if (Choices->HasField(Key) && !Choices->HasTypedField<EJson::Boolean>(Key))
			{
				return Fail(TEXT("BAD_REQUEST"), TEXT("consent choices must be booleans"));
			}
		}
		if (Choices->HasField(TEXT("errors")))
		{
			RefuseErrors(!Choices->GetBoolField(TEXT("errors")));
		}
		if (!Choices->HasField(TEXT("usage")))
		{
			return TEXT("{\"ok\":true}");
		}
		bUsage = Choices->GetBoolField(TEXT("usage"));
	}
	return Send(TEXT("SetConsent"), bUsage ? TEXT("{\"analytics\":true}") : TEXT("{\"analytics\":false}"));
}

FString FBlaziumWebBackend::RecordStandardEvents(const FString& BuildId)
{
	const FString Build = BuildId.TrimStartAndEnd();
	if (Build.IsEmpty())
	{
		return Fail(TEXT("BAD_REQUEST"), TEXT("build_id is required"));
	}
	if (LaunchEventId.IsEmpty())
	{
		LaunchRequestId = RandomId();
		LaunchEventId = RandomId();
		LaunchSessionId = RandomId();
		LaunchTime = FDateTime::UtcNow().ToUnixTimestamp();
	}
	// The page accepts launch events only as an anonymous partial batch.
	const TSharedRef<FJsonObject> Start = MakeShared<FJsonObject>();
	Start->SetStringField(TEXT("event"), TEXT("session_start"));
	Start->SetStringField(TEXT("build_id"), Build);
	Start->SetStringField(TEXT("event_id"), LaunchEventId);
	Start->SetStringField(TEXT("session_id"), LaunchSessionId);
	Start->SetNumberField(TEXT("client_time"), static_cast<double>(LaunchTime));
	TArray<TSharedPtr<FJsonValue>> Events;
	Events.Add(MakeShared<FJsonValueObject>(Start));
	const TSharedRef<FJsonObject> Batch = MakeShared<FJsonObject>();
	Batch->SetBoolField(TEXT("launch_batch"), true);
	Batch->SetBoolField(TEXT("partial"), true);
	Batch->SetStringField(TEXT("request_id"), LaunchRequestId);
	Batch->SetStringField(TEXT("build_id"), Build);
	Batch->SetArrayField(TEXT("events"), Events);
	return Dispatch(TEXT("RecordStandardEvents"), CondensedJson(Batch));
}

FString FBlaziumWebBackend::Dispatch(const FString& ApiName, const FString& ParamsJson)
{
	const FBlaziumWebRouteRow* Route = FindRoute(ApiName);
	if (Route == nullptr)
	{
		return Fail(TEXT("BAD_REQUEST"), TEXT("unknown method"));
	}
	const FString Params = ParamsJson.IsEmpty() ? FString(TEXT("{}")) : ParamsJson;
	switch (Route->Kind)
	{
	case EBlaziumWebRoute::Unsupported:
		return Fail(TEXT("NOT_SUPPORTED"), FString(Route->ApiName) + TEXT(" is not supported"));
	case EBlaziumWebRoute::Local:
		if (ApiName == TEXT("ForgetTokens"))
		{
			ForgetTokens();
		}
		return TEXT("{\"ok\":true}");
	case EBlaziumWebRoute::Token:
		return RequestToken(AudienceFrom(Params));
	case EBlaziumWebRoute::Call:
		// Each player action is a new send, even if the previous reply is still pending.
		if (ApiName == TEXT("SendChat") || ApiName == TEXT("SendAction") || ApiName == TEXT("StartGame")
			|| ApiName == TEXT("SetReady") || ApiName == TEXT("Kick"))
		{
			return Send(Route->ApiName, Params);
		}
		return BeginCall(Route->GodotCall, Params);
	default:
		return Fail(TEXT("BAD_REQUEST"), TEXT("unknown method"));
	}
}
