#include "BlaziumSubsystem.h"

#include "BlaziumApi.h"
#include "BlaziumBugForm.h"
#include "BlaziumEventSender.h"
#include "BlaziumGamesSettings.h"
#include "BlaziumMetricSender.h"
#include "BlaziumRemoteConfig.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"

namespace
{
UBlaziumSubsystem* GCallbackOwner = nullptr;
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
		bSessionStarted = FBlaziumApi::Get().StartSession().StartsWith(TEXT("{\"ok\":true"));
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
		FBlaziumApi::Get().EndSession();
	}
	if (GCallbackOwner == this)
	{
		// What waits is on disk and goes at the next start. In the editor the next run may use other ids.
		FBlaziumMetricSender::Get().Save();
		FBlaziumMetricSender::Get().Reset();
		FBlaziumEventSender::Current.Reset();
		FBlaziumRemoteConfig::Reset();
		GCallbackOwner = nullptr;
	}
	Super::Deinitialize();
}

void UBlaziumSubsystem::Tick(float DeltaTime)
{
	(void)DeltaTime;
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
	const FBlaziumApi& Api = FBlaziumApi::Get();
	return Api.IsClientSession() || Api.IsServerSession() || FBlaziumEventSender::Current.IsValid() || FBlaziumMetricSender::Get().IsEnabled();
}
