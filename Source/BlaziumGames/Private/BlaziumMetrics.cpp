#include "BlaziumMetrics.h"

#include "BlaziumEventSender.h"
#include "BlaziumMetricSender.h"
#include "BlaziumTestMode.h"
#include "BlaziumWebBackend.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

#include <cmath>

DEFINE_LOG_CATEGORY_STATIC(LogBlaziumMetrics, Log, All);

namespace BlaziumMetrics
{
constexpr int32 MaxWindowSeconds = 3600;
constexpr int64 MaxAge = 7 * 24 * 3600;
constexpr int32 MaxAttributes = 8;
constexpr int32 MaxBatchCharacters = 120 * 1024; // at most 4 bytes for each, and the service reads 512 KiB
constexpr double MaxValue = 1e15;
constexpr int64 MaxSamples = 1000000000;
constexpr int32 RetrySeconds = 30;

bool Lower(TCHAR C) { return C >= TEXT('a') && C <= TEXT('z'); }
bool Digit(TCHAR C) { return C >= TEXT('0') && C <= TEXT('9'); }

bool Fits(const FString& Text, int32 Longest, bool bLetterFirst, const TCHAR* Extra)
{
	if (Text.IsEmpty() || Text.Len() > Longest || (bLetterFirst && !Lower(Text[0])))
	{
		return false;
	}
	for (const TCHAR C : Text)
	{
		if (!Lower(C) && !Digit(C) && FCString::Strchr(Extra, C) == nullptr)
		{
			return false;
		}
	}
	return true;
}

FString Quote(const FString& Text)
{
	FString Out = TEXT("\"");
	for (const TCHAR C : FBlaziumWebBackend::EscapeJson(Text))
	{
		if (C < 32) // a tab would also break a line of the file
		{
			Out += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(C));
		}
		else
		{
			Out.AppendChar(C);
		}
	}
	return Out + TEXT("\"");
}

FString Number(double Value)
{
	return FString::Printf(TEXT("%.17g"), Value);
}

// Empty when the attributes are fine.
FString Read(const FString& AttributesJson, TMap<FString, FString>& Labels)
{
	const FString Raw = AttributesJson.TrimStartAndEnd();
	if (Raw.IsEmpty() || Raw == TEXT("null"))
	{
		return FString();
	}
	const TSharedPtr<FJsonObject> Object = BlaziumEvents::Parse(Raw);
	if (!Object.IsValid())
	{
		return TEXT("attributes must be a JSON object");
	}
	for (const auto& Field : Object->Values)
	{
		const FString Key(Field.Key);
		if (!Fits(Key, 32, true, TEXT("_")))
		{
			return TEXT("an attribute name starts with a letter and has only a-z, 0-9 and _");
		}
		const EJson Type = Field.Value.IsValid() ? Field.Value->Type : EJson::None;
		if (Type == EJson::String)
		{
			Labels.Add(Key, Quote(Field.Value->AsString()));
		}
		else if (Type == EJson::Boolean)
		{
			Labels.Add(Key, Field.Value->AsBool() ? TEXT("true") : TEXT("false"));
		}
		else if (Type == EJson::Number && std::isfinite(Field.Value->AsNumber()))
		{
			Labels.Add(Key, Number(Field.Value->AsNumber()));
		}
		else
		{
			return TEXT("an attribute is text, a number, true or false");
		}
	}
	return FString();
}
}

FString FBlaziumMetrics::Enable(const FString& GameUid, const FString& BuildId)
{
#if BLAZIUM_WEB
	return BlaziumEvents::Fail(TEXT("NOT_SUPPORTED"), TEXT("metrics are not sent from a browser game"));
#else
	FBlaziumMetricSender::FOptions Options;
	Options.Game = (GameUid.IsEmpty() ? FBlaziumTestMode::GameUid : GameUid).TrimStartAndEnd();
	Options.Build = (BuildId.IsEmpty() ? FBlaziumTestMode::BuildId : BuildId).TrimStartAndEnd();
	Options.Folder = FPaths::ProjectSavedDir();
	Options.ApiBase = FBlaziumTestMode::ApiBase;
	for (const TPair<FString, FString>& Field : BlaziumEvents::Device())
	{
		if (Field.Key == TEXT("os"))
		{
			Options.Os = Field.Value;
		}
		else if (Field.Key == TEXT("arch"))
		{
			Options.Arch = Field.Value;
		}
	}
	Options.bEditor = GIsEditor;
	Options.bDebugBuild = !UE_BUILD_SHIPPING;
	Options.Transport = &BlaziumEvents::Http;
	Options.Warn = [](const FString& Line) { UE_LOG(LogBlaziumMetrics, Warning, TEXT("%s"), *Line); };
	return FBlaziumMetricSender::Get().Start(MoveTemp(Options));
#endif
}

void FBlaziumMetrics::Disable()
{
	FBlaziumMetricSender::Get().Disable();
}

bool FBlaziumMetrics::Count(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson)
{
	return FBlaziumMetricSender::Get().Add(Name, TEXT("counter"), Value, Unit, AttributesJson);
}

bool FBlaziumMetrics::Gauge(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson)
{
	return FBlaziumMetricSender::Get().Add(Name, TEXT("gauge"), Value, Unit, AttributesJson);
}

bool FBlaziumMetrics::Distribution(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson)
{
	return FBlaziumMetricSender::Get().Add(Name, TEXT("distribution"), Value, Unit, AttributesJson);
}

bool FBlaziumMetrics::SetAttributes(const FString& AttributesJson)
{
	return FBlaziumMetricSender::Get().SetAttributes(AttributesJson);
}

void FBlaziumMetrics::Flush()
{
	FBlaziumMetricSender::Get().Flush();
}

FBlaziumMetricSender& FBlaziumMetricSender::Get()
{
	static FBlaziumMetricSender Instance;
	return Instance;
}

FString FBlaziumMetricSender::Start(FOptions&& InOptions)
{
	if (InOptions.Game.IsEmpty() || InOptions.Build.IsEmpty())
	{
		return BlaziumEvents::Bad(TEXT("the game uid and the build id are needed"));
	}
	const FScopeLock Lock(&Gate);
	Options = MoveTemp(InOptions);
	Session = BlaziumEvents::NewId();
	WindowEnd = FBlaziumEventSender::Running() + WindowSeconds;
	bEnabled = true;
	if (bRefused)
	{
		Forget();
	}
	return TEXT("{\"ok\":true}");
}

void FBlaziumMetricSender::Reset()
{
	const FScopeLock Lock(&Gate);
	bEnabled = bLoaded = bAccepted = bRefused = bSavedYes = bSending = bHalted = false;
	Open.Empty();
	Waiting.Empty();
	Kinds.Empty();
	Warned.Empty();
	Shared.Empty();
	Scene.Empty();
	NextSend = 0;
	Failures = 0;
	++Run;
}

void FBlaziumMetricSender::Disable()
{
	const FScopeLock Lock(&Gate);
	Forget();
	bEnabled = false;
}

void FBlaziumMetricSender::SetScene(const FString& InScene)
{
	const FScopeLock Lock(&Gate);
	Scene = InScene;
}

void FBlaziumMetricSender::Consent(const FString& ChoicesJson, const FString& Answer)
{
	const FString Raw = ChoicesJson.TrimStartAndEnd();
	const TSharedPtr<FJsonObject> Choices = BlaziumEvents::Parse(Raw);
	bool bChoice = false;
	const bool bAsked = Raw == TEXT("false") || (Choices.IsValid() && Choices->HasTypedField(TEXT("performance"), EJson::Boolean) && Choices->TryGetBoolField(TEXT("performance"), bChoice));
	const FScopeLock Lock(&Gate);
	if (bAsked && !bChoice)
	{
		bRefused = true;
		bAccepted = false;
		Forget();
	}
	else if (bAsked && !Answer.Contains(TEXT("\"BAD_REQUEST\"")))
	{
		bAccepted = true;
		bRefused = false;
	}
}

void FBlaziumMetricSender::Forget()
{
	const FScopeLock Lock(&Gate);
	Open.Empty();
	Waiting.Empty();
	Delete();
}

// The choice of this run, or a yes from an earlier start where the plugin keeps it.
bool FBlaziumMetricSender::Allowed()
{
	if (IsInGameThread())
	{
		bSavedYes = FBlaziumEventSender::Current.IsValid() && FBlaziumEventSender::Current->PerformanceAccepted();
	}
	return !bRefused && !bHalted && (bAccepted || bSavedYes);
}

bool FBlaziumMetricSender::Add(const FString& Name, const TCHAR* Type, double Value, const FString& Unit, const FString& AttributesJson)
{
	const FScopeLock Lock(&Gate);
	if (!bEnabled || !Allowed())
	{
		return false;
	}
	const FString Kind = FString(Type) + TEXT(" in ") + Unit;
	const bool bGauge = FCString::Strcmp(Type, TEXT("gauge")) == 0;
	TMap<FString, FString> Labels = Shared;
	FString Problem;
	if (!BlaziumMetrics::Fits(Name, 64, true, TEXT("_.")))
	{
		Problem = TEXT("a name starts with a letter and has only a-z, 0-9, dots and _");
	}
	else if (!BlaziumMetrics::Fits(Unit, 24, false, TEXT("%/_")))
	{
		Problem = TEXT("a unit has 1 to 24 characters such as ms, bytes or count");
	}
	else if (!std::isfinite(Value) || FMath::Abs(Value) > BlaziumMetrics::MaxValue)
	{
		Problem = TEXT("the value is not an ordinary number");
	}
	else if (!bGauge && Value < 0)
	{
		Problem = TEXT("only Gauge takes a value below zero");
	}
	else if (const FString* Known = Kinds.Find(Name); Known != nullptr && *Known != Kind)
	{
		Problem = FString::Printf(TEXT("it is already a %s, so it cannot be a %s"), **Known, *Kind);
	}
	else
	{
		Problem = BlaziumMetrics::Read(AttributesJson, Labels);
	}
	if (Problem.IsEmpty() && Labels.Num() > BlaziumMetrics::MaxAttributes)
	{
		Problem = TEXT("there are more than 8 attributes");
	}
	if (!Problem.IsEmpty())
	{
		Warn(Name + TEXT(": ") + Problem);
		return false;
	}
	Labels.KeySort(TLess<FString>());
	FString Attributes;
	for (const TPair<FString, FString>& Label : Labels)
	{
		Attributes += (Attributes.IsEmpty() ? TEXT("\"") : TEXT(",\"")) + Label.Key + TEXT("\":") + Label.Value;
	}
	const FString About = FString::Printf(TEXT("\"name\":\"%s\",\"type\":\"%s\",\"unit\":\"%s\",\"scene\":%s,\"attributes\":{%s}"), *Name, Type, *Unit, *BlaziumMetrics::Quote(Scene), *Attributes);
	FSeries* Row = Open.Find(About);
	if (Row == nullptr)
	{
		if (Open.Num() >= MaxSeries)
		{
			Warn(Name + TEXT(": there are too many different attribute values, so some are left out"));
			return false;
		}
		Row = &Open.Add(About);
		Row->Head = About;
		Row->bDistribution = FCString::Strcmp(Type, TEXT("distribution")) == 0;
		Row->Start = FBlaziumEventSender::Now();
		Row->Min = Row->Max = Value;
	}
	Kinds.Add(Name, Kind);
	if (Row->Count >= BlaziumMetrics::MaxSamples || FMath::Abs(Row->Sum + Value) > BlaziumMetrics::MaxValue)
	{
		return false;
	}
	++Row->Count;
	Row->Sum += Value;
	Row->Min = FMath::Min(Row->Min, Value);
	Row->Max = FMath::Max(Row->Max, Value);
	if (Row->bDistribution)
	{
		++Row->Buckets.FindOrAdd(Bucket(Value));
	}
	return true;
}

bool FBlaziumMetricSender::SetAttributes(const FString& AttributesJson)
{
	TMap<FString, FString> Labels;
	FString Problem = BlaziumMetrics::Read(AttributesJson, Labels);
	if (Problem.IsEmpty() && Labels.Num() > BlaziumMetrics::MaxAttributes)
	{
		Problem = TEXT("there are more than 8 attributes");
	}
	const FScopeLock Lock(&Gate);
	if (!Problem.IsEmpty())
	{
		Warn(Problem);
		return false;
	}
	Shared = MoveTemp(Labels);
	return true;
}

// The service uses the same buckets for every game, so that windows can be added together.
int32 FBlaziumMetricSender::Bucket(double Value)
{
	if (Value <= std::exp2(-10.0))
	{
		return 0;
	}
	if (Value > std::exp2(40.0))
	{
		return 401;
	}
	const int32 Index = FMath::Clamp(static_cast<int32>(std::ceil(8 * std::log2(Value))) + 80, 1, 400);
	// The logarithm can round a value on a bound to the wrong side.
	if (Value <= std::exp2((Index - 81) / 8.0))
	{
		return Index - 1;
	}
	return Value > std::exp2((Index - 80) / 8.0) ? Index + 1 : Index;
}

// Says each problem once, because a value can come in every frame.
void FBlaziumMetricSender::Warn(const FString& Text)
{
	if (Options.Warn && Warned.Num() < 50 && !Warned.Contains(Text))
	{
		Warned.Add(Text);
		Options.Warn(FString::Printf(TEXT("Metric %s."), *Text));
	}
}

// Turns what was added up so far into windows that wait to be sent.
void FBlaziumMetricSender::Close()
{
	WindowEnd = FBlaziumEventSender::Running() + WindowSeconds;
	const int64 Now = FBlaziumEventSender::Now();
	for (TPair<FString, FSeries>& Entry : Open)
	{
		FSeries& Row = Entry.Value;
		if (Row.Count == 0)
		{
			continue;
		}
		FWindow Window;
		Window.Id = BlaziumEvents::NewId();
		Window.Build = Options.Build;
		Window.Saved = Now;
		// The clock can jump, and a computer can sleep.
		const int64 End = FMath::Max(Row.Start, FMath::Min(Now, Row.Start + BlaziumMetrics::MaxWindowSeconds));
		Window.Json = TEXT("{\"id\":\"") + Window.Id + TEXT("\",\"session_id\":\"") + Session + TEXT("\",") + Row.Head;
		Window.Json += FString::Printf(TEXT(",\"start\":%lld,\"end\":%lld,\"count\":%lld,\"sum\":%s,\"min\":%s,\"max\":%s"), Row.Start, End, Row.Count,
			*BlaziumMetrics::Number(Row.Sum), *BlaziumMetrics::Number(Row.Min), *BlaziumMetrics::Number(Row.Max));
		if (Row.bDistribution)
		{
			Row.Buckets.KeySort(TLess<int32>());
			FString Buckets;
			for (const TPair<int32, int64>& Part : Row.Buckets)
			{
				Buckets += FString::Printf(TEXT("%s[%d,%lld]"), Buckets.IsEmpty() ? TEXT("") : TEXT(","), Part.Key, Part.Value);
			}
			Window.Json += TEXT(",\"buckets\":[") + Buckets + TEXT("]");
		}
		Window.Json += TEXT("}");
		Waiting.Add(MoveTemp(Window));
	}
	Open.Empty();
	Trim();
}

void FBlaziumMetricSender::Trim()
{
	if (Waiting.Num() > MaxWaiting)
	{
		Waiting.RemoveAt(0, Waiting.Num() - MaxWaiting);
	}
}

void FBlaziumMetricSender::Tick(bool bNow)
{
	FBlaziumEventSender::FRequest Request;
	FBlaziumEventSender::FTransport Transport;
	TArray<FString> Ids;
	int32 ThisRun = 0;
	{
		const FScopeLock Lock(&Gate);
		if (!bEnabled || !Allowed())
		{
			return;
		}
		Load();
		const double Time = FBlaziumEventSender::Running();
		if (Time >= WindowEnd)
		{
			const bool bAny = Open.Num() > 0;
			Close();
			if (bAny)
			{
				Write();
			}
		}
		if (bSending || Waiting.Num() == 0 || (Time < NextSend && !(bNow && Failures == 0)))
		{
			return;
		}
		const FString Build = Waiting[0].Build;
		const TSharedPtr<FBlaziumEventSender> Sender = FBlaziumEventSender::Current;
		const FString Install = Sender.IsValid() ? Sender->GetInstallId() : FString();
		FString Body = FString::Printf(TEXT("{\"os\":%s,\"arch\":%s,\"channel\":\"stable\""), *BlaziumMetrics::Quote(Options.Os), *BlaziumMetrics::Quote(Options.Arch));
		Body += Options.bEditor ? TEXT(",\"editor\":true") : TEXT("");
		Body += Options.bDebugBuild ? TEXT(",\"debug_build\":true") : TEXT("");
		if (!Install.IsEmpty())
		{
			Body += TEXT(",\"install_id\":\"") + Install + TEXT("\"");
		}
		Body += TEXT(",\"windows\":[");
		for (const FWindow& Window : Waiting)
		{
			if (!Window.Build.Equals(Build, ESearchCase::CaseSensitive) || Ids.Num() >= MaxBatch || (Ids.Num() > 0 && Body.Len() + Window.Json.Len() > BlaziumMetrics::MaxBatchCharacters))
			{
				continue;
			}
			Body += (Ids.Num() > 0 ? TEXT(",") : TEXT("")) + Window.Json;
			Ids.Add(Window.Id);
		}
		Request.Url = Options.ApiBase + TEXT("/public/metrics");
		Request.Headers.Add(TEXT("Content-Type"), TEXT("application/json"));
		Request.Headers.Add(TEXT("X-App-Id"), Options.Game);
		Request.Headers.Add(TEXT("X-Build-Id"), Build);
		Request.Body = Body + TEXT("]}");
		Transport = Options.Transport;
		ThisRun = Run;
		bSending = true;
	}
	Transport(Request, [this, ThisRun, Ids](const FBlaziumEventSender::FReply& Reply) { Done(ThisRun, Ids, Reply); });
}

void FBlaziumMetricSender::Flush()
{
	{
		const FScopeLock Lock(&Gate);
		WindowEnd = 0;
	}
	Tick(true);
}

void FBlaziumMetricSender::Save()
{
	const FScopeLock Lock(&Gate);
	if (bEnabled && Allowed())
	{
		Load();
		Close();
		Write();
	}
}

void FBlaziumMetricSender::Done(int32 InRun, const TArray<FString>& Ids, const FBlaziumEventSender::FReply& Reply)
{
	const FScopeLock Lock(&Gate);
	if (InRun != Run)
	{
		return;
	}
	bSending = false;
	const TSharedPtr<FJsonObject> Answer = BlaziumEvents::Parse(Reply.Body);
	// The sign-in page of a hotel network also answers 200, but without a count.
	const bool bRead = Reply.Status >= 200 && Reply.Status < 300 && Answer.IsValid() && Answer->HasTypedField(TEXT("count"), EJson::Number);
	if (!bRead && (Reply.Status < 400 || Reply.Status == 408 || Reply.Status == 425 || Reply.Status == 429 || Reply.Status >= 500))
	{
		++Failures;
		const FString Asked = Reply.RetryAfter.TrimStartAndEnd();
		double Delay = Asked.IsNumeric() ? FCString::Atod(*Asked) : 0;
		if (Delay <= 0)
		{
			Delay = FMath::Min(1800, BlaziumMetrics::RetrySeconds << FMath::Min(Failures, 6));
		}
		NextSend = FBlaziumEventSender::Running() + FMath::Min(Delay, 24.0 * 3600);
		return;
	}
	Failures = 0;
	NextSend = FBlaziumEventSender::Running() + 1;
	// School projects, the sessions of children and paused games are never measured. Nothing more is sent in this run.
	if (Reply.Status == 403)
	{
		bHalted = true;
		Forget();
		return;
	}
	const TSet<FString> Sent(Ids);
	Waiting.RemoveAll([&Sent](const FWindow& Window) { return Sent.Contains(Window.Id); });
	Write();
	if (!bRead)
	{
		const TSharedPtr<FJsonObject>* Error = nullptr;
		const bool bNested = Answer.IsValid() && Answer->TryGetObjectField(TEXT("error"), Error);
		Warn(FString::Printf(TEXT("batch was refused with %d: %s"), Reply.Status, *BlaziumEvents::Text(bNested ? *Error : Answer, TEXT("message"))));
	}
}

// One line for each window: game, build, time and the window. They are read again only after the player's yes.
FString FBlaziumMetricSender::File() const
{
	return Options.Folder.IsEmpty() ? FString() : FPaths::Combine(Options.Folder, TEXT("blazium-metrics.txt"));
}

void FBlaziumMetricSender::Load()
{
	if (bLoaded)
	{
		return;
	}
	bLoaded = true;
	const FString Path = File();
	TArray<FString> Lines;
	if (Path.IsEmpty() || !FPaths::FileExists(Path) || !FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		return;
	}
	const int64 Oldest = FBlaziumEventSender::Now() - BlaziumMetrics::MaxAge;
	TArray<FWindow> Old;
	for (const FString& Line : Lines)
	{
		TArray<FString> Part;
		Line.ParseIntoArray(Part, TEXT("\t"), false);
		if (Part.Num() != 4 || !Part[0].Equals(Options.Game, ESearchCase::CaseSensitive) || Part[1].IsEmpty() || FCString::Atoi64(*Part[2]) <= Oldest)
		{
			continue;
		}
		FWindow Window;
		Window.Id = BlaziumEvents::Id(BlaziumEvents::Parse(Part[3]), TEXT("id"));
		if (Window.Id.IsEmpty())
		{
			continue;
		}
		Window.Build = Part[1];
		Window.Saved = FCString::Atoi64(*Part[2]);
		Window.Json = Part[3];
		Old.Add(MoveTemp(Window));
	}
	Waiting.Insert(Old, 0);
	Trim();
}

void FBlaziumMetricSender::Write()
{
	if (Waiting.Num() == 0)
	{
		Delete();
		return;
	}
	FString Text;
	for (const FWindow& Window : Waiting)
	{
		Text += FString::Printf(TEXT("%s\t%s\t%lld\t"), *Options.Game, *Window.Build, Window.Saved) + Window.Json + TEXT("\n");
	}
	// With a full disk the windows stay in memory.
	if (!File().IsEmpty())
	{
		FFileHelper::SaveStringToFile(Text, *File(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}

void FBlaziumMetricSender::Delete()
{
	const FString Path = File();
	if (!Path.IsEmpty() && FPaths::FileExists(Path) && !IFileManager::Get().Delete(*Path, false, true, true))
	{
		Warn(TEXT("file could not be deleted"));
	}
}
