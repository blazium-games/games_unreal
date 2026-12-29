#include "BlaziumSubsystem.h"

#include "BlaziumApi.h"
#include "BlaziumWebBackend.h"

#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
extern "C" {
char* BlaziumWeb_PopChatRejection();
void BlaziumWeb_ResetChatRejections();
void BlaziumWeb_Free(void* Ptr);
}
#endif
#include "BlaziumBugForm.h"
#include "BlaziumEventSender.h"
#include "BlaziumGamesSettings.h"
#include "BlaziumMetricSender.h"
#include "BlaziumRemoteConfig.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace
{
UBlaziumSubsystem* GCallbackOwner = nullptr;

// FTickableGameObject also registers the class default object. It has no game
// instance and must never take ownership of callbacks from a running game.
bool HasTickContext(const UBlaziumSubsystem* Subsystem)
{
	return !Subsystem->IsTemplate() && IsValid(Subsystem->GetGameInstance());
}
}

void UBlaziumSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UBlaziumGamesSettings* Settings = GetDefault<UBlaziumGamesSettings>();
	if (FBlaziumEventSender::bWithoutLibrary && !Settings->GameUid.IsEmpty() && !Settings->BuildId.IsEmpty())
	{
		FBlaziumApi::Get().ConfigureAnalytics(Settings->GameUid, Settings->BuildId, Settings->RequireConsent);
	}
	SessionTries = Settings->AutomaticSession ? 60 : 0;
	ConfigUpdated = FBlaziumRemoteConfig::Updated.AddWeakLambda(this, [this]() { OnRemoteConfigUpdated.Broadcast(); });
	LeftApp = FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddLambda([]()
	{
		if (FBlaziumEventSender::Current.IsValid())
		{
			FBlaziumEventSender::Current->Pause();
		}
		FBlaziumMetricSender::Get().Flush();
	});
	CameBack = FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddLambda([]()
	{
		if (FBlaziumEventSender::Current.IsValid())
		{
			FBlaziumEventSender::Current->Resume();
		}
	});
}

// The library takes the session only after InitClient, and the sender only after ConfigureAnalytics.
void UBlaziumSubsystem::StartAnalyticsSession()
{
	const double Now = FPlatformTime::Seconds();
	if (SessionTries > 0 && Now >= NextSessionTry)
	{
		NextSessionTry = Now + 1;
		bSessionStarted = FBlaziumApi::Get().StartAutomaticSession();
		SessionTries = bSessionStarted ? 0 : SessionTries - 1;
	}
}

void UBlaziumSubsystem::Deinitialize()
{
	if (BugForm != nullptr)
	{
		BugForm->Close();
		BugForm = nullptr;
	}
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(LeftApp);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(CameBack);
	FBlaziumRemoteConfig::Updated.Remove(ConfigUpdated);
	if (bSessionStarted)
	{
		bSessionStarted = false;
		FBlaziumApi::Get().EndAutomaticSession();
	}
	if (GCallbackOwner == this)
	{
		// What waits is on disk and goes at the next start. In the editor the next run may use other ids.
		FBlaziumMetricSender::Get().Save();
		FBlaziumMetricSender::Get().Reset();
		FBlaziumEventSender::Current.Reset();
		FBlaziumRemoteConfig::Reset();
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
		FBlaziumWebBackend::Get().StopListeningForChat();
		BlaziumWeb_ResetChatRejections();
#endif
		GCallbackOwner = nullptr;
	}
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	else if (!GCallbackOwner && FBlaziumWebBackend::Get().IsListeningForChat())
	{
		// A world can shut down after its first send but before its first tick.
		FBlaziumWebBackend::Get().StopListeningForChat();
		BlaziumWeb_ResetChatRejections();
	}
#endif
	Super::Deinitialize();
}

void UBlaziumSubsystem::Tick(float DeltaTime)
{
	(void)DeltaTime;
	if (!HasTickContext(this))
	{
		return;
	}
	if (GCallbackOwner != nullptr && !IsValid(GCallbackOwner))
	{
		GCallbackOwner = nullptr;
	}
	if (GCallbackOwner == nullptr)
	{
		GCallbackOwner = this;
	}
	if (GCallbackOwner != this)
	{
		return;
	}
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	// Drain at most one bounded batch per tick. A listener can close the game.
	for (int32 Count = 0; Count < 64; ++Count)
	{
		char* Data = BlaziumWeb_PopChatRejection();
		if (!Data)
		{
			break;
		}
		const FString Detail(UTF8_TO_TCHAR(Data));
		BlaziumWeb_Free(Data);
		OnLobbyChatRejected.Broadcast(Detail);
		if (GCallbackOwner != this)
		{
			return;
		}
	}
#endif
	FBlaziumApi& Api = FBlaziumApi::Get();
	if (Api.IsClientSession())
	{
		const UWorld* World = GetGameInstance()->GetWorld();
		if (World != nullptr && World->GetFName() != SessionMap)
		{
			SessionMap = World->GetFName();
			Api.SetPlaySessionScene(UWorld::RemovePIEPrefix(World->GetMapName()));
		}
		Api.RunClientCallbacks();
	}
	else if (Api.IsServerSession())
	{
		Api.RunServerCallbacks();
	}
	if (const TSharedPtr<FBlaziumEventSender> Sender = FBlaziumEventSender::Current)
	{
		const UWorld* World = GetGameInstance()->GetWorld();
		if (World != nullptr && World->GetFName() != SessionMap)
		{
			SessionMap = World->GetFName();
			Sender->SetScene(UWorld::RemovePIEPrefix(World->GetMapName()));
		}
		Sender->Tick();
	}
	FBlaziumRemoteConfig::Tick();
	if (FBlaziumMetricSender::Get().IsEnabled())
	{
		const UWorld* World = GetGameInstance()->GetWorld();
		if (World != nullptr && World->GetFName() != Map)
		{
			Map = World->GetFName();
			FBlaziumMetricSender::Get().SetScene(UWorld::RemovePIEPrefix(World->GetMapName()));
		}
		FBlaziumMetricSender::Get().Tick();
	}
	if (Api.IsClientSession() || FBlaziumEventSender::Current.IsValid())
	{
		StartAnalyticsSession();
	}
}

TStatId UBlaziumSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBlaziumSubsystem, STATGROUP_Tickables);
}

bool UBlaziumSubsystem::IsTickable() const
{
	if (!HasTickContext(this))
	{
		return false;
	}
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	// A delayed chat refusal can arrive with neither metrics nor a native session.
	if (FBlaziumWebBackend::Get().IsListeningForChat())
	{
		return true;
	}
#endif
	const FBlaziumApi& Api = FBlaziumApi::Get();
	return Api.IsClientSession() || Api.IsServerSession() || FBlaziumEventSender::Current.IsValid() || FBlaziumMetricSender::Get().IsEnabled();
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumSubsystemTemplateTest, "Blazium.Subsystem.Template",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlaziumSubsystemTemplateTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	TGuardValue<UBlaziumSubsystem*> RestoreOwner(GCallbackOwner, nullptr);
	UBlaziumSubsystem* Defaults = GetMutableDefault<UBlaziumSubsystem>();
	TestFalse(TEXT("The class default object has no tick context"), HasTickContext(Defaults));
	TestFalse(TEXT("The class default object cannot tick"), Defaults->IsTickable());
	Defaults->Tick(0.0f);
	TestNull(TEXT("The class default object cannot take callbacks"), GCallbackOwner);
	return true;
}
#endif
