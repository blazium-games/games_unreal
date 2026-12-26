#pragma once

#include "CoreMinimal.h"

// Numbers that the game measures itself, such as shots fired or a loading time. They are added up on the
// device and sent every 5 minutes, and the Metrics page of the game compares them between builds.
// Off until the game calls Enable. Nothing is kept or sent before the player accepted "performance" with
// SetConsent. It does nothing in a browser. Values can come from any thread, the other calls from the game thread.
class BLAZIUMGAMES_API FBlaziumMetrics
{
public:
	// Call it once at the start of the game, after ConfigureAnalytics or with the two ids.
	static FString Enable(const FString& GameUid = FString(), const FString& BuildId = FString());
	// Stops the metrics and deletes what waits.
	static void Disable();

	// Adds to a number that only goes up, such as shots fired.
	// False when the value is not counted, for example without the player's yes. The log says why.
	static bool Count(const FString& Name, double Value = 1, const FString& Unit = TEXT("count"), const FString& AttributesJson = FString());
	// Records a level that goes up and down, such as enemies alive.
	static bool Gauge(const FString& Name, double Value, const FString& Unit = TEXT("count"), const FString& AttributesJson = FString());
	// Records a value you want percentiles of, such as a loading time in "ms".
	static bool Distribution(const FString& Name, double Value, const FString& Unit, const FString& AttributesJson = FString());

	// Attributes for every value from now on, such as {"difficulty":"hard"}. Use a few fixed values and nothing
	// about a person. An attribute of the value itself wins. An empty object removes them.
	static bool SetAttributes(const FString& AttributesJson);
	// Sends what was measured until now, without waiting for the end of the 5 minutes.
	static void Flush();
};
