#include "BlaziumNativeWindows.h"

#if PLATFORM_WINDOWS && defined(_M_X64)
#include "BlaziumMinidump.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include <winhttp.h>
#include "Windows/HideWindowsPlatformTypes.h"

namespace BlaziumNative
{
	// Read the identity from the executing image, never from a path in the dump.
	static bool CurrentImage(BlaziumMinidump::Image& Game)
	{
		const auto* Base=reinterpret_cast<const uint8*>(GetModuleHandleW(nullptr));
		if (!Base) return false;
		const auto* Dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(Base);
		const auto* Nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(Base+Dos->e_lfanew);
		if (Nt->Signature!=IMAGE_NT_SIGNATURE || Nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64) return false;
		Game.Name=TCHAR_TO_UTF8(FPlatformProcess::ExecutableName(false));
		Game.Size=Nt->OptionalHeader.SizeOfImage;
		const IMAGE_SECTION_HEADER* Section=IMAGE_FIRST_SECTION(Nt);
		for (int32 I=0; I<Nt->FileHeader.NumberOfSections; ++I)
		{
			if (Section[I].Characteristics & IMAGE_SCN_MEM_EXECUTE)
				Game.Code.emplace_back(Section[I].VirtualAddress,Section[I].VirtualAddress+Section[I].Misc.VirtualSize);
		}
		const auto& Table=Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
		if (!Table.VirtualAddress || Table.VirtualAddress>=Game.Size || Table.Size>Game.Size-Table.VirtualAddress) return false;
		const auto* Dir=reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(Base+Table.VirtualAddress);
		for (size_t I=0; I<Table.Size/sizeof(IMAGE_DEBUG_DIRECTORY); ++I)
		{
			const uint32 At=Dir[I].AddressOfRawData;
			if (Dir[I].Type!=IMAGE_DEBUG_TYPE_CODEVIEW || Dir[I].SizeOfData<24 || At>=Game.Size || Game.Size-At<24) continue;
			if (FMemory::Memcmp(Base+At,"RSDS",4)) continue;
			FMemory::Memcpy(Game.CodeView,Base+At+4,20);
			return !Game.Code.empty() && BlaziumMinidump::SafeLeaf(Game.Name);
		}
		return false;
	}

	bool Identifiable(const TArray<uint8>& Data)
	{
		const FString User=FPlatformProcess::UserName(false);
		const FString Machine=FPlatformProcess::ComputerName();
		if (User.IsEmpty() || Machine.IsEmpty()) return true;
		// Compare at every byte offset, including unaligned UTF-16LE strings.
		for (const FString& Marker : {User, Machine, FString(TEXT(":\\")), FString(TEXT(":/")),
			FString(TEXT("\\Users\\")),FString(TEXT("Users/")),FString(TEXT("-UserDir="))})
		{
			const FTCHARToUTF8 Utf8(*Marker);
			for (int32 I=0; I<Data.Num(); ++I)
			{
				if (I+Utf8.Length()<=Data.Num() &&
					FCStringAnsi::Strnicmp(reinterpret_cast<const ANSICHAR*>(Data.GetData()+I),
						reinterpret_cast<const ANSICHAR*>(Utf8.Get()),Utf8.Length())==0) return true;
				if (I+2*Marker.Len()>Data.Num()) continue;
				int32 J=0;
				for (; J<Marker.Len(); ++J)
				{
					const TCHAR C=TCHAR(Data[I+2*J] | (uint16(Data[I+2*J+1])<<8));
					if (FChar::ToLower(C)!=FChar::ToLower(Marker[J])) break;
				}
				if (J==Marker.Len()) return true;
			}
		}
		return false;
	}

	bool ReduceFile(const FString& Path,TArray<uint8>& Output)
	{
		Output.Reset();
		BlaziumMinidump::Image Game;
		if (!CurrentImage(Game)) return false;
		TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path,FILEREAD_Silent));
		if (!File || File->TotalSize()<=0 || File->TotalSize()>int64(BlaziumMinidump::Limit)) return false;
		BlaziumMinidump::Bytes Raw(static_cast<size_t>(File->TotalSize()));
		File->Serialize(Raw.data(),Raw.size());
		if (File->IsError()) return false;
		const auto Small=BlaziumMinidump::Reduce(Raw,Game);
		FMemory::Memzero(Raw.data(),Raw.size());
		if (Small.empty() || Small.size()>65536) return false;
		Output.Append(Small.data(),static_cast<int32>(Small.size()));
		if (Identifiable(Output)) { Output.Reset(); return false; }
		return true;
	}

	struct FHandle
	{
		HINTERNET Value;
		explicit FHandle(HINTERNET In) : Value(In) {}
		FHandle(const FHandle&)=delete;
		~FHandle() { if (Value) WinHttpCloseHandle(Value); }
	};

	void FDelivery::Cancel()
	{
		// The worker alone owns synchronous WinHTTP handles. A request already
		// handed to the OS cannot be recalled. Do not start any further stage.
		Cancelled=true;
	}

	[[maybe_unused]] static int32 Transfer(FDelivery& Job,bool bAttachment,const FString& Path,TArray<uint8>& Body,FString& Reply)
	{
		if (Job.Cancelled || Body.IsEmpty() || Body.Num()>65536 || Identifiable(Body)) return 0;
		FHandle Session(WinHttpOpen(L"BlaziumNative/1",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0));
		if (!Session.Value || !WinHttpSetTimeouts(Session.Value,5000,5000,5000,5000)) return 0;
		const WCHAR* Host=bAttachment ? L"uploader.blazium.online" : L"api.blazium.online";
		FHandle Connection(WinHttpConnect(Session.Value,Host,INTERNET_DEFAULT_HTTPS_PORT,0));
		if (!Connection.Value) return 0;
		HINTERNET Handle=WinHttpOpenRequest(Connection.Value,bAttachment?L"PUT":L"POST",*Path,nullptr,nullptr,
			WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE);
		if (!Handle) return 0;
		DWORD Disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
		if (!WinHttpSetOption(Handle,WINHTTP_OPTION_DISABLE_FEATURE,&Disabled,sizeof(Disabled)))
		{
			WinHttpCloseHandle(Handle);
			return 0;
		}
		FHandle Owned(Handle);
		if (Job.Cancelled) return 0;
		const FString Headers=bAttachment ? FString(TEXT("Content-Type: application/octet-stream\r\n")) :
			FString::Printf(TEXT("Content-Type: application/json\r\nX-App-Id: %s\r\nX-Build-Id: %s\r\n"),*Job.Game,*Job.Build);
		DWORD Status=0, Size=sizeof(Status);
		if (!Job.Cancelled && WinHttpSendRequest(Handle,*Headers,DWORD(-1),Body.GetData(),Body.Num(),Body.Num(),0) &&
			!Job.Cancelled && WinHttpReceiveResponse(Handle,nullptr) && !Job.Cancelled &&
			WinHttpQueryHeaders(Handle,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&Status,&Size,nullptr))
		{
			if (Status>=200 && Status<300)
			{
				TArray<uint8> Bytes;
				uint8 Buffer[2048];
				DWORD N=0;
				const double Deadline=FPlatformTime::Seconds()+6.0;
				while (!Job.Cancelled)
				{
					if (FPlatformTime::Seconds()>Deadline || !WinHttpReadData(Handle,Buffer,sizeof(Buffer),&N) || Bytes.Num()+N>16384) { Status=0; break; }
					if (!N) break;
					Bytes.Append(Buffer,N);
				}
				if (Bytes.Num() && !Bytes.Contains(0)) { Bytes.Add(0); Reply=UTF8_TO_TCHAR(Bytes.GetData()); }
			}
		}
		else Status=0;
		return Job.Cancelled ? 0 : int32(Status);
	}

	static FString Offer(const TSharedPtr<FJsonObject>& Response,int32 Size)
	{
		const TSharedPtr<FJsonObject> *Uploads=nullptr, *Dump=nullptr;
		FString Kind,Method,Url,Expiry;
		FDateTime Until;
		double Limit=0;
		const FString Prefix=TEXT("https://uploader.blazium.online/api/v1/public/crash/");
		if (Response->HasField(TEXT("uploads_refused")) || !Response->TryGetObjectField(TEXT("uploads"),Uploads) ||
			!(*Uploads)->TryGetObjectField(TEXT("dump"),Dump) || !(*Dump)->TryGetStringField(TEXT("kind"),Kind) || Kind!=TEXT("dump") ||
			!(*Dump)->TryGetStringField(TEXT("method"),Method) || Method!=TEXT("PUT") ||
			!(*Dump)->TryGetNumberField(TEXT("max_bytes"),Limit) || !(Limit>=Size) ||
			!(*Dump)->TryGetStringField(TEXT("expires_at"),Expiry) || !FDateTime::ParseIso8601(*Expiry,Until) || Until<=FDateTime::UtcNow() ||
			!(*Dump)->TryGetStringField(TEXT("url"),Url) || !Url.StartsWith(Prefix,ESearchCase::CaseSensitive) ||
			Url.Len()!=Prefix.Len()+48) return {};
		for (TCHAR C:Url.Right(48)) if ((C<'a'||C>'f') && (C<'0'||C>'9')) return {};
		return TEXT("/api/v1/public/crash/")+Url.Right(48);
	}

#if defined(BLAZIUM_NATIVE_CRASH_FIXTURE) && BLAZIUM_NATIVE_CRASH_FIXTURE
	extern int32 ExchangeNativeCrashFixture(bool,const FString&,const TArray<uint8>&,const FString&,const FString&,FString&);
#endif
	EBlaziumCrashState FDelivery::Send()
	{
		using EState=EBlaziumCrashState;
		const FTCHARToUTF8 Utf8(*Json);
		TArray<uint8> Body;
		Body.Append(reinterpret_cast<const uint8*>(Utf8.Get()),Utf8.Length());
		if (Cancelled || Identifiable(Body)) return EState::Failed;
		FString Reply;
#if defined(BLAZIUM_NATIVE_CRASH_FIXTURE) && BLAZIUM_NATIVE_CRASH_FIXTURE
		// Standalone integration harness. There is no configurable host or file sink in production.
		const auto Exchange=[&](bool File,const FString& Path,TArray<uint8>& Bytes)
		{
			return ExchangeNativeCrashFixture(File,Path,Bytes,Game,Build,Reply);
		};
#else
		const auto Exchange=[&](bool File,const FString& Path,TArray<uint8>& Bytes)
		{
			return Transfer(*this,File,Path,Bytes,Reply);
		};
#endif
		const int32 Status=Exchange(false,TEXT("/api/v1/public/crashes"),Body);
		TSharedPtr<FJsonObject> Data;
		bool bOK=false;
		FString Actual,ReportId;
		if (Cancelled || (Status!=200 && Status!=201) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Reply),Data) || !Data.IsValid() ||
			!Data->TryGetBoolField(TEXT("ok"),bOK) || !bOK || !Data->TryGetStringField(TEXT("build_id"),Actual) ||
			Actual!=Build || !Data->TryGetStringField(TEXT("id"),ReportId) || ReportId.IsEmpty()) return EState::Failed;
		const FString Path=Offer(Data,Dump.Num());
		if (Dump.IsEmpty() || Path.IsEmpty() || Cancelled) return EState::SentDetails;
		Reply.Reset();
		const int32 UploadStatus=Exchange(true,Path,Dump);
		TSharedPtr<FJsonObject> Ack;
		FString Confirmed,Kind;
		double Accepted=0;
		return !Cancelled && UploadStatus==200 && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Reply),Ack) &&
			Ack.IsValid() && Ack->TryGetBoolField(TEXT("ok"),bOK) && bOK &&
			Ack->TryGetStringField(TEXT("report_uid"),Confirmed) && Confirmed==ReportId &&
			Ack->TryGetStringField(TEXT("kind"),Kind) && Kind==TEXT("dump") &&
			Ack->TryGetNumberField(TEXT("bytes"),Accepted) && Accepted==Dump.Num() ? EState::SentWithDump : EState::SentDetails;
	}
}
#else
namespace BlaziumNative
{
	void FDelivery::Cancel() {}
	EBlaziumCrashState FDelivery::Send() { return EBlaziumCrashState::Disabled; }
	bool ReduceFile(const FString&,TArray<uint8>&) { return false; }
}
#endif
