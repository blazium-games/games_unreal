#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "BlaziumSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBlaziumRemoteConfigUpdated);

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

	// The remote config of the game changed.
	UPROPERTY(BlueprintAssignable, Category = "Blazium|Remote Config")
	FBlaziumRemoteConfigUpdated OnRemoteConfigUpdated;

private:
	void StartAnalyticsSession();

	FDelegateHandle LeftApp;
	FDelegateHandle CameBack;
	FDelegateHandle ConfigUpdated;
	int32 SessionTries = 0;
	double NextSessionTry = 0;
	bool bSessionStarted = false;
	FName Map; // of the metrics
};
