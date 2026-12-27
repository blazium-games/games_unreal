#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Templates/SharedPointer.h"

class FJsonObject;

// Sends analytics events on platforms without the Blazium library: Android, iOS and macOS.
// Same rules as the library: events except session_alive are on disk before sending, a failed batch is sent again,
// and a refusal deletes what waits together with the random install id. Use it from the game thread.
class FBlaziumEventSender : public TSharedFromThis<FBlaziumEventSender>
{
public:
	struct FReply
	{
		int32 Status = 0;
		FString Body;
		FString RetryAfter;
		FString Etag;
	};
	struct FRequest
	{
		FString Url;
		TMap<FString, FString> Headers;
		FString Body;
		FString Verb = TEXT("POST");
		float Timeout = 30.0f;
	};
	using FTransport = TFunction<void(const FRequest&, TFunction<void(const FReply&)>)>;

	struct FOptions
	{
		FString Game;
		FString Build;
		FString Folder;
		FString ApiBase;
		// os, arch, channel, platform and what else each event says about the device.
		TArray<TPair<FString, FString>> Device;
		bool bRequireConsent = true;
		bool bDebugBuild = false;
		FTransport Transport;
		// Who is signed in to this game, or empty, and a short-lived "events" token of that player, or empty.
		TFunction<FString()> Player;
		TFunction<void(TFunction<void(const FString& Token)>)> Token;
		TFunction<void(const FString&)> Warn;
	};

	static constexpr int32 MaxEventBytes = 4096;
	static constexpr int32 MaxFields = 32;
	static constexpr int32 MaxBatch = 100;
	static constexpr int32 MaxRequestBytes = 256 * 1024;
	static constexpr int64 MaxAge = 7 * 24 * 3600;

	// Only a test changes these.
	static int32 MaxQueueBytes;
	static TFunction<int64()> Now;
	static TFunction<double()> Running; // does not jump when the player changes the date
	static bool bWithoutLibrary;

	// The sender of this game, after ConfigureAnalytics on a platform without the library.
	static TSharedPtr<FBlaziumEventSender> Current;
	static FString Configure(const FString& Game, const FString& Build, bool bRequireConsent);
	static FString NotConfigured();

	explicit FBlaziumEventSender(FOptions&& InOptions);

	FString Record(const FString& Name, const FString& FieldsJson);
	FString StartSession();
	FString EndSession();
	FString SetGlobalFields(const FString& FieldsJson);
	FString SetPlayerGroup(const FString& Group, const FString& Value);
	FString SetConsent(const FString& ChoicesJson);
	static constexpr int32 PlaySessionText = 2;
	FString SetPlaySessionConsent(bool bAllow);
	void SetScene(const FString& Name) { Scene = Name.Left(255); }
	FString Flush();
	FString ResetInstallId();
	FString DeleteMyData();

	// Remote config where the plugin has to ask itself. Same rules as the library: it works after a "no" too, but only
	// a player who agreed gets a share key and can be in a test. The install id is never sent with it.
	FString FetchConfig();
	FString ConfigState() const;
	static FString Sha256(const FString& Text);
	// Somebody may have signed in or out. The values of the group of the player before end at once.
	void SyncPlayer();

	// Call it each frame. It sends when enough waits or enough time has passed.
	void Tick();
	// The app goes to the background. The rest may never run again, so everything is on disk.
	void Pause();
	// After 30 minutes away a new session begins, and the old one ended when the app was left.
	void Resume();

	int32 Waiting() const { return Queue.Num(); }
	FString GetInstallId() const { return InstallId; }
	bool PerformanceAccepted() const { return bDecided && bPerformance; }

private:
	struct FEntry
	{
		FString Name;
		FString Id;
		FString Json;
		int32 Bytes = 0;
		bool bAgreed = false;

		FString DiskLine() const;
		int32 StoredBytes() const;
	};

	FString ApplyConsent(const FString& ChoicesJson, int32 TextVersion);
	bool SessionsAgreed() const { return bDecided && bUsage && ConsentText == PlaySessionText; }
	bool AliveDue() const;
	FString Alive() const;
	void SetSessionDetails(const TSharedRef<FJsonObject>& Event) const;
	bool UsageAllowed() const { return bUsage && (bDecided || !Options.bRequireConsent); }
	bool ErrorsAllowed() const { return bErrors && (bDecided || !Options.bRequireConsent); }

	FString Add(const FString& Name, const TSharedRef<FJsonObject>& Fields, const FString& Session, int64 At, bool bWithGlobals);
	FString EndSessionAt(int64 At);
	void RecoverSession();
	void Forget();
	void Drop(TFunctionRef<bool(const FEntry&)> Which, bool bSave = true);
	void MakeRoom();
	void EnsureInstallId();

	void ConfigTick();
	void AskConfig(const FString& Token, bool bAsked);
	void AskWithToken();
	void OnConfig(int32 Player, bool bAsked, bool bPersonal, const FReply& Reply);
	void NewConfigPlayer();
	bool MayAskForGroup() const { return !ConfigUser.IsEmpty() && UsageAllowed() && !InstallId.IsEmpty() && Options.Token; }
	void ForgetGroup();
	void ForgetTests();
	void LoadConfig();
	void SaveConfig() const;
	void WriteConfig(const FString& Version, const FString& Etag, const TSharedRef<FJsonObject>& Tests, const TSharedRef<FJsonObject>& Values) const;

	void Send();
	void SendNext();
	void OnDeleted(const FReply& Reply);
	void OnBatch(const TArray<FString>& Ids, const FString& FirstName, const FReply& Reply);
	void Wait(const FReply& Reply);
	FRequest Request(const TCHAR* Path, const FString& Body) const;
	FString Batch(TArray<FString>& Ids, FString& FirstName) const;

	void Load();
	void SaveState();
	void SaveQueue();
	FString ConsentJson() const;
	FString Path(const TCHAR* Name) const;
	FString Read(const TCHAR* Name) const;
	bool Write(const TCHAR* Name, const FString& Text) const;
	void Delete(const TCHAR* Name) const;

	FOptions Options;
	FString Dir;

	int32 ConsentText = 0;
	bool bDecided = false;
	bool bCrashes = true;
	bool bErrors = true;
	bool bPerformance = true;
	bool bUsage = true;

	FString InstallId;
	FString SessionId;
	bool bSessionActive = false;
	bool bSessionWanted = false; // starts when the player agrees
	bool bBooted = false;
	int64 SessionStarted = 0;
	int32 SessionErrors = 0;
	double NextAlive = 0;
	FString Scene;
	bool bOpenAgreed = false;
	int64 PausedAt = 0;
	int64 SessionCount = 0;
	int64 PlayedSeconds = 0;
	double LastSaved = 0;
	FString OpenSession; // of an earlier run that did not end
	int64 OpenStarted = 0;
	int64 OpenSeen = 0;
	TArray<TPair<FString, int64>> Attempts; // a map of FString does not tell "W1" from "w1"
	TArray<FString> ToDelete;               // install ids whose data the service must still delete

	TSharedRef<FJsonObject> Globals;
	TSharedRef<FJsonObject> Groups;

	TArray<FEntry> Queue;
	int32 QueueBytes = 0;
	bool bSending = false;
	double LastSend = 0;
	double NextTry = 0;
	int32 Failures = 0;
	int32 BatchLimit = MaxBatch;
	FString Halted;

	TSharedRef<FJsonObject> ConfigValues;
	TSharedRef<FJsonObject> ConfigTests; // test to version
	FString ConfigVersion;
	FString ConfigEtag;
	int32 ConfigRevision = 0;
	int32 ConfigPlayer = 0; // moves on with the install id and the player, so a late answer is not used for another one
	FString ConfigUser; // who is signed in
	bool bConfigGroups = false;   // the last answer said that the game has values for groups
	bool bConfigPersonal = false; // these values were chosen for ConfigUser and are never saved
	bool bConfigToken = false;    // the token is on its way
	bool bConfigWanted = false;
	bool bConfigSending = false;
	double ConfigNext = 0;
};

// Helpers of the sender that the metrics use too.
namespace BlaziumEvents
{
FString Fail(const TCHAR* Code, const FString& Message);
FString Bad(const FString& Message);
TSharedPtr<FJsonObject> Parse(const FString& Json);
FString Text(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key);
FString Id(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key);
FString NewId();
void Http(const FBlaziumEventSender::FRequest& In, TFunction<void(const FBlaziumEventSender::FReply&)> Done);
TArray<TPair<FString, FString>> Device();
}
