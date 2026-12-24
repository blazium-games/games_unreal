#pragma once

#include "CoreMinimal.h"

namespace BlaziumScreenshot
{
	// Returns what to send: the picture itself for the page, the path for the library.
	// It returns "" and the reason when the picture cannot be sent.
	FString Check(const FString& Path, int64 Limit, bool bInline, FString& OutMissing);

	// Adds "screenshot_missing" with the reason to a JSON answer.
	FString Note(const FString& Reply, const FString& Missing);
}
