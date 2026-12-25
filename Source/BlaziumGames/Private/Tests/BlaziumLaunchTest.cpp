#include "BlaziumPlayerSession.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumLaunchTest, "Blazium.Launch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlaziumLaunchTest::RunTest(const FString& Parameters)
{
	const FString Install = TEXT("5eed5eed5eed5eed5eed5eed5eed5eed");
	const FString Body = FBlaziumSessionRules::LaunchBody(Install, 900, 1700000000, false);
	TestTrue(TEXT("a launch"), Body.StartsWith(TEXT("{\"sent_at\":1700000000,\"partial\":true,\"events\":[{\"event\":\"boot_ok\",\"event_id\":\"")));
	TestTrue(TEXT("of this install"), Body.EndsWith(TEXT("\"client_time\":1700000000,\"anonymous\":false,\"install_id\":\"5eed5eed5eed5eed5eed5eed5eed5eed\",\"ms\":900}]}")));
	TestTrue(TEXT("a test is marked"), FBlaziumSessionRules::LaunchBody(Install, 900, 1700000000, true).StartsWith(TEXT("{\"editor_test\":true,")));
	TestNotEqual(TEXT("ids are new"), Body, FBlaziumSessionRules::LaunchBody(Install, 900, 1700000000, false));
	for (const TCHAR* Bad : { TEXT(""), TEXT("5EED5EED5EED5EED5EED5EED5EED5EED"), TEXT("00000000000000000000000000000000"), TEXT("5eed") })
	{
		TestTrue(TEXT("an install id is needed"), FBlaziumSessionRules::LaunchBody(Bad, 900, 1700000000, false).IsEmpty());
	}
	TestEqual(TEXT("audience"), FBlaziumSessionRules::NormalizeAudience(TEXT(" Events ")), FString(TEXT("events")));
	return true;
}

#endif
