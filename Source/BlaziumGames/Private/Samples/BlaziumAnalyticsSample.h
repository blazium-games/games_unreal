#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BlaziumAnalyticsSample.generated.h"

class SVerticalBox;
class SWidget;

// Asks the player once, then sends a level. The level Samples/AnalyticsSample in the plugin's content holds one.
// Copy this class into your game and change it. In the editor the Output Log shows the answers of the service.
UCLASS(meta = (DisplayName = "Blazium Analytics Sample"))
class ABlaziumAnalyticsSample : public AActor
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Choose(bool bAllowed);
	void Draw();
	void Say(const FString& Text);

	// Unset until the player has answered.
	TOptional<bool> Allowed;
	double Started = 0;
	bool bOpenedClient = false;
	FString Last;
	TSharedPtr<SWidget> Panel;
	TSharedPtr<SVerticalBox> Lines;
};
