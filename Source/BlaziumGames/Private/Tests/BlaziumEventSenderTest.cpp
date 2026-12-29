#include "BlaziumEventSender.h"

#include "BlaziumApi.h"
#include "BlaziumBlueprintLibrary.h"
#include "BlaziumRemoteConfig.h"
#include "BlaziumTestMode.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumEventSenderTest, "Blazium.EventSender",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
using FSender = FBlaziumEventSender;

// A real folder with a made-up service and clock.
struct FSenderTest
{
	explicit FSenderTest(FAutomationTestBase& InTest)
		: Test(InTest)
		, Now(FSender::Now)
		, Running(FSender::Running)
		, Room(FSender::MaxQueueBytes)
		, bWithoutLibrary(FSender::bWithoutLibrary)
		, Current(FSender::Current)
		, Folder(FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("BlaziumSender-") + FGuid::NewGuid().ToString()))
	{
		FSender::Now = [this]() { return Clock; };
		FSender::Running = [this]() { return Uptime; };
	}

	~FSenderTest()
	{
		FSender::Now = Now;
		FSender::Running = Running;
		FSender::MaxQueueBytes = Room;
		FSender::bWithoutLibrary = bWithoutLibrary;
		FSender::Current = Current;
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
	}

	// The next start of the game on the same device.
	TSharedRef<FSender> Start(bool bRequireConsent = true)
	{
		Sent.Empty();
		Replies.Empty();
		FSender::FOptions Options;
		Options.Game = TEXT("game-1");
		Options.Build = TEXT("build-1");
		Options.Folder = Folder;
		Options.ApiBase = TEXT("https://api.test");
		Options.bRequireConsent = bRequireConsent;
		for (const TCHAR* const* Field : { Device[0], Device[1], Device[2], Device[3], Device[4], Device[5] })
		{
			Options.Device.Emplace(Field[0], Field[1]);
		}
		Options.Transport = [this](const FSender::FRequest& Request, TFunction<void(const FSender::FReply&)> Done)
		{
			Sent.Add(Request);
			if (Replies.Num() > 0)
			{
				const FSender::FReply Reply = Replies[0];
				Replies.RemoveAt(0);
				Done(Reply);
			}
		};
		Options.Warn = [this](const FString& Line) { Warnings.Add(Line); };
		Options.Player = [this]() { return SignedIn; };
		Options.Token = [this](TFunction<void(const FString&)> Done)
		{
			++TokensAsked;
			if (bHoldToken)
			{
				Held = Done;
			}
			else
			{
				Done(Token);
			}
		};
		return MakeShared<FSender>(MoveTemp(Options));
	}

	TSharedRef<FSender> Fresh(bool bAgreed = true)
	{
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		Warnings.Empty();
		Clock = 1798070400;
		Uptime = 100;
		const TSharedRef<FSender> Sender = Start();
		if (bAgreed)
		{
			Sender->SetConsent(TEXT("{\"usage\":true,\"errors\":true}"));
		}
		return Sender;
	}

	void Reply(int32 Status, const TCHAR* Body = TEXT("{\"ok\":true,\"count\":1,\"rejected\":[]}"), const TCHAR* RetryAfter = TEXT(""))
	{
		Replies.Add({ Status, Body, RetryAfter });
	}

	FString File(const TCHAR* Name) const { return FPaths::Combine(Folder, TEXT("blazium-events"), TEXT("game-1"), Name); }

	FString Files() const
	{
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *File(TEXT("*")), true, false);
		Names.Sort();
		return FString::Join(Names, TEXT(","));
	}

	static int32 Count(const FSender::FRequest& Request)
	{
		TArray<FString> Parts;
		Request.Body.ParseIntoArray(Parts, TEXT("\"event_id\""), false);
		return Parts.Num() - 1;
	}

	static FString Id(const FSender::FRequest& Request)
	{
		const FString Key = TEXT("\"event_id\":\"");
		const int32 At = Request.Body.Find(Key, ESearchCase::CaseSensitive);
		return At < 0 ? FString() : Request.Body.Mid(At + Key.Len(), 32);
	}

	void Check(bool bOk, const FString& What) { Test.TestTrue(What, bOk); }

	// The sign-in of the player.
	FString SignedIn;
	FString Token;
	int32 TokensAsked = 0;
	bool bHoldToken = false;
	TFunction<void(const FString&)> Held;

	void Consent();
	void Event();
	void Refused();
	void Sessions();
	void SessionConsent();
	void Retries();
	void BadEvents();
	void FullFile();
	void Deletion();
	void Calls();
	void RemoteConfig();
	void RemoteConfigOfAGroup();

	static constexpr const TCHAR* Device[6][2] = { { TEXT("app_version"), TEXT("1.2.0") }, { TEXT("platform"), TEXT("android") }, { TEXT("os"), TEXT("android") },
		{ TEXT("arch"), TEXT("arm64") }, { TEXT("channel"), TEXT("stable") }, { TEXT("sdk_name"), TEXT("unreal-sdk") } };

	FAutomationTestBase& Test;
	TFunction<int64()> Now;
	TFunction<double()> Running;
	int32 Room;
	bool bWithoutLibrary;
	TSharedPtr<FSender> Current;
	FString Folder;
	int64 Clock = 0;
	double Uptime = 0;
	TArray<FSender::FRequest> Sent;
	TArray<FSender::FReply> Replies;
	TArray<FString> Warnings;
};

bool Has(const FString& Text, const TCHAR* Part)
{
	return Text.Contains(Part, ESearchCase::CaseSensitive);
}

void FSenderTest::Consent()
{
	TSharedPtr<FSender> Sender = Fresh(false);
	Sender->StartSession();
	const FString Answer = Sender->Record(TEXT("level_start"), TEXT("{\"level\":\"w1\"}"));
	Uptime += 60;
	Sender->Tick();
	Sender->Flush();
	Sender->Pause();
	Check(Has(Answer, TEXT("consent_required")) && Sent.Num() == 0 && !FPaths::DirectoryExists(Folder) && Sender->GetInstallId().IsEmpty(), TEXT("nothing is stored or sent before the choice"));
	Check(Has(Sender->SetConsent(TEXT("{\"everything\":true}")), TEXT("BAD_REQUEST")) && Has(Sender->SetConsent(TEXT("[]")), TEXT("BAD_REQUEST"))
		&& Has(Sender->SetConsent(TEXT("{\"usage\":1}")), TEXT("BAD_REQUEST")) && !FPaths::DirectoryExists(Folder), TEXT("an unknown choice is refused"));

	Check(Has(Sender->SetConsent(TEXT("{\"usage\":true}")), TEXT("\"has_install_id\":true")) && Sender->GetInstallId().Len() == 32, TEXT("the install id comes with the choice"));
	Check(Has(Sender->Record(TEXT("error_event"), TEXT("{\"severity\":\"error\",\"message\":\"x\"}")), TEXT("consent_required")), TEXT("what was not asked is not allowed"));
	Check(Sender->Waiting() == 2, TEXT("the session that waited starts"));
	const FString Id = Sender->GetInstallId();
	Sender = Start();
	Check(Sender->GetInstallId() == Id && Sender->Waiting() == 2, TEXT("choice, id and waiting events survive a restart"));

	Sender->SetConsent(TEXT("false"));
	Check(Sender->Waiting() == 0 && Sender->GetInstallId().IsEmpty() && Has(Sender->Record(TEXT("level_1"), TEXT("")), TEXT("consent_required")), TEXT("a refusal deletes them"));
	Check(Files() == TEXT("consent.json"), TEXT("only the choice is left: ") + Files());
	Sender = Start(false);
	Check(Has(Sender->Record(TEXT("level_1"), TEXT("")), TEXT("consent_required")), TEXT("a refusal holds without the setting too"));

	// A partial choice on disk does not grant the missing permissions.
	Check(FFileHelper::SaveStringToFile(TEXT("{\"usage\":false}"), *File(TEXT("consent.json"))), TEXT("save usage alone"));
	Sender = Start();
	Check(!Sender->PerformanceAccepted() && Has(Sender->Record(TEXT("error_event"), TEXT("{\"severity\":\"error\",\"message\":\"x\"}")),
		TEXT("consent_required")), TEXT("a partial saved refusal cannot grant other choices"));

	// Updating usage alone returns the reporting choices restored at startup.
	for (const TCHAR* Value : { TEXT("\"true\""), TEXT("1"), TEXT("null"), TEXT("false"), TEXT("true") })
	{
		const FString Saved = FString::Printf(TEXT("{\"crashes\":%s,\"errors\":%s,\"performance\":%s}"), Value, Value, Value);
		Check(FFileHelper::SaveStringToFile(Saved, *File(TEXT("consent.json"))), TEXT("save reporting choices"));
		Sender = Start();
		const bool bGranted = FString(Value) == TEXT("true");
		Check(Sender->PerformanceAccepted() == bGranted, TEXT("only a boolean grants performance"));
		const FString Restored = Sender->SetConsent(TEXT("{\"usage\":false}"));
		Check(Has(Restored, bGranted ? TEXT("\"crashes\":true") : TEXT("\"crashes\":false")), TEXT("restore crash choice"));
		Check(Has(Restored, bGranted ? TEXT("\"errors\":true") : TEXT("\"errors\":false")), TEXT("restore error choice"));
	}

	Check(FFileHelper::SaveStringToFile(TEXT("{\"errors\":true,\"performance\":1}"), *File(TEXT("consent.json"))), TEXT("save mixed choices"));
	Sender = Start();
	const FString Mixed = Sender->SetConsent(TEXT("{\"usage\":false}"));
	Check(Has(Mixed, TEXT("\"errors\":true")) && Has(Mixed, TEXT("\"crashes\":false")) && !Sender->PerformanceAccepted(),
		TEXT("a valid choice survives missing and malformed neighbors"));

	Fresh(false);
	Sender = Start(false);
	Check(Has(Sender->Record(TEXT("level_1"), TEXT("")), TEXT("\"queued\":true")), TEXT("without the setting events go before a choice"));
	Sender = Start();
	Check(Sender->Waiting() == 0 && Files().IsEmpty(), TEXT("and are deleted when the setting is turned on"));
}

void FSenderTest::Event()
{
	TSharedPtr<FSender> Sender = Fresh();
	Sender->Record(TEXT("level_start"), TEXT("{\"level\":\"w1-3\"}"));
	Sender->Record(TEXT("level_start"), TEXT("{\"level\":\"w1-3\"}"));
	Sender = Start();
	Sender->SetGlobalFields(TEXT("{\"difficulty\":\"hard\",\"score\":9}"));
	Sender->SetPlayerGroup(TEXT("team"), TEXT("red\t"));
	Sender->Record(TEXT("level_complete"), TEXT("{ \"level\" : \"w1-3\", \"score\":120, \"part\":0.1, \"install_id\":\"mine\", \"note\":\"a \\\"b\\\", \u00e9\" }"));
	Reply(202);
	Clock += 7;
	Sender->Flush();
	const FSender::FRequest Request = Sent[0];
	Check(Request.Url == TEXT("https://api.test/public/events") && Request.Headers.FindRef(TEXT("X-App-Id")) == TEXT("game-1") && Request.Headers.FindRef(TEXT("X-Build-Id")) == TEXT("build-1"), TEXT("the request names game and build"));
	Check(Request.Body.StartsWith(TEXT("{\"os\":\"android\",\"arch\":\"arm64\",\"channel\":\"stable\",\"sent_at\":1798070407,\"partial\":true,\"events\":["), ESearchCase::CaseSensitive), TEXT("the batch: ") + Request.Body);
	const FString Last = Request.Body.Mid(Request.Body.Find(TEXT("{\"event\""), ESearchCase::CaseSensitive, ESearchDir::FromEnd));
	Check(Has(Last, TEXT("\"event\":\"level_complete\"")) && Has(Last, TEXT("\"client_time\":1798070400,")) && Has(Last, *(TEXT("\"install_id\":\"") + Sender->GetInstallId())) && !Has(Last, TEXT("mine")), TEXT("the envelope cannot be replaced: ") + Last);
	Check(Has(Last, TEXT("\"score\":120")) && !Has(Last, TEXT("\"score\":9")) && Has(Last, TEXT("\"difficulty\":\"hard\"")) && Has(Last, TEXT("\"team\":\"red\\t\"")), TEXT("own fields win over global fields: ") + Last);
	Check(Has(Last, TEXT("\"attempt\":2")) && Has(Last, TEXT("\"note\":\"a \\\"b\\\", \u00e9\"")), TEXT("attempts are counted between runs"));
	Check(Sender->Waiting() == 0 && !FPaths::FileExists(File(TEXT("events.jsonl"))), TEXT("an accepted batch is gone"));
}

void FSenderTest::Refused()
{
	const TSharedRef<FSender> Sender = Fresh();
	const TCHAR* const Bad[][2] = {
		{ TEXT("Level"), TEXT("") }, { TEXT("level_1"), TEXT("[1]") }, { TEXT("level_1"), TEXT("{\"a\":b}") }, { TEXT("level_1"), TEXT("{a:1}") },
		{ TEXT("level_start"), TEXT("") }, { TEXT("currency_earned"), TEXT("{\"currency\":\"gold\",\"amount\":0}") }, { TEXT("currency_spent"), TEXT("{\"currency\":\"gold\",\"amount\":\"5\"}") },
		{ TEXT("purchase"), TEXT("{\"currency\":\"usd\",\"amount\":1,\"item_id\":\"a\"}") }, { TEXT("purchase"), TEXT("{\"currency\":\"USD\",\"amount\":4.99,\"item_id\":\"a\"}") },
		{ TEXT("ad_event"), TEXT("{\"action\":\"seen\",\"ad_type\":\"video\"}") }, { TEXT("error_event"), TEXT("{\"severity\":\"bad\",\"message\":\"x\"}") } };
	for (const TCHAR* const* Event : Bad)
	{
		Check(Has(Sender->Record(Event[0], Event[1]), TEXT("BAD_REQUEST")), FString(TEXT("refused here: ")) + Event[0] + TEXT(" ") + Event[1]);
	}
	Check(Has(Sender->Record(TEXT("level_1"), TEXT("{\"text\":\"") + FString::ChrN(4100, TEXT('x')) + TEXT("\"}")), TEXT("TOO_LARGE")), TEXT("an event above 4 KiB is refused"));
	FString Fields = TEXT("{\"f\":1");
	for (int32 Index = 0; Index < 25; ++Index)
	{
		Fields += FString::Printf(TEXT(",\"f%d\":1"), Index);
	}
	Check(Has(Sender->Record(TEXT("level_1"), Fields + TEXT("}")), TEXT("BAD_REQUEST")), TEXT("too many fields are refused, not cut off"));
	Check(Sender->Waiting() == 0, TEXT("nothing of it waits"));
	Check(Has(Sender->Record(TEXT("purchase"), TEXT("{\"currency\":\"USD\",\"amount\":499,\"item_id\":\"sword\"}")), TEXT("\"queued\":true")), TEXT("a right purchase waits"));
}

void FSenderTest::SessionConsent()
{
	using FNodes = UBlaziumBlueprintLibrary;
	const FString Words = FNodes::GetPlaySessionConsentText();
	const TCHAR* Agreed = TEXT("\"sessions_agreed\":true");
	FSender::bWithoutLibrary = true;
	FSender::Current = Fresh(false);
	FNodes::StartSession();
	Check(Has(FNodes::SetPlaySessionConsent(TEXT("older prompt"), true), TEXT("BAD_REQUEST")), TEXT("a different prompt cannot grant consent"));
	Check(Has(FNodes::SetConsent(TEXT("{\"usage\":true,\"consent_text\":2}")), TEXT("BAD_REQUEST")), TEXT("plain consent cannot pass a text number"));
	Check(Sent.Num() == 0 && FSender::Current->Waiting() == 0, TEXT("no choice, no events"));
	FNodes::SetConsent(TEXT("true"));
	FSender::Current->Record(TEXT("level_1"), TEXT("{\"sessions_agreed\":true,\"agreed_v2\":true}"));
	const FString Legacy = BlaziumEvents::Id(BlaziumEvents::Parse(FNodes::StartSession()), TEXT("session_id"));
	Clock += 5;
	Check(Has(FNodes::SetPlaySessionConsent(Words, true), TEXT("\"consent_text\":2")), TEXT("the displayed prompt is saved by number"));
	const FString AgreedId = BlaziumEvents::Id(BlaziumEvents::Parse(FNodes::StartSession()), TEXT("session_id"));
	Check(Legacy.Len() == 32 && AgreedId.Len() == 32 && AgreedId != Legacy, TEXT("a new yes starts a different run"));
	FNodes::SetPlaySessionConsent(Words, true);
	FSender::Current->SetScene(TEXT("Canyon"));
	Clock += 10;
	FNodes::EndSession();
	FSender::Current = Start();
	Reply(202);
	Reply(202);
	FNodes::FlushEvents();
	Check(Sent.Num() == 2 && Has(Sent[0].Body, *Legacy) && !Has(Sent[0].Body, *AgreedId) && !Has(Sent[0].Body, TEXT("sessions_agreed"))
		&& Has(Sent[0].Body, TEXT("\"seconds\":5")) && !Has(Sent[0].Body, TEXT("agreed_v2")), TEXT("legacy events end in their own batch after a restart"));
	Check(Sent.Num() == 2 && Has(Sent[1].Body, *AgreedId) && !Has(Sent[1].Body, *Legacy) && Has(Sent[1].Body, Agreed)
		&& Count(Sent[1]) == 2 && Has(Sent[1].Body, TEXT("\"seconds\":10")) && Has(Sent[1].Body, TEXT("Canyon")) && !Has(Sent[1].Body, TEXT("agreed_v2")),
		TEXT("one agreed session with duration and level, no local mark"));

	FNodes::StartSession();
	FSender::Current->SetScene(TEXT("Mountain"));
	Reply(202);
	FNodes::FlushEvents();
	Uptime += 59;
	FSender::Current->Tick();
	Check(Sent.Num() == 3 && Has(Sent[2].Body, Agreed), TEXT("remember the choice, wait for 60 seconds"));
	Uptime += 1;
	Reply(503);
	FSender::Current->Tick();
	Check(Sent.Num() == 4 && Has(Sent[3].Body, TEXT("session_alive")) && Has(Sent[3].Body, TEXT("Mountain")) && Has(Sent[3].Body, Agreed)
		&& !Has(Sent[3].Body, TEXT("install_id")) && !Has(Sent[3].Body, TEXT("errors")) && !FPaths::FileExists(File(TEXT("events.jsonl"))),
		TEXT("a failed sign of life stays off disk and carries no installation or error count"));
	Uptime += 10;
	FSender::Current->Tick();
	Check(Sent.Num() == 4, TEXT("a failed sign of life is not retried"));
	FSender::Current->Pause();
	Uptime += 60;
	FSender::Current->Tick();
	Check(Sent.Num() == 4, TEXT("no background heartbeat"));
	FSender::Current->Resume();
	FNodes::SetConsent(TEXT("{\"errors\":true}"));
	FSender::Current->Record(TEXT("error_event"), TEXT("{\"severity\":\"error\",\"message\":\"example\"}"));
	Reply(202);
	Reply(202);
	FSender::Current->Tick();
	Check(Sent.Num() == 6 && Has(Sent[5].Body, TEXT("\"errors\":1")), TEXT("an independent error choice takes effect"));
	FNodes::SetPlaySessionConsent(Words, false);
	Uptime += 120;
	FSender::Current->Tick();
	Check(Sent.Num() == 6 && FSender::Current->GetInstallId().IsEmpty(), TEXT("a refusal stops session traffic"));

	FSender::Current = Fresh();
	FNodes::StartSession();
	FFileHelper::SaveStringToFile(TEXT("{\"usage\":true,\"consent_text\":1}"), *File(TEXT("consent.json")));
	FSender::Current = Start();
	FSender::Current->StartSession();
	Uptime += 60;
	Reply(202);
	FSender::Current->Tick();
	Check(Sent.Num() == 1 && !Has(Sent[0].Body, Agreed) && !Has(Sent[0].Body, TEXT("recovered")), TEXT("an older text cannot agree to records"));
	FSender::Current->Record(TEXT("level_1"), FString());
	FSender::Current = Start();
	FNodes::SetPlaySessionConsent(Words, true);
	FNodes::StartSession();
	Reply(202);
	Reply(202);
	FNodes::FlushEvents();
	Check(Sent.Num() == 2 && !Has(Sent[0].Body, Agreed) && Has(Sent[1].Body, Agreed) && !Has(Sent[1].Body, TEXT("recovered")),
		TEXT("a new approval never recovers an unapproved run"));
	FSender::Current->Record(TEXT("level_1"), FString());
	FFileHelper::SaveStringToFile(TEXT("{\"usage\":false,\"errors\":true,\"consent_text\":2}"), *File(TEXT("consent.json")));
	FSender::Current = Start();
	FNodes::FlushEvents();
	Check(Sent.Num() == 0 && FSender::Current->Waiting() == 0, TEXT("a saved refusal takes priority over any interrupted queue cleanup"));
	FSender::Current.Reset();
	FSender::bWithoutLibrary = bWithoutLibrary;
}

void FSenderTest::Sessions()
{
	TSharedPtr<FSender> Sender = Fresh();
	Sender->SetPlaySessionConsent(true);
	Sender->StartSession();
	Check(Has(Sender->StartSession(), TEXT("already_active")) && Sender->Waiting() == 2, TEXT("a session starts once, with boot_ok"));
	Clock += 600;
	Uptime += 600;
	Reply(202);
	Sender->Pause();
	Check(Sent.Num() == 1 && Sender->Waiting() == 0, TEXT("leaving the app sends what waits"));
	Clock += 1799;
	Sender->Resume();
	Check(Sender->Waiting() == 0, TEXT("a short break keeps the session"));
	Sender->Pause();
	Clock += 1800;
	Sender->Resume();
	Reply(202);
	Sender->Flush();
	FString Body = Sent[1].Body;
	Check(Has(Body, TEXT("\"seconds\":2399")) && Has(Body, TEXT("\"ending\":\"clean\"")) && Has(Body, TEXT("\"session_count\":2")), TEXT("a long break ends it when the app was left: ") + Body);

	Clock += 90;
	Uptime += 60;
	Sender->Tick();
	Sender = Start();
	Clock += 5000;
	Sender->StartSession();
	Reply(202);
	Sender->Flush();
	Body = Sent[0].Body;
	Check(Has(Body, TEXT("\"seconds\":90")) && Has(Body, TEXT("\"ending\":\"recovered\"")) && Has(Body, TEXT("\"total_playtime_seconds\":2489")) && Has(Body, TEXT("\"session_count\":3")), TEXT("a killed game ends its session at the next start: ") + Body);
	Clock += 5;
	Check(Has(Sender->EndSession(), TEXT("\"queued\":true")) && Has(Sender->EndSession(), TEXT("no_session")), TEXT("a session ends once"));
	Sender = Start();
	Sender->StartSession();
	Check(Sender->Waiting() == 3, TEXT("and is not ended again after a restart"));
}

void FSenderTest::Retries()
{
	TSharedPtr<FSender> Sender = Fresh();
	Sender->Record(TEXT("level_1"), TEXT(""));
	Sender->Tick();
	Check(Sent.Num() == 0, TEXT("one event waits for others"));
	Uptime += 30;
	Reply(0, TEXT(""));
	Sender->Tick();
	Sender->Tick();
	Check(Sent.Num() == 1 && Sender->Waiting() == 1, TEXT("without network it stays and waits"));
	Uptime += 3;
	Reply(200, TEXT("<html>Welcome to our hotel</html>"));
	Sender->Flush();
	Check(Sent.Num() == 2 && Sender->Waiting() == 1, TEXT("a sign-in page of a network is no answer"));
	Uptime += 6;
	Reply(429, TEXT("{}"), TEXT("120"));
	Sender->Flush();
	Uptime += 119;
	Sender->Flush();
	Sender->Tick();
	Check(Sent.Num() == 3, TEXT("it waits as long as the service asks"));
	Uptime += 1;
	Reply(202, TEXT("{\"ok\":true,\"count\":0,\"rejected\":[{\"index\":0,\"code\":4158,\"message\":\"unknown event\"}]}"));
	Sender->Flush();
	Check(Sent.Num() == 4 && Id(Sent[0]) == Id(Sent[3]) && Sender->Waiting() == 0 && Warnings.Contains(TEXT("unknown event")), TEXT("the same event goes again, and a refusal is said"));

	for (int32 Index = 0; Index < 120; ++Index)
	{
		Sender->Record(TEXT("level_1"), TEXT(""));
	}
	Reply(202);
	Reply(202);
	Sender->Tick();
	Check(Sent.Num() == 6 && Count(Sent[4]) == 100 && Count(Sent[5]) == 20, TEXT("50 events go at once, 100 in a request"));

	Sender->Record(TEXT("level_1"), TEXT(""));
	Check(Start()->Waiting() == 1, TEXT("it is on disk"));
	FFileHelper::SaveStringToFile(TEXT("{\"event\":\"level_2\",\"ev"), *File(TEXT("events.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	Check(Start()->Waiting() == 1, TEXT("half a line is left out"));
	Clock += 7 * 24 * 3600 + 1;
	Check(Start()->Waiting() == 0, TEXT("after 7 days it is deleted"));
}

void FSenderTest::BadEvents()
{
	const TSharedRef<FSender> Sender = Fresh();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Sender->Record(FString::Printf(TEXT("level_%d"), Index), TEXT(""));
	}
	// 4 refused, 2 accepted, 2 refused, 1 accepted, then the wrong one alone.
	const TCHAR* const No = TEXT("{\"error\":{\"code\":4000,\"message\":\"no\"}}");
	Reply(400, No);
	Reply(202);
	Reply(400, No);
	Reply(202);
	Reply(400, No);
	Sender->Flush();
	Check(Sent.Num() == 5 && Sender->Waiting() == 0 && Warnings.Num() == 1 && Warnings[0].StartsWith(TEXT("level_3 was refused")), TEXT("one wrong event does not take the others with it"));

	Sender->Record(TEXT("level_1"), TEXT(""));
	Reply(403, TEXT("{\"success\":false,\"error\":{\"code\":4030,\"message\":\"Unknown build id for this app\"}}"));
	Sender->Flush();
	Uptime += 1000;
	Sender->Tick();
	Check(Sent.Num() == 6 && Sender->Waiting() == 1 && Has(Sender->Flush(), TEXT("Unknown build id")), TEXT("an unknown build stops sending"));
}

void FSenderTest::FullFile()
{
	const TSharedRef<FSender> Sender = Fresh();
	FSender::MaxQueueBytes = 20000;
	Sender->Record(TEXT("purchase"), TEXT("{\"currency\":\"USD\",\"amount\":499,\"item_id\":\"sword\"}"));
	Sender->Record(TEXT("level_start"), TEXT("{\"level\":\"w1\"}"));
	for (int32 Index = 0; Index < 200; ++Index)
	{
		Sender->Record(TEXT("custom"), TEXT(""));
	}
	FString Text;
	FFileHelper::LoadFileToString(Text, *File(TEXT("events.jsonl")));
	Check(Text.Len() <= 20000 && Has(Text, TEXT("\"purchase\"")) && Has(Text, TEXT("\"level_start\"")) && Start()->Waiting() == Sender->Waiting(), TEXT("a full file loses its oldest own events first"));
	FSender::MaxQueueBytes = Room;
}

void FSenderTest::Deletion()
{
	TSharedPtr<FSender> Sender = Fresh();
	Sender->StartSession();
	FString Id = Sender->GetInstallId();
	Reply(0, TEXT(""));
	Check(Has(Sender->DeleteMyData(), TEXT("\"deleted_local\":true")) && Sender->Waiting() == 0 && Sender->GetInstallId().IsEmpty(), TEXT("the data here is deleted at once"));
	Check(Sent[0].Url == TEXT("https://api.test/public/telemetry/delete") && Sent[0].Body == TEXT("{\"install_id\":\"") + Id + TEXT("\"}"), TEXT("the service is asked"));
	Sender = Start();
	Reply(200, TEXT("{\"ok\":true}"));
	Sender->Tick();
	Check(Sent.Num() == 1 && Has(Sent[0].Body, *Id), TEXT("again after a restart when it could not be reached"));
	Start()->Tick();
	Check(Sent.Num() == 0, TEXT("and only until it answered"));

	Sender = Fresh();
	Id = Sender->GetInstallId();
	Sender->Record(TEXT("level_1"), TEXT(""));
	Sender->ResetInstallId();
	Check(Sender->Waiting() == 0 && Sender->GetInstallId().Len() == 32 && Sender->GetInstallId() != Id && Sent.Num() == 0, TEXT("a reset gives a new id"));
}

void FSenderTest::Calls()
{
	const TSharedRef<FSender> Sender = Fresh(false);
	FBlaziumApi& Api = FBlaziumApi::Get();
	FSender::bWithoutLibrary = true;
	FSender::Current.Reset();
	Check(Has(Api.LevelStart(TEXT("w1")), TEXT("NOT_CONFIGURED")) && Has(Api.SetConsent(TEXT("true")), TEXT("NOT_CONFIGURED")), TEXT("without the ids each call says so"));
	Check(Has(Api.ConfigureAnalytics(TEXT(""), TEXT("build-1")), TEXT("BAD_REQUEST")), TEXT("both ids are needed"));
	FSender::Current = Sender;
	Check(Has(Api.StartSession(), TEXT("consent_required")), TEXT("no session before the choice"));
	Api.SetConsent(TEXT("{\"errors\":true,\"usage\":true}"));
	Check(Sender->Waiting() == 2, TEXT("it starts with the choice"));
	Api.LevelStart(TEXT("w\n1"));
	Api.CurrencyEarned(TEXT("gold"), 12.5);
	Api.Purchase(TEXT("USD"), 499, TEXT("sword"), TEXT("{\"store\":\"steam\"}"));
	Api.AdEvent(TEXT("shown"), TEXT("banner"));
	Api.ErrorEvent(TEXT("warning"), TEXT("low memory"));
	Api.Screen(TEXT("shop"));
	Api.EndSession();
	Reply(202);
	Api.FlushEvents();
	const FString Body = Sent.Num() > 0 ? Sent[0].Body : FString();
	Check(Sent.Num() == 1 && Count(Sent[0]) == 9 && Has(Body, TEXT("\"level\":\"w\\n1\"")) && Has(Body, TEXT("\"amount\":12.5")) && Has(Body, TEXT("\"store\":\"steam\"")) && Has(Body, TEXT("\"screen\":\"shop\"")) && Has(Body, TEXT("\"session_end\"")), TEXT("each call reaches the sender: ") + Body);
	Check(Has(Api.RecordStandardEvents(TEXT("build-1"), TEXT("")), TEXT("\"queued\":true")), TEXT("the standard events start a session"));
}

void FSenderTest::RemoteConfig()
{
	using FConfig = FBlaziumRemoteConfig;
	const TCHAR* const Answer = TEXT("{\"success\":true,\"data\":{\"version\":\"3\",\"channel\":\"stable\",\"values\":{\"gold\":50,\"name\":\"a \\\"b\\\"\",\"hard\":true,\"waves\":[1,2]},")
		TEXT("\"experiments\":[{\"experiment_id\":\"prices\",\"experiment_variant\":\"cheap\"},{\"experiment_id\":\"\"}]}}");
	const auto Good = [this, Answer]()
	{
		FSender::FReply Reply;
		Reply.Status = 200;
		Reply.Body = Answer;
		Reply.Etag = TEXT("\"v3\"");
		Replies.Add(Reply);
	};
	const auto Saved = [this]()
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *File(TEXT("remote_config.json")));
		return Text;
	};
	Check(FSender::Sha256(TEXT("abc")) == TEXT("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), TEXT("the hash is right"));
	Check(FSender::Sha256(FString::ChrN(64, TEXT('a'))) == TEXT("ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"), TEXT("also over two blocks"));

	FConfig::Reset();
	int32 Updates = 0;
	const FDelegateHandle Handle = FConfig::Updated.AddLambda([&Updates]() { ++Updates; });
	TSharedPtr<FSender> Sender = Fresh(false);
	FSender::bWithoutLibrary = true;
	FSender::Current = Sender;
	Check(FConfig::GetNumber(TEXT("gold"), 7) == 7 && FConfig::GetString(TEXT("name"), TEXT("x")) == TEXT("x"), TEXT("the fallback counts before an answer"));

	Good();
	FConfig::Fetch();
	Check(Sent.Num() == 1 && Sent[0].Verb == TEXT("GET") && Sent[0].Url.StartsWith(TEXT("https://api.test/public/config?app_id=game-1&build_id=build-1&platform=android")) && !Has(Sent[0].Url, TEXT("rollout_key")) && !Has(Sent[0].Url, TEXT("new_player")), TEXT("before the choice nothing about the player is sent"));
	FConfig::Tick();
	Check(Updates == 1 && FConfig::GetVersion() == TEXT("3") && FConfig::GetNumber(TEXT("gold")) == 50 && FConfig::GetString(TEXT("name")) == TEXT("a \"b\"") && FConfig::GetBool(TEXT("hard")) && FConfig::GetJson(TEXT("waves")) == TEXT("[1,2]"), TEXT("typed values"));
	Check(FConfig::GetNumber(TEXT("name"), 4) == 4 && FConfig::GetString(TEXT("gold"), TEXT("x")) == TEXT("x") && !FConfig::GetBool(TEXT("gold")) && FConfig::GetJson(TEXT("gold")) == TEXT("{}"), TEXT("another type gives the fallback"));
	Check(Has(Sender->ConfigState(), TEXT("\"experiments\":{}")) && Sender->GetInstallId().IsEmpty(), TEXT("no test before the choice"));

	Sender->SetConsent(TEXT("{\"usage\":true}"));
	Good();
	Sender->Tick();
	const FString Id = Sender->GetInstallId();
	Check(Sent.Num() == 2 && Has(Sent[1].Url, *(TEXT("&rollout_key=") + FSender::Sha256(TEXT("rc:v1:game-1:") + Id))) && !Has(Sent[1].Url, *Id) && Sent[1].Headers.FindRef(TEXT("If-None-Match")) == TEXT("\"v3\""), TEXT("after a yes the player gets a share key"));
	Sender->Record(TEXT("bought"), TEXT("{\"experiments\":\"own\"}"));
	Reply(202);
	Sender->Flush();
	Check(Has(Sent.Last().Body, TEXT("\"experiments\":{\"prices\":\"cheap\"}")) && Has(Sent.Last().Body, TEXT("\"config_version\":\"3\"")) && !Has(Sent.Last().Body, TEXT("own")), TEXT("an event names the test: ") + Sent.Last().Body);

	const int32 Before = Sent.Num();
	Sender->Tick();
	Check(Sent.Num() == Before, TEXT("not asked again at once"));
	for (const int32 Status : { 304, 500, 0 })
	{
		Uptime += 300;
		Reply(Status, TEXT(""));
		Sender->Tick();
	}
	Check(Sent.Num() == Before + 3 && Has(Sender->ConfigState(), TEXT("cheap")) && Has(Sender->ConfigState(), TEXT("\"gold\":50")), TEXT("the values stay"));

	Sender = Start();
	FSender::Current = Sender;
	FConfig::Reset();
	Check(FConfig::GetNumber(TEXT("gold")) == 50 && Has(Sender->ConfigState(), TEXT("cheap")) && !Has(Saved(), *Id), TEXT("the last answer is used at the next start"));
	Sender->ResetInstallId();
	Check(!Has(Sender->ConfigState(), TEXT("cheap")) && !Has(Saved(), TEXT("cheap")), TEXT("a new id ends the test"));
	Good();
	FConfig::Fetch();
	Check(Has(Sender->ConfigState(), TEXT("cheap")), TEXT("the new id gets its own version"));
	Sender->SetConsent(TEXT("false"));
	Check(!Has(Sender->ConfigState(), TEXT("cheap")) && !Has(Saved(), TEXT("cheap")) && Has(Saved(), TEXT("\"gold\":50")), TEXT("a refusal ends the test and keeps the values"));
	Reply(200, TEXT("<html>hotel</html>"));
	FConfig::Fetch();
	Check(!Has(Sent.Last().Url, TEXT("rollout_key")) && Has(Sender->ConfigState(), TEXT("\"gold\":50")), TEXT("nothing about the player after a refusal"));
	FConfig::Updated.Remove(Handle);
	FConfig::Reset();
}

// The settings of a player's group.
void FSenderTest::RemoteConfigOfAGroup()
{
	using FConfig = FBlaziumRemoteConfig;
	const TCHAR* const Normal = TEXT("{\"data\":{\"version\":\"3\",\"player_groups\":true,\"values\":{\"gold\":50}}}");
	const TCHAR* const Special = TEXT("{\"data\":{\"version\":\"3\",\"player_groups\":true,\"values\":{\"gold\":70},\"experiments\":[{\"experiment_id\":\"vip\",\"experiment_variant\":\"b\"}]}}");
	const auto Saved = [this]()
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *File(TEXT("remote_config.json")));
		return Text;
	};
	const auto Auth = [this]() { return Sent.Num() > 0 ? Sent.Last().Headers.FindRef(TEXT("Authorization")) : FString(); };

	FConfig::Reset();
	SignedIn.Empty();
	Token = TEXT("one");
	TokensAsked = 0;
	TSharedPtr<FSender> Sender = Fresh();
	FSender::bWithoutLibrary = true;
	FSender::Current = Sender;

	Reply(200, Normal);
	FConfig::Fetch();
	Check(FConfig::GetNumber(TEXT("gold")) == 50 && TokensAsked == 0 && Auth().IsEmpty(), TEXT("a guest gets the normal value"));

	SignedIn = TEXT("u-1");
	Reply(200, Special);
	Sender->Tick();
	Uptime += 1;
	FConfig::Tick();
	Check(FConfig::GetNumber(TEXT("gold")) == 70 && TokensAsked == 1 && Auth() == TEXT("Bearer one") && Has(Sender->ConfigState(), TEXT("vip")), TEXT("a member gets the value of the group"));
	Check(Has(Saved(), TEXT("\"gold\":50")) && !Has(Saved(), TEXT("70")) && !Has(Saved(), TEXT("vip")) && !Has(Saved(), TEXT("one")) && !Has(Saved(), TEXT("u-1")), TEXT("nothing of the group is saved: ") + Saved());
	for (const int32 Status : { 304, 0 })
	{
		Uptime += 300;
		Reply(Status, TEXT(""));
		Sender->Tick();
		Check(Has(Sender->ConfigState(), TEXT("\"gold\":70")), TEXT("the value stays without a new answer"));
	}

	SignedIn.Empty();
	Sender->SyncPlayer();
	Check(FConfig::GetNumber(TEXT("gold")) == 50 && !Has(Sender->ConfigState(), TEXT("vip")), TEXT("signing out ends it at once"));
	Reply(200, Normal);
	Sender->Tick();
	Check(Auth().IsEmpty() && TokensAsked == 3, TEXT("nobody is signed in"));

	// Somebody else signs in while the token is on its way, and that token never comes back or comes late.
	SignedIn = TEXT("u-1");
	bHoldToken = true;
	const int32 Before = Sent.Num();
	Sender->Tick();
	SignedIn = TEXT("u-2");
	bHoldToken = false;
	Token = TEXT("two");
	Reply(200, Special);
	Sender->Tick();
	Check(Sent.Num() == Before + 1 && Auth() == TEXT("Bearer two"), TEXT("the new player is asked for"));
	Held(TEXT("late"));
	Check(Sent.Num() == Before + 1 && Has(Sender->ConfigState(), TEXT("\"gold\":70")), TEXT("a late token is not used"));

	Sender->SetConsent(TEXT("false"));
	Check(FConfig::GetNumber(TEXT("gold")) == 50 && !Has(Saved(), TEXT("vip")), TEXT("a refusal ends it at once"));
	TokensAsked = 0;
	Reply(200, Normal);
	FConfig::Fetch();
	Check(TokensAsked == 0 && Auth().IsEmpty() && !Has(Sent.Last().Url, TEXT("rollout_key")), TEXT("no token after a refusal"));

	// The next start: the note is saved, so the first question carries the token.
	Sender->SetConsent(TEXT("{\"usage\":true}"));
	Sender = Start();
	FSender::Current = Sender;
	FConfig::Reset();
	Reply(200, Special);
	FConfig::Fetch();
	Check(Sent.Num() == 1 && Auth() == TEXT("Bearer two") && FConfig::GetNumber(TEXT("gold")) == 70, TEXT("one question at the next start"));

	// Without a token, and when the second answer is missing: the normal value.
	for (const TCHAR* const Given : { TEXT(""), TEXT("three") })
	{
		Token = Given;
		Sender = Fresh();
		FSender::Current = Sender;
		FConfig::Reset();
		Reply(200, Normal);
		Reply(Token.IsEmpty() ? 200 : 0, Token.IsEmpty() ? Normal : TEXT(""));
		FConfig::Fetch();
		Check(Sent.Num() == 2 && FConfig::GetNumber(TEXT("gold")) == 50, TEXT("the normal value counts"));
	}

	// A game without values for groups.
	TokensAsked = 0;
	Sender = Fresh();
	FSender::Current = Sender;
	FConfig::Reset();
	Reply(200, TEXT("{\"data\":{\"version\":\"3\",\"values\":{\"gold\":50}}}"));
	FConfig::Fetch();
	Check(TokensAsked == 0 && Sent.Num() == 1 && FConfig::GetNumber(TEXT("gold")) == 50, TEXT("no token without such values"));
	SignedIn.Empty();
	FConfig::Reset();
}
}

bool FBlaziumEventSenderTest::RunTest(const FString& Parameters)
{
	// Test mode would take the calls below when the project has a game uid.
	bool bTestMode = true;
	const bool bHadTestMode = GConfig->GetBool(TEXT("BlaziumGames"), TEXT("TestMode"), bTestMode, GGameIni);
	GConfig->SetBool(TEXT("BlaziumGames"), TEXT("TestMode"), false, GGameIni);
	{
		FSenderTest Run(*this);
		Run.Consent();
		Run.Event();
		Run.Refused();
		Run.Sessions();
		Run.SessionConsent();
		Run.Retries();
		Run.BadEvents();
		Run.FullFile();
		Run.Deletion();
		Run.Calls();
		Run.RemoteConfig();
		Run.RemoteConfigOfAGroup();
	}
	if (bHadTestMode)
	{
		GConfig->SetBool(TEXT("BlaziumGames"), TEXT("TestMode"), bTestMode, GGameIni);
	}
	else
	{
		GConfig->RemoveKey(TEXT("BlaziumGames"), TEXT("TestMode"), GGameIni);
	}
	return true;
}

#endif
