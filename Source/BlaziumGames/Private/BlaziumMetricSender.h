#pragma once

#include "BlaziumEventSender.h"
#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"

// What stands behind FBlaziumMetrics. One for the process.
class FBlaziumMetricSender
{
public:
	struct FOptions
	{
		FString Game;
		FString Build;
		FString Folder;
		FString ApiBase;
		FString Os;
		FString Arch;
		bool bEditor = false;
		bool bDebugBuild = false;
		FBlaziumEventSender::FTransport Transport;
		TFunction<void(const FString&)> Warn;
	};

	static constexpr int32 WindowSeconds = 300;
	static constexpr int32 MaxSeries = 200;
	static constexpr int32 MaxWaiting = 1000;
	static constexpr int32 MaxBatch = 200;

	static FBlaziumMetricSender& Get();
	static int32 Bucket(double Value);

	FString Start(FOptions&& InOptions);
	// Forgets everything in memory. Files stay.
	void Reset();
	void Disable();

	bool Add(const FString& Name, const TCHAR* Type, double Value, const FString& Unit, const FString& AttributesJson);
	bool SetAttributes(const FString& AttributesJson);
	void SetScene(const FString& InScene);

	// The choice that the player gave to SetConsent. Only a clear yes to "performance" counts.
	void Consent(const FString& ChoicesJson, const FString& Answer);
	void Forget();

	// Each frame. It sends when 5 minutes are over.
	void Tick(bool bNow = false);
	void Flush();
	void Save();
	bool IsEnabled() const { return bEnabled; }

private:
	struct FSeries
	{
		FString Head; // everything but the numbers
		bool bDistribution = false;
		int64 Start = 0;
		int64 Count = 0;
		double Sum = 0;
		double Min = 0;
		double Max = 0;
		TMap<int32, int64> Buckets;
	};

	struct FWindow
	{
		FString Id;
		FString Build;
		int64 Saved = 0;
		FString Json;
	};

	// Two attributes or scenes that differ only in capital letters are not the same.
	struct FExactKeys : BaseKeyFuncs<TPair<FString, FSeries>, FString>
	{
		static const FString& GetSetKey(const TPair<FString, FSeries>& Element) { return Element.Key; }
		static bool Matches(const FString& A, const FString& B) { return A.Equals(B, ESearchCase::CaseSensitive); }
		static uint32 GetKeyHash(const FString& Key) { return FCrc::StrCrc32(*Key); }
	};

	bool Allowed();
	void Warn(const FString& Text);
	void Close();
	void Trim();
	void Done(int32 InRun, const TArray<FString>& Ids, const FBlaziumEventSender::FReply& Reply);
	FString File() const;
	void Load();
	void Write();
	void Delete();

	FCriticalSection Gate;
	FOptions Options;
	TMap<FString, FSeries, FDefaultSetAllocator, FExactKeys> Open;
	TArray<FWindow> Waiting;
	TMap<FString, FString> Kinds;
	TSet<FString> Warned;
	TMap<FString, FString> Shared;
	FString Session;
	FString Scene;
	bool bEnabled = false;
	bool bLoaded = false;
	bool bAccepted = false;
	bool bRefused = false;
	bool bSavedYes = false; // read on the game thread, used on every thread
	bool bSending = false;
	bool bHalted = false;
	double WindowEnd = 0;
	double NextSend = 0;
	int32 Failures = 0;
	int32 Run = 0; // moves on with Reset, so a late answer does not count for the next run
};
