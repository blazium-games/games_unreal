#include "BlaziumApi.h"
#include "BlaziumEventSender.h"
#include "BlaziumMetricSender.h"
#include "BlaziumMetrics.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#include <cmath>
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumMetricsTest, "Blazium.Metrics",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
using FEvents = FBlaziumEventSender;
using FMetrics = FBlaziumMetrics;

const TCHAR* const MetricsTaken = TEXT("{\"ok\":true,\"count\":3,\"inserted\":3,\"rejected\":[]}");

// The game's own metrics, with a made-up service and clock.
struct FMetricTest
{
	explicit FMetricTest(FAutomationTestBase& InTest)
		: Test(InTest)
		, Now(FEvents::Now)
		, Running(FEvents::Running)
		, bWithoutLibrary(FEvents::bWithoutLibrary)
		, Current(FEvents::Current)
		, Folder(FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("BlaziumMetrics-") + FGuid::NewGuid().ToString()))
	{
		FEvents::Now = [this]() { return Clock; };
		FEvents::Running = [this]() { return Uptime; };
		FEvents::Current.Reset();
	}

	~FMetricTest()
	{
		Metrics.Reset();
		FEvents::Now = Now;
		FEvents::Running = Running;
		FEvents::bWithoutLibrary = bWithoutLibrary;
		FEvents::Current = Current;
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
	}

	void Fresh(bool bAgreed, const TCHAR* Build = TEXT("build-1"), bool bKeep = false)
	{
		Metrics.Reset();
		if (!bKeep)
		{
			IFileManager::Get().Delete(*Saved(), false, true, true);
		}
		Sent.Empty();
		Replies.Empty();
		Log.Empty();
		Uptime = 100;
		FBlaziumMetricSender::FOptions Options;
		Options.Game = TEXT("game-1");
		Options.Build = Build;
		Options.Folder = Folder;
		Options.ApiBase = TEXT("https://api.test");
		Options.Os = TEXT("windows");
		Options.Arch = TEXT("x86_64");
		Options.Transport = Transport();
		Options.Warn = [this](const FString& Line) { Log.Add(Line); };
		Metrics.Start(MoveTemp(Options));
		if (bAgreed)
		{
			Metrics.Consent(TEXT("{\"performance\":true}"), TEXT("{\"ok\":true}"));
		}
	}

	FEvents::FTransport Transport()
	{
		return [this](const FEvents::FRequest& Request, TFunction<void(const FEvents::FReply&)> Done)
		{
			Sent.Add(Request);
			FEvents::FReply Reply;
			if (Replies.Num() > 0)
			{
				Reply = Replies[0];
				Replies.RemoveAt(0);
			}
			Done(Reply);
		};
	}

	void Reply(int32 Status, const TCHAR* Body, const TCHAR* RetryAfter = TEXT(""))
	{
		Replies.Add({ Status, Body, RetryAfter });
	}

	void Later(int32 Seconds = 300)
	{
		Uptime += Seconds;
		Clock += Seconds;
		Metrics.Tick();
	}

	FString Saved() const { return FPaths::Combine(Folder, TEXT("blazium-metrics.txt")); }
	bool HasFile() const { return FPaths::FileExists(Saved()); }
	void Check(bool bOk, const FString& What) { Test.TestTrue(What, bOk); }

	void Buckets()
	{
		const auto Bucket = &FBlaziumMetricSender::Bucket;
		Check(Bucket(0) == 0 && Bucket(1) == 80 && Bucket(12) == 109 && Bucket(21) == 116 && Bucket(2e12) == 401, TEXT("buckets"));
		for (int32 Index = 1; Index <= 400; ++Index)
		{
			const double Bound = std::exp2((Index - 80) / 8.0);
			if (Bucket(Bound) != Index || Bucket(Bound * 1.0001) != Index + 1)
			{
				Check(false, FString::Printf(TEXT("bound of bucket %d"), Index));
			}
		}
	}

	void Windows()
	{
		Fresh(true);
		Reply(202, MetricsTaken);
		Metrics.SetScene(TEXT("Arena"));
		Check(FMetrics::SetAttributes(TEXT("{\"difficulty\":\"hard\",\"level\":1}")), TEXT("attributes for every value"));
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Check(FMetrics::Count(TEXT("shots"), 2, TEXT("count"), TEXT("{ \"level\" : 7 }")), TEXT("count"));
		}
		FMetrics::Gauge(TEXT("enemies"), -4);
		FMetrics::Gauge(TEXT("enemies"), 10.5);
		for (const double Value : { 12.0, 15.0, 18.0, 21.0 })
		{
			FMetrics::Distribution(TEXT("load_time"), Value, TEXT("ms"));
		}
		Later(299);
		Check(Sent.Num() == 0, TEXT("added up for 5 minutes"));
		Later(1);
		Check(Sent.Num() == 1, TEXT("one request"));
		if (Sent.Num() != 1)
		{
			return;
		}
		const FEvents::FRequest& Request = Sent[0];
		Check(Request.Url == TEXT("https://api.test/public/metrics") && Request.Verb == TEXT("POST") && Request.Headers[TEXT("X-App-Id")] == TEXT("game-1") && Request.Headers[TEXT("X-Build-Id")] == TEXT("build-1"), TEXT("address and headers"));
		Check(Request.Body.StartsWith(TEXT("{\"os\":\"windows\",\"arch\":\"x86_64\",\"channel\":\"stable\",\"windows\":[{\"id\":\"")), TEXT("head: ") + Request.Body);
		const FString Time = FString::Printf(TEXT(",\"start\":%lld,\"end\":%lld"), Clock - 300, Clock);
		Check(Request.Body.Contains(TEXT("\"name\":\"shots\",\"type\":\"counter\",\"unit\":\"count\",\"scene\":\"Arena\",\"attributes\":{\"difficulty\":\"hard\",\"level\":7}") + Time + TEXT(",\"count\":3,\"sum\":6,\"min\":2,\"max\":2}")), TEXT("counter: ") + Request.Body);
		Check(Request.Body.Contains(TEXT("\"attributes\":{\"difficulty\":\"hard\",\"level\":1}") + Time + TEXT(",\"count\":2,\"sum\":6.5,\"min\":-4,\"max\":10.5}")), TEXT("gauge"));
		Check(Request.Body.Contains(TEXT(",\"count\":4,\"sum\":66,\"min\":12,\"max\":21,\"buckets\":[[109,1],[112,1],[114,1],[116,1]]}")), TEXT("distribution"));
		const FString File = FPlatformMisc::GetEnvironmentVariable(TEXT("BLAZIUM_METRICS_OUT")); // one request for a check against the service
		if (!File.IsEmpty())
		{
			FFileHelper::SaveStringToFile(Request.Body, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		Later();
		Check(Sent.Num() == 1 && !HasFile(), TEXT("nothing more to send"));
	}

	void Refused()
	{
		Fresh(true);
		Check(!FMetrics::Count(TEXT("Shots")) && !FMetrics::Count(TEXT("a\n")) && !FMetrics::Count(FString()), TEXT("name"));
		Check(!FMetrics::Gauge(TEXT("a"), 1, TEXT("")) && !FMetrics::Gauge(TEXT("a"), std::numeric_limits<double>::quiet_NaN()) && !FMetrics::Gauge(TEXT("a"), -std::numeric_limits<double>::infinity()), TEXT("unit and value"));
		Check(!FMetrics::Count(TEXT("a"), -1) && !FMetrics::Distribution(TEXT("a"), -1, TEXT("ms")), TEXT("below zero"));
		for (const TCHAR* Bad : { TEXT("[]"), TEXT("{\"Bad Key\":1}"), TEXT("{\"k\":[]}"), TEXT("{\"k\":null}"), TEXT("{\"k\":abc}"), TEXT("{\"k\":1"), TEXT("{\"a\":1,\"b\":1,\"c\":1,\"d\":1,\"e\":1,\"f\":1,\"g\":1,\"h\":1,\"i\":1}") })
		{
			Check(!FMetrics::Gauge(TEXT("a"), 1, TEXT("count"), Bad), FString(TEXT("attributes ")) + Bad);
		}
		Check(FMetrics::Gauge(TEXT("a"), 1) && !FMetrics::Count(TEXT("a")) && !FMetrics::Gauge(TEXT("a"), 1, TEXT("ms")), TEXT("a metric keeps its kind and unit"));
		const int32 Lines = Log.Num();
		FMetrics::Count(TEXT("Shots"));
		Check(Lines > 0 && Log.Num() == Lines && Log[0].Contains(TEXT("Shots")), TEXT("each reason is said once"));
		Check(FMetrics::Gauge(TEXT("b"), 1, TEXT("count"), TEXT("{\"k\":\"a \\\"b\\\"\\tc\"}")), TEXT("text with marks"));
		Check(FMetrics::Gauge(TEXT("c"), 1, TEXT("count"), TEXT("{\"k\":\"w1\"}")) && FMetrics::Gauge(TEXT("c"), 1, TEXT("count"), TEXT("{\"k\":\"W1\"}")), TEXT("large and small letters"));
		Later();
		Check(Sent.Num() == 1 && Sent[0].Body.Contains(TEXT("{\"k\":\"a \\\"b\\\"\\u0009c\"}")), TEXT("text is written again"));
		Check(Sent.Num() == 1 && Sent[0].Body.Contains(TEXT("{\"k\":\"w1\"}"), ESearchCase::CaseSensitive) && Sent[0].Body.Contains(TEXT("{\"k\":\"W1\"}"), ESearchCase::CaseSensitive), TEXT("two values, not one"));
	}

	void Consent()
	{
		Metrics.Reset();
		Check(!FMetrics::Count(TEXT("a")), TEXT("nothing before Enable"));
		Check(!Metrics.Start(FBlaziumMetricSender::FOptions()).StartsWith(TEXT("{\"ok\":true")), TEXT("ids are needed"));
		Fresh(false);
		Check(!FMetrics::Count(TEXT("a")), TEXT("nothing before the choice"));
		Metrics.Consent(TEXT("true"), TEXT("{\"ok\":true}"));
		Metrics.Consent(TEXT("{\"usage\":true}"), TEXT("{\"ok\":true}"));
		Metrics.Consent(TEXT("{\"performance\":true,\"x\":1}"), TEXT("{\"ok\":false,\"error\":{\"code\":\"BAD_REQUEST\"}}"));
		Metrics.Consent(TEXT("{\"performance\":\"true\"}"), TEXT("{\"ok\":true}"));
		Check(!FMetrics::Count(TEXT("a")), TEXT("only a clear yes to performance counts"));
		Metrics.Consent(TEXT("{\"performance\":true}"), TEXT("{\"ok\":true}"));
		Check(FMetrics::Count(TEXT("a")), TEXT("counted after the yes"));
		Metrics.Save();
		Check(HasFile(), TEXT("saved when the game closes"));
		Metrics.Consent(TEXT("false"), TEXT("{\"ok\":true}"));
		Check(!HasFile() && !FMetrics::Count(TEXT("a")), TEXT("a refusal deletes the file"));
		Metrics.Consent(TEXT("{\"performance\":true}"), TEXT("{\"ok\":true}"));
		Later();
		Check(Sent.Num() == 0, TEXT("and what waits"));
		FMetrics::Count(TEXT("a"));
		FMetrics::Disable();
		Check(!FMetrics::Count(TEXT("a")) && !Metrics.IsEnabled(), TEXT("Disable"));
	}

	void Retries()
	{
		Fresh(true);
		Reply(503, TEXT("{}"));
		Reply(200, TEXT("<html>sign in to the hotel</html>"));
		Reply(429, TEXT("{}"), TEXT("900"));
		Reply(202, MetricsTaken);
		FMetrics::Count(TEXT("a"));
		Later();
		Later(30);
		Check(Sent.Num() == 1, TEXT("it waits longer after a failure"));
		Later(30);
		Later(120);
		Check(Sent.Num() == 3, TEXT("sent again"));
		Later(899);
		Check(Sent.Num() == 3, TEXT("Retry-After is kept"));
		Later(1);
		Check(Sent.Num() == 4 && Sent[3].Body == Sent[0].Body, TEXT("the same windows again, so that they count once"));
		Later(3000);
		Check(Sent.Num() == 4, TEXT("and then no more"));

		Reply(400, TEXT("{\"error\":{\"message\":\"no\"}}"));
		FMetrics::Count(TEXT("a"));
		Later();
		Later();
		Check(Sent.Num() == 5 && Log.Num() == 1 && Log[0].Contains(TEXT("400: no")), TEXT("a refused request is dropped"));
		Reply(403, TEXT("{\"error\":{\"code\":4033}}"));
		FMetrics::Count(TEXT("a"));
		Later();
		Check(Sent.Num() == 6 && !FMetrics::Count(TEXT("a")) && !HasFile(), TEXT("a paused game stops the metrics"));
	}

	void Restart()
	{
		Fresh(true);
		FMetrics::Count(TEXT("a"));
		Metrics.Save();
		FString Text;
		FFileHelper::LoadFileToString(Text, *Saved());
		TArray<FString> Part;
		Text.ParseIntoArray(Part, TEXT("\t"), false);
		const FString Id = Part.Num() == 4 ? BlaziumEvents::Id(BlaziumEvents::Parse(Part[3]), TEXT("id")) : FString();
		Check(!Id.IsEmpty(), TEXT("one line with four parts"));
		Fresh(false, TEXT("build-2"), true);
		Later();
		Check(Sent.Num() == 0 && HasFile(), TEXT("the file waits for the choice"));
		Metrics.Consent(TEXT("{\"performance\":true}"), TEXT("{\"ok\":true}"));
		Reply(202, MetricsTaken);
		Reply(202, MetricsTaken);
		FMetrics::Count(TEXT("a"));
		Later();
		Later(1);
		Check(Sent.Num() == 2 && Sent[0].Headers[TEXT("X-Build-Id")] == TEXT("build-1") && Sent[0].Body.Contains(Id), TEXT("the windows of the last run go with their own build and id"));
		Check(Sent.Num() == 2 && Sent[1].Headers[TEXT("X-Build-Id")] == TEXT("build-2") && !Sent[1].Body.Contains(Id), TEXT("then those of this run"));

		FMetrics::Count(TEXT("a"));
		Metrics.Save();
		Clock += 8 * 24 * 3600;
		Fresh(true, TEXT("build-1"), true);
		Later();
		Check(Sent.Num() == 0, TEXT("windows older than 7 days are dropped"));
		FFileHelper::SaveStringToFile(TEXT("broken\nx\ty\tz\t{}\n"), *Saved());
		Fresh(true, TEXT("build-1"), true);
		FMetrics::Count(TEXT("a"));
		Later();
		Check(Sent.Num() == 1, TEXT("a broken file is ignored"));
	}

	void Limits()
	{
		Fresh(true);
		for (int32 Round = 0; Round < 8; ++Round)
		{
			for (int32 Index = 0; Index < 250; ++Index)
			{
				FMetrics::Gauge(TEXT("a"), Index, TEXT("count"), FString::Printf(TEXT("{\"n\":%d}"), Index));
			}
			Metrics.Save();
		}
		int32 Total = 0;
		for (int32 Index = 0; Index < 20; ++Index)
		{
			Reply(202, MetricsTaken);
			Later(Index == 0 ? 300 : 1);
		}
		for (const FEvents::FRequest& Request : Sent)
		{
			TArray<FString> Parts;
			Request.Body.ParseIntoArray(Parts, TEXT("\"id\":"), false);
			Check(Parts.Num() - 1 <= FBlaziumMetricSender::MaxBatch && Request.Body.Len() < 512 * 1024, TEXT("size of a request"));
			Total += Parts.Num() - 1;
		}
		Check(Total == FBlaziumMetricSender::MaxWaiting, FString::Printf(TEXT("at most 1000 windows wait: %d"), Total));
	}

	TSharedRef<FEvents> Sender()
	{
		FEvents::FOptions Options;
		Options.Game = TEXT("game-1");
		Options.Build = TEXT("build-1");
		Options.Folder = Folder;
		Options.ApiBase = TEXT("https://api.test");
		Options.Transport = [](const FEvents::FRequest&, TFunction<void(const FEvents::FReply&)>) {};
		Options.Warn = [](const FString&) {};
		return MakeShared<FEvents>(MoveTemp(Options));
	}

	// The game asks once, with SetConsent.
	void Facade()
	{
		FEvents::bWithoutLibrary = true;
		Fresh(false);
		FEvents::Current = Sender();
		Check(!FMetrics::Count(TEXT("a")), TEXT("the plugin asks for consent"));
		FBlaziumApi::Get().SetConsent(TEXT("{\"performance\":true}"));
		Check(FMetrics::Count(TEXT("a")), TEXT("SetConsent allows the metrics"));
		FMetrics::Flush();
		Check(Sent.Num() == 1 && !Sent[0].Body.Contains(TEXT("install_id")), TEXT("without an id when the player refused usage"));

		Fresh(false); // the next start on the same device
		FEvents::Current = Sender();
		Check(FMetrics::Count(TEXT("a")), TEXT("the saved choice counts at the next start"));
		FBlaziumApi::Get().SetConsent(TEXT("{\"performance\":true,\"usage\":true}"));
		FMetrics::Flush();
		Check(Sent.Num() == 1 && Sent[0].Body.Contains(TEXT("\"install_id\":\"") + FEvents::Current->GetInstallId() + TEXT("\"")), TEXT("the id of the installation with a yes to usage"));
		FMetrics::Count(TEXT("a"));
		Metrics.Save();
		Check(HasFile(), TEXT("something waits"));
		FBlaziumApi::Get().DeleteMyData();
		Check(!HasFile(), TEXT("DeleteMyData deletes what waits"));
	}

	FAutomationTestBase& Test;
	FBlaziumMetricSender& Metrics = FBlaziumMetricSender::Get();
	TFunction<int64()> Now;
	TFunction<double()> Running;
	bool bWithoutLibrary;
	TSharedPtr<FEvents> Current;
	FString Folder;
	int64 Clock = 1798070400;
	double Uptime = 100;
	TArray<FEvents::FRequest> Sent;
	TArray<FEvents::FReply> Replies;
	TArray<FString> Log;
};
}

bool FBlaziumMetricsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	FMetricTest Test(*this);
	Test.Buckets();
	Test.Windows();
	Test.Refused();
	Test.Consent();
	Test.Retries();
	Test.Restart();
	Test.Limits();
	Test.Facade();
	return !HasAnyErrors();
}

#endif
