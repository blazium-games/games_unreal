#pragma once

#include "CoreMinimal.h"
#include "BlaziumNativeCrashes.h"
#include "Async/Future.h"

namespace BlaziumNative
{
	struct FDelivery
	{
		FString Game, Build, Json;
		TArray<uint8> Dump;
		TAtomic<bool> Cancelled{false};

		TFuture<EBlaziumCrashState> Result;
		void Cancel();
		EBlaziumCrashState Send();
	};

	bool ReduceFile(const FString& Path, TArray<uint8>& Output);
	void Drain();
	void ForgetPlayer();
	void ApplyConsent(const FString& ChoicesJson);
	void HideForm();
	uint64 PendingQuestion(FGuid Scope);
	bool Identifiable(const TArray<uint8>& Data);
}
