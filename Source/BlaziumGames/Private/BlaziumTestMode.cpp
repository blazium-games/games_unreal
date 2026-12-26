#include "BlaziumTestMode.h"

#include "Dom/JsonObject.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/ConfigCacheIni.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogBlaziumTest, Log, All);

FString FBlaziumTestMode::GameUid;
FString FBlaziumTestMode::BuildId;
FString FBlaziumTestMode::ApiBase = TEXT("https://api.blazium.online/api/v1");

static FString TestSetting(const FString& Value, const TCHAR* Key, const TCHAR* Otherwise)
{
	FString Found = Value;
	for (const TCHAR* Name : { Key, Otherwise })
	{
		if (Found.TrimStartAndEnd().IsEmpty() && GConfig != nullptr)
		{
			GConfig->GetString(TEXT("BlaziumGames"), Name, Found, GGameIni);
		}
	}
	return Found.TrimStartAndEnd();
}

static void PrintTest(const FString& Line, bool bProblem)
{
	if (bProblem)
	{
		UE_LOG(LogBlaziumTest, Warning, TEXT("[Blazium test] %s"), *Line);
	}
	else
	{
		UE_LOG(LogBlaziumTest, Display, TEXT("[Blazium test] %s"), *Line);
	}
}

static TSharedPtr<FJsonObject> ParseTestObject(const FString& Json)
{
	TSharedPtr<FJsonObject> Object;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object);
	return Object;
}

bool FBlaziumTestMode::IsEnabled()
{
#if WITH_EDITOR
	bool bOn = true;
	if (GConfig != nullptr)
	{
		GConfig->GetBool(TEXT("BlaziumGames"), TEXT("TestMode"), bOn, GGameIni);
	}
	return bOn && GIsEditor;
#else
	return false;
#endif
}

FString FBlaziumTestMode::RequestBody(const FString& Name, const FString& FieldsJson)
{
	const FString Trimmed = FieldsJson.TrimStartAndEnd();
	const TSharedPtr<FJsonObject> Fields = Trimmed.IsEmpty() ? MakeShared<FJsonObject>() : ParseTestObject(Trimmed);
	if (!Fields.IsValid())
	{
		return FString();
	}
	const TSharedRef<FJsonObject> Event = MakeShared<FJsonObject>();
	Event->SetStringField(TEXT("event"), Name);
	Event->SetBoolField(TEXT("anonymous"), true);
	Event->SetObjectField(TEXT("properties"), Fields);
	const TSharedRef<FJsonObject> Batch = MakeShared<FJsonObject>();
	Batch->SetBoolField(TEXT("editor_test"), true);
	Batch->SetBoolField(TEXT("partial"), true);
	Batch->SetArrayField(TEXT("events"), { MakeShared<FJsonValueObject>(Event) });
	FString Body;
	FJsonSerializer::Serialize(Batch, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Body));
	return Body;
}

FString FBlaziumTestMode::Record(const FString& Name, const FString& FieldsJson, const FString& BuildIdOverride)
{
	if (!IsEnabled())
	{
		return FString();
	}
	const FString Game = TestSetting(GameUid, TEXT("TestGameUid"), TEXT("GameUid"));
	FString Build = BuildIdOverride.TrimStartAndEnd();
	if (Build.IsEmpty())
	{
		Build = TestSetting(BuildId, TEXT("TestBuildId"), TEXT("BuildId"));
	}
	if (Game.IsEmpty() || Build.IsEmpty())
	{
		static bool bExplained = false;
		if (!bExplained)
		{
			bExplained = true;
			PrintTest(TEXT("Test mode cannot check events yet. Set the game uid and the build id in Project Settings > Plugins > Blazium Games, or turn test mode off there."), true);
		}
		return FString();
	}
	const FString Body = RequestBody(Name, FieldsJson);
	if (Body.IsEmpty())
	{
		PrintTest(Name + TEXT(": refused. The fields must be a JSON object, such as {\"score\":1200}."), true);
		return TEXT("{\"ok\":false,\"error\":{\"code\":\"BAD_REQUEST\",\"message\":\"fields must be a JSON object\"}}");
	}
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(ApiBase + TEXT("/public/events"));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("X-App-Id"), Game);
	Request->SetHeader(TEXT("X-Build-Id"), Build);
	Request->SetContentAsString(Body);
	Request->OnProcessRequestComplete().BindLambda([Name](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		const bool bReached = bConnected && Response.IsValid();
		bool bProblem = false;
		for (const FString& Line : Explain(Name, bReached ? Response->GetResponseCode() : 0, bReached ? Response->GetContentAsString() : FString(), bProblem))
		{
			PrintTest(Line, bProblem);
		}
	});
	Request->ProcessRequest();
	return TEXT("{\"ok\":true,\"data\":{\"test\":true}}");
}

TArray<FString> FBlaziumTestMode::Explain(const FString& Name, int32 Status, const FString& Body, bool& bProblem)
{
	bProblem = true;
	if (Status == 0)
	{
		return { Name + TEXT(": not sent. The service could not be reached.") };
	}
	TArray<FString> Messages;
	const auto Add = [&Messages](const TSharedPtr<FJsonObject>& From)
	{
		FString Message;
		if (From.IsValid() && From->TryGetStringField(TEXT("message"), Message) && !Message.IsEmpty())
		{
			Messages.AddUnique(Message);
		}
	};
	const auto AddAll = [&Add](const TSharedPtr<FJsonObject>& From, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (From.IsValid() && From->TryGetArrayField(Key, Rows))
		{
			for (const TSharedPtr<FJsonValue>& Row : *Rows)
			{
				const TSharedPtr<FJsonObject>* Object = nullptr;
				if (Row.IsValid() && Row->TryGetObject(Object))
				{
					Add(*Object);
				}
			}
		}
	};
	const TSharedPtr<FJsonObject> Answer = ParseTestObject(Body);
	double Count = 0;
	if (Answer.IsValid())
	{
		Answer->TryGetNumberField(TEXT("count"), Count);
		const TSharedPtr<FJsonObject>* Error = nullptr;
		if (Answer->TryGetObjectField(TEXT("error"), Error))
		{
			Add(*Error);
		}
		AddAll(Answer, TEXT("rejected"));
		const TArray<TSharedPtr<FJsonValue>>* Results = nullptr;
		if (Answer->TryGetArrayField(TEXT("results"), Results))
		{
			for (const TSharedPtr<FJsonValue>& Row : *Results)
			{
				const TSharedPtr<FJsonObject>* Result = nullptr;
				if (Row.IsValid() && Row->TryGetObject(Result))
				{
					Add(*Result);
					AddAll(*Result, TEXT("warnings"));
				}
			}
		}
	}
	const bool bStored = Status == 202 && Count == 1;
	if (bStored && Messages.Num() == 0)
	{
		bProblem = false;
		return { Name + TEXT(": accepted.") };
	}
	if (Messages.Num() == 0)
	{
		Messages.Add(FString::Printf(TEXT("The service answered %d."), Status));
	}
	for (FString& Message : Messages)
	{
		Message = Name + (bStored ? TEXT(": accepted, but ") : TEXT(": refused. ")) + Message;
	}
	return Messages;
}
