#include "BlaziumSapi.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumSapiRetryTest, "Blazium.SapiRetry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// A repeat must never run a script twice that may already have changed something.
bool FBlaziumSapiRetryTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("429"), FBlaziumSapiRules::MayRetry(429, FString()));
	TestTrue(TEXT("503"), FBlaziumSapiRules::MayRetry(503, FString()));
	TestTrue(TEXT("a 504 in place of a 503"), FBlaziumSapiRules::MayRetry(504, TEXT("503")));
	TestFalse(TEXT("a 504 of the host"), FBlaziumSapiRules::MayRetry(504, FString()));
	TestFalse(TEXT("a 504 of the service"), FBlaziumSapiRules::MayRetry(504, TEXT("504")));
	TestFalse(TEXT("a 504 in place of a 500"), FBlaziumSapiRules::MayRetry(504, TEXT("500")));
	TestFalse(TEXT("500"), FBlaziumSapiRules::MayRetry(500, FString()));
	TestFalse(TEXT("200"), FBlaziumSapiRules::MayRetry(200, FString()));
	return true;
}

#endif
