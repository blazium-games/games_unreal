#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BlaziumNativeCrashes.generated.h"

// Check that the scope is still current and all three conditions passed to Begin still hold.
DECLARE_DYNAMIC_DELEGATE_RetVal_OneParam(bool, FBlaziumCrashPermission, FGuid, LocalPlayerScope);

UENUM(BlueprintType)
enum class EBlaziumCrashState : uint8
{
	Disabled, Armed, AwaitingDecision, Sending, Declined, SentDetails, SentWithDump, Failed
};

/** Optional Windows game crash bridge. Does not install a handler or configure Epic's crash client. */
UCLASS()
class BLAZIUMGAMES_API UBlaziumNativeCrashes : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/**
	 * Call once after resolving the project, player and settings on startup.
	 * LocalPlayerScope is an opaque random GUID persisted by the game per local player, never a login ID.
	 * AwaitingDecision requires a fresh report question and a separate, initially unchecked attachment choice.
	 */
	UFUNCTION(BlueprintCallable, Category="Blazium|Native crashes")
	static EBlaziumCrashState BeginNativeCrashSession(FGuid AppId, FGuid BuildId, FGuid LocalPlayerScope,
		FString ReleaseVersion, bool bProjectOptedIn, bool bEligibleAdultOutsideClass, bool bPlayerOptedIn);

	/** Show the built-in question for AwaitingDecision. CheckPermission runs before opening and before sending. */
	UFUNCTION(BlueprintCallable, Category="Blazium|Native crashes", meta=(WorldContext="WorldContextObject"))
	static bool ShowNativeCrashForm(const UObject* WorldContextObject, FGuid LocalPlayerScope, FBlaziumCrashPermission CheckPermission);

	/** For custom forms only. Recheck eligibility and both settings. A decline discards the outstanding question. */
	UFUNCTION(BlueprintCallable, Category="Blazium|Native crashes")
	static EBlaziumCrashState AnswerNativeCrash(FGuid LocalPlayerScope, bool bProjectOptedIn,
		bool bEligibleAdultOutsideClass, bool bPlayerOptedIn, bool bSendReport, bool bIncludeReducedDump);

	/** Call before a player switch or any eligibility/consent change. Does not delete Unreal's own files. */
	UFUNCTION(BlueprintCallable, Category="Blazium|Native crashes")
	static void EndNativeCrashSession();

	UFUNCTION(BlueprintPure, Category="Blazium|Native crashes")
	static EBlaziumCrashState NativeCrashState();
};
