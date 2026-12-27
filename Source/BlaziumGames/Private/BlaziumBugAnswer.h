#pragma once

#include "CoreMinimal.h"
#include "BlaziumBugForm.h"

namespace BlaziumBugAnswer
{
	// Reads the answer of ReportBug or SaveBugReport.
	FBlaziumBugResult Read(const FString& Reply, bool bWithPicture, bool bSaved);

	// The text of the checkbox for the technical details. It names the text of the game when there is one.
	const FText& DetailsLabel(const FBlaziumBugFormOptions& Options);
}
