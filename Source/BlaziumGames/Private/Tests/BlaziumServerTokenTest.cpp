#include "BlaziumPlayerSession.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Misc/Base64.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumServerTokenTest, "Blazium.ServerToken",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// A dedicated server accepts a "server" token once, so each GetToken needs a new one.
bool FBlaziumServerTokenTest::RunTest(const FString& Parameters)
{
	UGameInstance* Game = NewObject<UGameInstance>(GEngine);
	UBlaziumPlayerSession* Session = NewObject<UBlaziumPlayerSession>(Game);
	Session->GameUid = TEXT("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
	Session->Clock = []() { return static_cast<int64>(1700000000); };
	int32 Issued = 0;
	Session->TestHttp = [&Issued](const FString& Url, const FString& Body, TFunction<void(int32, const FString&)> Done)
	{
		if (!Url.EndsWith(TEXT("/tokens")))
		{
			Done(404, FString());
			return;
		}
		++Issued;
		Done(200, FString::Printf(TEXT("{\"data\":{\"token\":\"%s-%d\",\"expires_in\":600}}"), Body.Contains(TEXT("server")) ? TEXT("server") : TEXT("sapi"), Issued));
	};
	const FString Claims = FBase64::Encode(FString(TEXT("{\"uid\":\"u-1\",\"user_uid\":\"u-1\",\"sub\":\"u-1\",\"iat\":1700000000,\"exp\":1700010800}")));
	if (!TestEqual(TEXT("signed in"), Session->UseSession(TEXT("e30.") + Claims.Replace(TEXT("="), TEXT("")) + TEXT(".c2ln")), FString()))
	{
		return false;
	}
	const auto Ask = [Session](const TCHAR* Audience)
	{
		FString Got;
		Session->GetToken(Audience, [&Got](bool, const FString& Token, const FString&) { Got = Token; });
		return Got;
	};
	TestEqual(TEXT("the first token"), Ask(TEXT("server")), FString(TEXT("server-1")));
	TestEqual(TEXT("the second one is new"), Ask(TEXT("server")), FString(TEXT("server-2")));
	TestEqual(TEXT("a sapi token"), Ask(TEXT("sapi")), FString(TEXT("sapi-3")));
	TestEqual(TEXT("which is reused"), Ask(TEXT("sapi")), FString(TEXT("sapi-3")));
	TestEqual(TEXT("requests"), Issued, 3);
	Session->TestHttp = nullptr;
	return true;
}

#endif
