#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "BlaziumSubsystem.generated.h"

class UBlaziumBugForm;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBlaziumRemoteConfigUpdated);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBlaziumLobbyChatRejected, const FString&, DetailJson);

UCLASS()
class BLAZIUMGAMES_API UBlaziumSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;

	// Browser chat was refused after sending. The lobby stays open.
	UPROPERTY(BlueprintAssignable, Category = "Blazium|Lobby")
	FBlaziumLobbyChatRejected OnLobbyChatRejected;

	// The remote config of the game changed.
	UPROPERTY(BlueprintAssignable, Category = "Blazium|Remote Config")
	FBlaziumRemoteConfigUpdated OnRemoteConfigUpdated;

	// The last "Report a bug" form. UBlaziumBugForm::OpenBugForm sets it.
	UPROPERTY(Transient)
	TObjectPtr<UBlaziumBugForm> BugForm;

private:
	void StartAnalyticsSession();

	FDelegateHandle LeftApp;
	FDelegateHandle CameBack;
	FDelegateHandle ConfigUpdated;
	int32 SessionTries = 0;
	double NextSessionTry = 0;
	bool bSessionStarted = false;
	FName Map; // of the metrics
	FName SessionMap; // usage can be enabled independently of metrics
};
