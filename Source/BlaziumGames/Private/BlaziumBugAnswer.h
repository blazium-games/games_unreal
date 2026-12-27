#pragma once

#include "CoreMinimal.h"
#include "BlaziumBugForm.h"

namespace BlaziumBugAnswer
{
	// Reads the answer of ReportBug or SaveBugReport.
	FBlaziumBugResult Read(const FString& Reply, bool bWithPicture, bool bSaved);

	// The last lines of a log, at most Limit bytes, without the name of the home folder.
	FString LogEnd(const FString& Path, int32 Limit, const FString& Home);
}
