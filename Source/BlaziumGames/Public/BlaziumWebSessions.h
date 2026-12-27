#pragma once

#include "CoreMinimal.h"

// Only for browser games using the approved version 2 usage window.
// Keep ordinary analytics consent separate. Pass a level label, never player input.
class BLAZIUMGAMES_API FBlaziumWebSessions
{
public:
	static FString SetUsageFromWindowV2(bool bUsage, const FString& Scene);
	static FString SetPlayScene(const FString& Scene);
};
