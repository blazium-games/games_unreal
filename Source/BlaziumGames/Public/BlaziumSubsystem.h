#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "BlaziumSubsystem.generated.h"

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

private:
	void StartAnalyticsSession();

	FDelegateHandle LeftApp;
	FDelegateHandle CameBack;
	int32 SessionTries = 0;
	double NextSessionTry = 0;
	bool bSessionStarted = false;
};
