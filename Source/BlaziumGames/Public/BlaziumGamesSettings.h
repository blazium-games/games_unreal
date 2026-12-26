#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BlaziumGamesSettings.generated.h"

// Project Settings > Plugins > Blazium Games. Saved in Config/DefaultGame.ini under [BlaziumGames].
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Blazium Games"))
class BLAZIUMGAMES_API UBlaziumGamesSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// The game uid, from the game's page on blazium.games.
	UPROPERTY(config, EditAnywhere, Category = "Analytics")
	FString GameUid;

	// The id of this build. Change it for each release.
	UPROPERTY(config, EditAnywhere, Category = "Analytics")
	FString BuildId;

	// Store and send nothing before SetConsent. For Android, iOS and macOS. On Windows and Linux use require_consent in game.blaze.
	UPROPERTY(config, EditAnywhere, Category = "Analytics")
	bool RequireConsent = true;

	// Start the analytics session with the game and end it with the game. Off when your game calls StartSession itself.
	UPROPERTY(config, EditAnywhere, Category = "Analytics")
	bool AutomaticSession = false;

	// In the editor, send each event at once as a test and print what the service says about it.
	UPROPERTY(config, EditAnywhere, Category = "Test mode")
	bool TestMode = true;

	// Another game for test mode. Empty uses the game uid above.
	UPROPERTY(config, EditAnywhere, Category = "Test mode")
	FString TestGameUid;

	// Any registered build for test mode. Empty uses the build id above.
	UPROPERTY(config, EditAnywhere, Category = "Test mode")
	FString TestBuildId;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
	virtual void OverrideConfigSection(FString& InOutSectionName) override { InOutSectionName = TEXT("BlaziumGames"); }
};
