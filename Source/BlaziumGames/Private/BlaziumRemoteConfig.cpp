#include "BlaziumRemoteConfig.h"

#include "BlaziumApi.h"
#include "BlaziumEventSender.h"
#include "BlaziumWebBackend.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FSimpleMulticastDelegate FBlaziumRemoteConfig::Updated;
TSharedPtr<FJsonObject> FBlaziumRemoteConfig::Values;
FString FBlaziumRemoteConfig::ValuesJson;
FString FBlaziumRemoteConfig::Version;
int32 FBlaziumRemoteConfig::Revision = 0;
double FBlaziumRemoteConfig::NextLook = 0;
bool FBlaziumRemoteConfig::bAsked = false;
bool FBlaziumRemoteConfig::bChanged = false;

FString FBlaziumRemoteConfig::Fetch()
{
	NextLook = 0;
#if BLAZIUM_WEB
	const TCHAR* Call = bAsked ? TEXT("RefreshRemoteConfig") : TEXT("FetchRemoteConfig");
	bAsked = true;
	FBlaziumWebBackend::Get().CallMapped(Call, TEXT("{}"), [](const FString& Reply) { Take(Reply); });
	return TEXT("{\"ok\":true,\"fetching\":true}");
#else
	bAsked = true;
	return FBlaziumApi::Get().FetchRemoteConfig();
#endif
}

FString FBlaziumRemoteConfig::GetString(const FString& Name, const FString& Fallback)
{
	const TSharedPtr<FJsonValue> Value = Find(Name);
	return Value.IsValid() && Value->Type == EJson::String ? Value->AsString() : Fallback;
}

double FBlaziumRemoteConfig::GetNumber(const FString& Name, double Fallback)
{
	const TSharedPtr<FJsonValue> Value = Find(Name);
	return Value.IsValid() && Value->Type == EJson::Number ? Value->AsNumber() : Fallback;
}

bool FBlaziumRemoteConfig::GetBool(const FString& Name, bool bFallback)
{
	const TSharedPtr<FJsonValue> Value = Find(Name);
	return Value.IsValid() && Value->Type == EJson::Boolean ? Value->AsBool() : bFallback;
}

FString FBlaziumRemoteConfig::GetJson(const FString& Name, const FString& Fallback)
{
	const TSharedPtr<FJsonValue> Value = Find(Name);
	if (!Value.IsValid() || (Value->Type != EJson::Object && Value->Type != EJson::Array))
	{
		return Fallback;
	}
	FString Json;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json);
	if (Value->Type == EJson::Object)
	{
		FJsonSerializer::Serialize(Value->AsObject().ToSharedRef(), Writer);
	}
	else
	{
		FJsonSerializer::Serialize(Value->AsArray(), Writer);
	}
	return Json;
}

FString FBlaziumRemoteConfig::GetVersion()
{
	if (Revision == 0)
	{
		Look();
	}
	return Version;
}

TSharedPtr<FJsonValue> FBlaziumRemoteConfig::Find(const FString& Name)
{
	if (Revision == 0)
	{
		Look(); // what an earlier start stored
	}
	return Values.IsValid() ? Values->TryGetField(Name) : nullptr;
}

void FBlaziumRemoteConfig::Tick()
{
	Look();
	if (bChanged)
	{
		bChanged = false;
		Updated.Broadcast();
	}
}

// Seldom is enough, because an answer comes every few minutes.
void FBlaziumRemoteConfig::Look()
{
	const double Now = FBlaziumEventSender::Running();
	if (Now < NextLook)
	{
		return;
	}
#if BLAZIUM_WEB
	NextLook = Now + 5;
	if (bAsked)
	{
		FBlaziumWebBackend::Get().CallMapped(TEXT("RemoteConfig"), TEXT("{}"), [](const FString& Reply) { Take(Reply); });
	}
#else
	NextLook = Now + 1;
	Take(FBlaziumApi::Get().RemoteConfig());
#endif
}

bool FBlaziumRemoteConfig::Take(const FString& Json)
{
	TSharedPtr<FJsonObject> Answer;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Answer) || !Answer.IsValid())
	{
		return false;
	}
	const TSharedPtr<FJsonObject>* Inside = nullptr;
	if (!Answer->HasField(TEXT("values")) && Answer->TryGetObjectField(TEXT("data"), Inside))
	{
		Answer = TSharedPtr<FJsonObject>(*Inside);
	}
	double Number = 1;
	const TSharedPtr<FJsonObject>* Fresh = nullptr;
	if (!Answer->TryGetObjectField(TEXT("values"), Fresh) || (Answer->TryGetNumberField(TEXT("revision"), Number) && Number < 1))
	{
		return false;
	}
	FString FreshVersion;
	Answer->TryGetStringField(TEXT("version"), FreshVersion);
	FString FreshJson;
	FJsonSerializer::Serialize(Fresh->ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&FreshJson));
	if (FreshJson != ValuesJson || FreshVersion != Version)
	{
		// A page that has no values yet answers with an empty version.
		bChanged = Revision > 0 || !FreshVersion.IsEmpty() || (*Fresh)->Values.Num() > 0;
		Values = *Fresh;
		ValuesJson = FreshJson;
		Version = FreshVersion;
	}
	if (!Version.IsEmpty() || (*Fresh)->Values.Num() > 0)
	{
		++Revision;
	}
	return true;
}

// Takes what is known now, at once. The next tick tells the game.
void FBlaziumRemoteConfig::LookAgain()
{
	NextLook = 0;
	if (Revision > 0)
	{
		Look();
	}
}

void FBlaziumRemoteConfig::Reset()
{
	Values.Reset();
	ValuesJson.Empty();
	Version.Empty();
	Revision = 0;
	NextLook = 0;
	bAsked = false;
	bChanged = false;
}
