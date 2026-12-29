#include "BlaziumWebBackend.h"
#include "BlaziumWebSessions.h"

#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumWebEventsTest, "Blazium.Web.Events",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

static bool IsHexId(const FString& Value)
{
	for (const TCHAR C : Value)
	{
		if (!((C >= TEXT('0') && C <= TEXT('9')) || (C >= TEXT('a') && C <= TEXT('f'))))
		{
			return false;
		}
	}
	return Value.Len() == 32;
}

bool FBlaziumWebEventsTest::RunTest(const FString& Parameters)
{
	struct FSent
	{
		FString Method;
		FString Params;
		int32 Id;
	};
	TArray<FSent> Sent;
	FBlaziumWebBackend& Web = FBlaziumWebBackend::Get();
	Web.ForgetTokens();
	FBlaziumWebBackend::TestHost = [&Sent](const FString& Method, const FString& Params, int32 Id)
	{
		UE_LOG(LogTemp, Display, TEXT("BlaziumWebMessage\t%s\t%s"), *Method, *Params);
		Sent.Add({ Method, Params, Id });
	};
	ON_SCOPE_EXIT
	{
		FBlaziumWebBackend::TestHost = nullptr;
		FBlaziumWebBackend::TestErrorsStore = nullptr;
		Web.ForgetTokens();
	};
	const auto Parse = [](const FString& Json)
	{
		TSharedPtr<FJsonObject> Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object);
		return Object.IsValid() ? Object : MakeShared<FJsonObject>();
	};

	TestTrue(TEXT("the page answers later"), Web.RecordEvent(TEXT("level_1"), FString()).Contains(TEXT("TIMEOUT")));
	if (!TestEqual(TEXT("one event sent"), Sent.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("event method"), Sent[0].Method, FString(TEXT("player.event")));
	TestEqual(TEXT("event message"), Sent[0].Params, FString(TEXT("{\"event\":\"level_1\"}")));
	Web.RecordEvent(TEXT("level_1"), FString());
	TestEqual(TEXT("the same event is sent while the first waits"), Sent.Num(), 2);
	Web.Complete(Sent[0].Id, TEXT("{\"ok\":true}"));
	Web.Complete(Sent[1].Id, TEXT("{\"ok\":true}"));
	Web.RecordEvent(TEXT("level_1"), FString());
	TestEqual(TEXT("the same event is sent after a reply"), Sent.Num(), 3);

	Web.RecordEvent(TEXT("level_complete"), TEXT("{\"score\":1200,\"map\":\"a \\\"b\\\"\"}"));
	if (!TestEqual(TEXT("event with fields sent"), Sent.Num(), 4))
	{
		return false;
	}
	const TSharedPtr<FJsonObject> Fields = Parse(Sent[3].Params)->GetObjectField(TEXT("fields"));
	TestEqual(TEXT("score"), Fields->GetIntegerField(TEXT("score")), 1200);
	TestEqual(TEXT("text field"), Fields->GetStringField(TEXT("map")), FString(TEXT("a \"b\"")));
	for (const TCHAR* Bad : { TEXT("[1]"), TEXT("12"), TEXT("{\"a\":1") })
	{
		TestTrue(TEXT("bad fields are refused"), Web.RecordEvent(TEXT("level_complete"), Bad).Contains(TEXT("BAD_REQUEST")));
	}
	TestTrue(TEXT("a launch needs a build"), Web.RecordStandardEvents(TEXT(" ")).Contains(TEXT("BAD_REQUEST")));
	TestEqual(TEXT("refused calls do not reach the page"), Sent.Num(), 4);

	Web.RecordStandardEvents(TEXT("BUILD_UID"));
	if (!TestEqual(TEXT("launch sent"), Sent.Num(), 5))
	{
		return false;
	}
	TestEqual(TEXT("launch method"), Sent[4].Method, FString(TEXT("player.events")));
	TestFalse(TEXT("no device id"), Sent[4].Params.Contains(TEXT("device_uid")));
	const TSharedPtr<FJsonObject> Batch = Parse(Sent[4].Params);
	TestTrue(TEXT("launch batch"), Batch->GetBoolField(TEXT("launch_batch")) && Batch->GetBoolField(TEXT("partial")));
	TestTrue(TEXT("request id"), IsHexId(Batch->GetStringField(TEXT("request_id"))));
	TestEqual(TEXT("build"), Batch->GetStringField(TEXT("build_id")), FString(TEXT("BUILD_UID")));
	const TArray<TSharedPtr<FJsonValue>> Events = Batch->GetArrayField(TEXT("events"));
	if (!TestEqual(TEXT("one launch event"), Events.Num(), 1))
	{
		return false;
	}
	const TSharedPtr<FJsonObject> Start = Events[0]->AsObject();
	TestEqual(TEXT("launch event"), Start->GetStringField(TEXT("event")), FString(TEXT("session_start")));
	TestEqual(TEXT("launch event build"), Start->GetStringField(TEXT("build_id")), FString(TEXT("BUILD_UID")));
	const FString EventId = Start->GetStringField(TEXT("event_id"));
	const FString SessionId = Start->GetStringField(TEXT("session_id"));
	TestTrue(TEXT("launch ids"), IsHexId(EventId) && IsHexId(SessionId) && EventId != SessionId);
	const int64 Age = FDateTime::UtcNow().ToUnixTimestamp() - static_cast<int64>(Start->GetNumberField(TEXT("client_time")));
	TestTrue(TEXT("launch time"), Age >= 0 && Age < 60);
	Web.Complete(Sent[4].Id, TEXT("{\"ok\":true,\"count\":1}"));
	TestTrue(TEXT("a repeated launch reads the reply"), Web.RecordStandardEvents(TEXT("BUILD_UID")).Contains(TEXT("\"count\":1")));
	TestEqual(TEXT("reading the reply sends nothing"), Sent.Num(), 5);
	Web.RecordStandardEvents(TEXT("BUILD_UID"));
	TestTrue(TEXT("a launch sent again keeps its ids"), Sent.Num() == 6 && Sent[5].Params == Sent[4].Params);
	Web.RecordStandardEvents(TEXT("OTHER_UID"));
	TestTrue(TEXT("another build id keeps the ids of the run"), Sent.Num() == 7 && Sent[6].Params == Sent[4].Params.Replace(TEXT("BUILD_UID"), TEXT("OTHER_UID")));

	const int32 Before = Sent.Num();
	int32 Saved = 0;
	FBlaziumWebBackend::TestErrorsStore = [&Saved](int32 Value) { return Saved = Value < 0 ? Saved : Value; };
	Web.SetConsent(TEXT("{\"errors\":false,\"usage\":true}"));
	Web.TrackEvent(TEXT("level_start"), TEXT("{\"level\":\"w1\"}"));
	TestTrue(TEXT("error events refused"), Web.TrackEvent(TEXT("error_event"), FString()).Contains(TEXT("consent_required")));
	Web.ReloadChoice();
	TestTrue(TEXT("error events stay refused after a reload"), Web.TrackEvent(TEXT("error_event"), FString()).Contains(TEXT("consent_required")));
	Web.SetConsent(TEXT("false"));
	Web.SetConsent(TEXT("true"));
	TestTrue(TEXT("choices are checked"), Web.SetConsent(TEXT("{\"usage\":1}")).Contains(TEXT("BAD_REQUEST")) && Web.SetConsent(TEXT("yes")).Contains(TEXT("BAD_REQUEST")));
	Web.SetGlobalFields(FString());
	if (!TestEqual(TEXT("analytics calls sent"), Sent.Num(), Before + 5))
	{
		return false;
	}
	TestTrue(TEXT("consent given"), Sent[Before].Method == TEXT("analytics.setConsent") && Sent[Before].Params == TEXT("{\"analytics\":true}"));
	TestTrue(TEXT("typed event"), Sent[Before + 1].Method == TEXT("analytics.track") && Sent[Before + 1].Params == TEXT("{\"name\":\"level_start\",\"fields\":{\"level\":\"w1\"}}"));
	TestEqual(TEXT("consent refused"), Sent[Before + 2].Params, FString(TEXT("{\"analytics\":false}")));
	TestEqual(TEXT("global fields removed"), Sent[Before + 4].Params, FString(TEXT("{\"clear\":true}")));

	const int32 Choice = Sent.Num();
	FBlaziumWebSessions::SetUsageFromWindowV2(true, TEXT("Dock \"A\""));
	FBlaziumWebSessions::SetPlayScene(TEXT("Floor\n2"));
	FBlaziumWebSessions::SetUsageFromWindowV2(false, TEXT("ignored"));
	if (!TestEqual(TEXT("separate window and scene calls"), Sent.Num(), Choice + 3))
	{
		return false;
	}
	const TSharedPtr<FJsonObject> Yes = Parse(Sent[Choice].Params);
	const TSharedPtr<FJsonObject> No = Parse(Sent[Choice + 2].Params);
	TestTrue(TEXT("only a window forwards usage"), Sent[Choice].Method == TEXT("analytics.setConsentFromWindow")
		&& Yes->GetNumberField(TEXT("text_version")) == 2 && Yes->GetBoolField(TEXT("usage"))
		&& Yes->GetStringField(TEXT("scene")) == TEXT("Dock \"A\""));
	TestTrue(TEXT("scene changed"), Sent[Choice + 1].Method == TEXT("analytics.setScene")
		&& Parse(Sent[Choice + 1].Params)->GetStringField(TEXT("scene")) == TEXT("Floor\n2"));
	TestTrue(TEXT("refusal has no scene"), Sent[Choice + 2].Method == TEXT("analytics.setConsentFromWindow")
		&& !No->GetBoolField(TEXT("usage")) && No->GetStringField(TEXT("scene")).IsEmpty());

	// Simulate a page answering later. Each click must reach it exactly once.
	struct FLobbyAction
	{
		const TCHAR* Name;
		const TCHAR* Method;
		const TCHAR* Params;
	};
	const FLobbyAction Actions[] = {
		{ TEXT("SendChat"), TEXT("lobby.chat"), TEXT("{\"message\":\"hello\"}") },
		{ TEXT("SendAction"), TEXT("lobby.send"), TEXT("{\"move\":1}") },
		{ TEXT("StartGame"), TEXT("lobby.start"), TEXT("{}") },
		{ TEXT("SetReady"), TEXT("lobby.ready"), TEXT("{\"ready\":true}") },
		{ TEXT("Kick"), TEXT("lobby.kick"), TEXT("{\"peer_id\":\"peer\"}") },
	};
	for (const FLobbyAction& Action : Actions)
	{
		const int32 First = Sent.Num();
		const auto SendAction = [&]() { Web.Dispatch(Action.Name, Action.Params); };
		SendAction();
		SendAction();
		if (!TestEqual(TEXT("send again while waiting"), Sent.Num(), First + 2))
		{
			return false;
		}
		Web.Complete(Sent[First].Id, TEXT("{\"ok\":false,\"code\":\"refused\"}"));
		SendAction();
		Web.Complete(Sent[First + 1].Id, TEXT("{\"ok\":true}"));
		SendAction();
		if (!TestEqual(TEXT("send again after refusal and success"), Sent.Num(), First + 4))
		{
			return false;
		}
		for (int32 Index = First; Index < First + 4; ++Index)
		{
			TestEqual(TEXT("lobby method"), Sent[Index].Method, FString(Action.Method));
			TestEqual(TEXT("lobby payload"), Sent[Index].Params, FString(Action.Params));
		}
		Web.Complete(Sent[First + 2].Id, TEXT("{\"ok\":true}"));
		Web.Complete(Sent[First + 3].Id, TEXT("{\"ok\":true}"));
	}
	return true;
}

#endif
