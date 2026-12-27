#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"

class FJsonObject;
class FJsonValue;

// Settings that you change on blazium.games without a new build, and the version of an A/B test.
// Call Fetch once at the start and read a value where you need it. Each read has a fallback, so the
// game never waits and also runs without network. Use it from the game thread.
class BLAZIUMGAMES_API FBlaziumRemoteConfig
{
public:
	// Asks in the background and returns at once. After that the values are asked for again every five minutes.
	// It works without analytics consent, but then the player is in no A/B test.
	static FString Fetch();

	static FString GetString(const FString& Name, const FString& Fallback = FString());
	static double GetNumber(const FString& Name, double Fallback = 0);
	static bool GetBool(const FString& Name, bool bFallback = false);
	// The JSON text of an object or a list.
	static FString GetJson(const FString& Name, const FString& Fallback = TEXT("{}"));
	// The published version of the values. Empty before the first answer.
	static FString GetVersion();

	// The values changed. Raised from the tick of UBlaziumSubsystem.
	static FSimpleMulticastDelegate Updated;

	static void Tick();
	static void Reset();
	static void LookAgain();

private:
	static TSharedPtr<FJsonValue> Find(const FString& Name);
	static void Look();
	static bool Take(const FString& Json);

	static TSharedPtr<FJsonObject> Values;
	static FString ValuesJson;
	static FString Version;
	static int32 Revision;
	static double NextLook;
	static bool bAsked;
	static bool bChanged;
};
