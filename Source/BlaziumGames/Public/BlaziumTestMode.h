#pragma once

#include "CoreMinimal.h"

// On in the Unreal editor, never in a packaged game. RecordEvent and RecordStandardEvents then send the event
// at once, marked as a test so it never counts as a player, and the Output Log shows what the service says
// about it (category LogBlaziumTest). Set the game and any registered build of it in
// Project Settings > Plugins > Blazium Games, which saves them in Config/DefaultGame.ini:
//
//   [BlaziumGames]
//   GameUid=<game_uid>
//   BuildId=<build_id>
//   TestGameUid=, TestBuildId=   ; only for another game or build in test mode
//   TestMode=False        ; only to turn it off
class BLAZIUMGAMES_API FBlaziumTestMode
{
public:
	// Used instead of the values in DefaultGame.ini.
	static FString GameUid;
	static FString BuildId;

	// Only a test changes it.
	static FString ApiBase;

	static bool IsEnabled();

	// The answer to the game, or an empty string when the event has to go the normal way.
	static FString Record(const FString& Name, const FString& FieldsJson, const FString& BuildIdOverride = FString());

	// The lines to print for an answer. bProblem is true when something must be corrected.
	static TArray<FString> Explain(const FString& Name, int32 Status, const FString& Body, bool& bProblem);

	static FString RequestBody(const FString& Name, const FString& FieldsJson);
};
