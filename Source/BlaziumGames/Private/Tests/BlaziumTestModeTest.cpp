#include "BlaziumTestMode.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumTestModeTest, "Blazium.TestMode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlaziumTestModeTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("an event is marked as a test"), FBlaziumTestMode::RequestBody(TEXT("level_1"), TEXT(" {\"note\":\"a \\\"b\\\"\"} ")),
		FString(TEXT("{\"editor_test\":true,\"partial\":true,\"events\":[{\"event\":\"level_1\",\"anonymous\":true,\"properties\":{\"note\":\"a \\\"b\\\"\"}}]}")));
	TestTrue(TEXT("fields must be an object"), FBlaziumTestMode::RequestBody(TEXT("level_1"), TEXT("[1]")).IsEmpty());

	const auto Check = [this](const TCHAR* Name, int32 Status, const TCHAR* Body, const TCHAR* Line, bool bWantProblem)
	{
		bool bProblem = false;
		const TArray<FString> Lines = FBlaziumTestMode::Explain(Name, Status, Body, bProblem);
		TestEqual(Line, FString::Join(Lines, TEXT("|")), FString(Line));
		TestEqual(TEXT("problem"), bProblem, bWantProblem);
	};
	Check(TEXT("level_1"), 202, TEXT("{\"count\":1,\"rejected\":[],\"results\":[{\"index\":0,\"event\":\"level_1\",\"ok\":true}]}"),
		TEXT("level_1: accepted."), false);
	Check(TEXT("level_complete"), 202, TEXT("{\"count\":1,\"rejected\":[],\"results\":[{\"index\":0,\"ok\":true,\"warnings\":[{\"field\":\"scroe\",\"message\":\"level_complete has no field scroe. Did you mean score?\"}]}]}"),
		TEXT("level_complete: accepted, but level_complete has no field scroe. Did you mean score?"), true);
	Check(TEXT("boss_killed"), 202, TEXT("{\"count\":0,\"rejected\":[{\"index\":0,\"code\":4158,\"message\":\"unknown event\"}],\"results\":[{\"index\":0,\"ok\":false,\"message\":\"unknown event\"}]}"),
		TEXT("boss_killed: refused. unknown event"), true);
	Check(TEXT("level_1"), 403, TEXT("{\"success\":false,\"error\":{\"code\":4030,\"message\":\"Unknown build id for this app\"}}"),
		TEXT("level_1: refused. Unknown build id for this app"), true);
	Check(TEXT("level_1"), 502, TEXT("<html>"), TEXT("level_1: refused. The service answered 502."), true);
	Check(TEXT("level_1"), 0, TEXT(""), TEXT("level_1: not sent. The service could not be reached."), true);
	return true;
}

#endif
