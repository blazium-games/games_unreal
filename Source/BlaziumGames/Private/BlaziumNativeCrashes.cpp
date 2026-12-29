#include "BlaziumNativeCrashes.h"
#include "BlaziumNativeWindows.h"
#include "Async/Async.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "HAL/FileManager.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace BlaziumNative
{
	using EState = EBlaziumCrashState;
	static EState State = EState::Disabled;
	static TUniquePtr<FDelivery> Delivery;
	static TUniquePtr<FDelivery> Retiring;

	void Drain()
	{
		// Called only on module shutdown, before unloading the worker's code.
		if (Retiring) { Retiring->Result.Wait(); Retiring.Reset(); }
	}
	static FString Previous, Game, Build, Version, Record;
	static FGuid Player;
	static FDateTime When;
	static uint64 Serial = 0;

	uint64 PendingQuestion(FGuid Scope)
	{
		return State == EState::AwaitingDecision && Player == Scope ? Serial : 0;
	}

	[[maybe_unused]] static bool IsRoot(const FString& S)
	{
		FGuid Id;
		return S.StartsWith(TEXT("UECC-Windows-"), ESearchCase::CaseSensitive) && S.Len()==45 &&
			FGuid::ParseExact(S.Right(32), EGuidFormats::Digits, Id) && Id.IsValid();
	}

	[[maybe_unused]] static bool ReleaseNumber(const FString& S)
	{
		if (S.IsEmpty() || S.Len()>32 || S.StartsWith(TEXT(".")) || S.EndsWith(TEXT(".")) || S.Contains(TEXT(".."))) return false;
		for (TCHAR C : S) if ((C<'0'||C>'9') && C!='.') return false;
		return true;
	}

	// Only inspect the crash belonging to the previous armed execution.
	// Ensures, stale folders and crashes from another build are never candidates.
	[[maybe_unused]] static FString FindPrevious(const FString& Root)
	{
		if (!IsRoot(Root)) return {};
		const FString Base = FPaths::ProjectSavedDir()/TEXT("Crashes");
		TArray<FString> Names;
		IFileManager& Files = IFileManager::Get();
		Files.FindFiles(Names, *(Base/(Root+TEXT("_????"))), false, true);
		Names.Sort();
		for (int32 I=Names.Num()-1; I>=0; --I)
		{
			const FString& Name=Names[I];
			if (!Name.StartsWith(Root+TEXT("_")) || Name.Len()!=Root.Len()+5 || !Name.Right(4).IsNumeric()) continue;
			const FString Path=Base/Name;
			const FString Xml=Path/TEXT("CrashContext.runtime-xml");
			const FString Dump=Path/TEXT("UEMinidump.dmp");
			const int64 Bytes=Files.FileSize(*Xml);
			if (Bytes<=0 || Bytes>4*1024*1024 || Files.FileSize(*Dump)<=0) continue;
			FString Context;
			if (!FFileHelper::LoadFileToString(Context,*Xml) ||
				!Context.Contains(TEXT("<CrashType>Crash</CrashType>"), ESearchCase::CaseSensitive)) continue;
			When=Files.GetTimeStamp(*Dump);
			const FDateTime Now=FDateTime::UtcNow();
			if (When<=Now && Now-When<=FTimespan::FromDays(7)) return Dump;
		}
		return {};
	}

	void ForgetPlayer()
	{
		if (!IsInGameThread()) return;
#if PLATFORM_WINDOWS && defined(_M_X64) && !WITH_EDITOR && !UE_SERVER
		// Explicit sign-out can precede Begin. Never inspect a previous dump here.
		if (Record.IsEmpty() && IsRunningGame() && !IsRunningCommandlet() && !IsRunningDedicatedServer())
			Record=FPaths::ProjectSavedDir()/TEXT("Blazium/NativeCrash.session");
#endif
		UBlaziumNativeCrashes::EndNativeCrashSession();
	}

	void ApplyConsent(const FString& ChoicesJson)
	{
		// The legacy true form enables usage only. No setting grants permission
		// to send a native report or to attach a dump on the player's behalf.
		const FString Raw=ChoicesJson.TrimStartAndEnd();
		if (Raw.Equals(TEXT("true"),ESearchCase::CaseSensitive)) return;
		TSharedPtr<FJsonObject> Choices;
		if (Raw!=TEXT("false") && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw),Choices) &&
			Choices.IsValid())
		{
			if (!Choices->HasField(TEXT("crashes"))) return;
			bool Allowed=false;
			if (Choices->HasTypedField<EJson::Boolean>(TEXT("crashes")) && Choices->TryGetBoolField(TEXT("crashes"),Allowed) && Allowed) return;
		}
		ForgetPlayer();
	}

	static bool Disarm()
	{
		if (Record.IsEmpty()) return true;
		IFileManager& Files=IFileManager::Get();
		const bool bOk=!Files.FileExists(*Record) || Files.Delete(*Record,false,false,true);
		if (bOk) Record.Reset();
		return bOk;
	}
}

EBlaziumCrashState UBlaziumNativeCrashes::BeginNativeCrashSession(FGuid AppId, FGuid BuildId, FGuid LocalPlayerScope,
	FString ReleaseVersion, bool bProjectOptedIn, bool bEligibleAdultOutsideClass, bool bPlayerOptedIn)
{
	using namespace BlaziumNative;
	if (!IsInGameThread()) return EState::Disabled;
	EndNativeCrashSession();
#if PLATFORM_WINDOWS && defined(_M_X64) && !WITH_EDITOR && !UE_SERVER
	if (!Record.IsEmpty() || !IsRunningGame() || IsRunningDedicatedServer() || IsRunningCommandlet()) return State;
	Record=FPaths::ProjectSavedDir()/TEXT("Blazium/NativeCrash.session");
	const bool bAllowed=bProjectOptedIn && bEligibleAdultOutsideClass && bPlayerOptedIn && AppId.IsValid() &&
		BuildId.IsValid() && LocalPlayerScope.IsValid() && ReleaseNumber(ReleaseVersion);
	FString Prior;
	if (bAllowed && IFileManager::Get().FileSize(*Record)>0 && IFileManager::Get().FileSize(*Record)<=512)
		FFileHelper::LoadFileToString(Prior,*Record);
	const FString SessionPath=Record;
	if (!Disarm() || !bAllowed) return State;
	const FString Root=FGenericCrashContext::GetCachedSessionContext().CrashGUIDRoot;
	if (!IsRoot(Root)) return State;
	Game=AppId.ToString(EGuidFormats::DigitsWithHyphensLower);
	Build=BuildId.ToString(EGuidFormats::DigitsWithHyphensLower);
	Player=LocalPlayerScope;
	Version=ReleaseVersion;
	const FString Prefix=Game+TEXT("|")+Build+TEXT("|")+Version+TEXT("|")+Player.ToString()+TEXT("|");
	const FString Last=Prior.StartsWith(Prefix,ESearchCase::CaseSensitive) ? Prior.Mid(Prefix.Len()) : FString();
	Record=SessionPath;
	if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Record),true) ||
		!FFileHelper::SaveStringToFile(Prefix+Root,*Record,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		EndNativeCrashSession();
		return State;
	}
	if (Last!=Root) Previous=FindPrevious(Last);
	++Serial;
	State=Previous.IsEmpty()?EState::Armed:EState::AwaitingDecision;
#endif
	return State;
}

EBlaziumCrashState UBlaziumNativeCrashes::AnswerNativeCrash(FGuid LocalPlayerScope, bool bProjectOptedIn,
	bool bEligibleAdultOutsideClass, bool bPlayerOptedIn, bool bSendReport, bool bIncludeReducedDump)
{
	using namespace BlaziumNative;
	if (!IsInGameThread()) return EState::Disabled;
	if (!bProjectOptedIn || !bEligibleAdultOutsideClass || !bPlayerOptedIn || Player!=LocalPlayerScope)
	{
		EndNativeCrashSession();
		return State;
	}
	const uint64 Expected = PendingQuestion(LocalPlayerScope);
	if (!Expected || Previous.IsEmpty()) return State;
	HideForm();
	// Restoring focus can run game code, including another session for this player.
	if (PendingQuestion(LocalPlayerScope)!=Expected || Previous.IsEmpty()) return State;
	const FString Path=MoveTemp(Previous);
	Previous.Reset();
	if (!bSendReport) return State=EState::Declined;
	if (Retiring && !Retiring->Result.IsReady()) return State=EState::Failed;
	Retiring.Reset();
	Delivery=MakeUnique<FDelivery>();
	Delivery->Game=Game;
	Delivery->Build=Build;
	if (bIncludeReducedDump && !ReduceFile(Path,Delivery->Dump)) Delivery->Dump.Reset();
	const FEngineVersion& Engine=FEngineVersion::Current();
	Delivery->Json=FString::Printf(TEXT("{\"id\":\"%s\",\"os\":\"windows\",\"arch\":\"x86_64\",")
		TEXT("\"anonymous\":true,\"app_version\":\"%s\",\"engine_version\":\"Unreal %u.%u.%u\",")
		TEXT("\"crashed_at\":\"%s\",\"sent_at\":\"%s\",\"reads_upload_refusals\":true,")
		TEXT("\"has_log\":false,\"debug_build\":%s,\"has_dump\":%s}"),
		*FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower),*Version,
		uint32(Engine.GetMajor()),uint32(Engine.GetMinor()),uint32(Engine.GetPatch()),
		*When.ToIso8601(),*FDateTime::UtcNow().ToIso8601(),UE_BUILD_SHIPPING?TEXT("false"):TEXT("true"),
		Delivery->Dump.IsEmpty()?TEXT("false"):TEXT("true"));
	State=EState::Sending;
	Delivery->Result=Async(EAsyncExecution::ThreadPool,[Job=Delivery.Get()](){return Job->Send();});
	return State;
}

EBlaziumCrashState UBlaziumNativeCrashes::NativeCrashState()
{
	using namespace BlaziumNative;
	if (!IsInGameThread()) return EState::Disabled;
	if (Delivery && Delivery->Result.IsReady())
	{
		State=Delivery->Result.Get();
		Delivery.Reset();
	}
	return State;
}

void UBlaziumNativeCrashes::EndNativeCrashSession()
{
	using namespace BlaziumNative;
	if (!IsInGameThread()) return;
	if (Delivery)
	{
		Delivery->Cancel();
		Retiring=MoveTemp(Delivery);
	}
	Disarm();
	Previous.Reset();
	Player.Invalidate();
	Game.Reset();
	Build.Reset();
	Version.Reset();
	State=EState::Disabled;
	HideForm();
}
