#pragma once

#include "CoreMinimal.h"

#ifndef BLAZIUM_WEB
#define BLAZIUM_WEB 0
#endif

// In-page backend for HTML5, WebGPU and Wasm. Win64 and Linux keep the native library.
// godotCall names and the token POST live in the dispatch table in the cpp.
class FBlaziumWebBackend
{
public:
	static FBlaziumWebBackend& Get();

	// https://{app_id}.discordsays.com/.proxy/blazium/token when an application id is set,
	// otherwise the https origin plus /blazium/token. Empty when there is no usable host.
	static FString TokenUrl(const FString& Origin, const FString& ApplicationId);
	// Only "sapi" and "lobby".
	static bool AllowedAudience(const FString& Audience);
	static FString EscapeJson(const FString& Value);

	void SetApplicationId(const FString& ApplicationId);
	bool HasHost() const;
#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	bool IsListeningForChat() const { return bListeningForChat; }
	void StopListeningForChat() { bListeningForChat = false; }
#endif
	FString Dispatch(const FString& ApiName, const FString& ParamsJson);
	FString RequestToken(const FString& Audience);
	void ForgetTokens();
	// One call sends one event. The same event twice in a row is two events, not a read of the first reply.
	FString RecordEvent(const FString& Name, const FString& FieldsJson);
	// session_start for the build the page is running. The ids are kept for the run, so a repeated
	// call reads the reply or sends the same event again, which the service stores once.
	FString RecordStandardEvents(const FString& BuildId);
	static FString FieldsUnsupported();
	// The page's own analytics, which keeps the player's choice. RecordEvent does not ask for it.
	FString TrackEvent(const FString& Name, const FString& FieldsJson);
	FString SetGlobalFields(const FString& FieldsJson);
	// The page has one choice, usage. A refusal of error events is kept in the browser.
	FString SetConsent(const FString& ChoicesJson);
	// Sends a call each time, also when the same call was answered before.
	FString Send(const TCHAR* ApiName, const FString& ParamsJson);
#if WITH_DEV_AUTOMATION_TESTS
	// Stands in for window.Blazium: method, params, request id. Answer with Complete.
	static TFunction<void(const FString&, const FString&, int32)> TestHost;
	// Stands in for the browser's storage, see BlaziumWeb_ErrorsRefused.
	static TFunction<int32(int32)> TestErrorsStore;
	// As after a reload of the page.
	void ReloadChoice() { ErrorsRefused.Reset(); }
#endif
	void CallMapped(const FString& ApiName, const FString& ParamsJson, TFunction<void(const FString&)> Done);
	void Complete(int32 RequestId, const FString& Reply);

private:
	FBlaziumWebBackend() = default;
	FBlaziumWebBackend(const FBlaziumWebBackend&) = delete;
	FBlaziumWebBackend& operator=(const FBlaziumWebBackend&) = delete;

	static FString Fail(const FString& Code, const FString& Message);
	static FString SanitizeAppId(const FString& ApplicationId);
	static FString ApplicationIdFromHost(const FString& HostName);
	static FString AudienceFrom(const FString& ParamsJson);

	FString EffectiveAppId() const;
	FString ReadOrigin() const;
	FString ReadHostName() const;
	FString PostToken(const FString& Url, const FString& Audience) const;
	FString BeginCall(const TCHAR* Godot, const FString& Params);
	FString CallAsync(const FString& Method, const FString& Params, const FString& Key, TFunction<void(const FString&)> UserDone);

	struct FWebToken
	{
		FString Token;
		int64 Until = 0;
		int32 ExpiresIn = 0;
	};

	struct FPendingCall
	{
		int32 Id = 0;
		TFunction<void(const FString&)> Run;
	};

	struct FGate
	{
		bool bInside = true;
		bool bDone = false;
		FString Reply;
	};

#if BLAZIUM_WEB && defined(__EMSCRIPTEN__)
	bool bListeningForChat = false;
#endif
	FString StoredAppId;
	// 1 saves the refusal in the browser, 0 removes it and -1 reads it.
	static int32 StoreErrorsRefused(int32 Value);
	void RefuseErrors(bool bRefused);
	TOptional<bool> ErrorsRefused;
	// This run's session_start.
	FString LaunchRequestId;
	FString LaunchEventId;
	FString LaunchSessionId;
	int64 LaunchTime = 0;
	int32 Epoch = 1;
	int32 NextId = 1;
	TMap<FString, FWebToken> Tokens;
	TMap<FString, FString> Replies;
	TSet<FString> InFlight;
	TArray<FPendingCall> Pending;
};
