#include "BlaziumLogText.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformOutputDevices.h"
#include "HAL/PlatformProcess.h"
#include "Internationalization/Regex.h"
#include "Misc/OutputDeviceRedirector.h"

namespace
{
int64 LogStart = INDEX_NONE;
constexpr int32 MaxLine = 2000; // a longer line is cut, so that no pattern has to give up on it

// The whole line goes.
const TCHAR* const DroppedLines = TEXT("command ?line|metadata set|computer ?(name)?[\"']?\\s*[:=]|\\buser[\"']?\\s*[:=]|user ?(name|id)[\"']?\\s*[:=]|(machine|device|login|account|operating ?system) ?id")
	TEXT("|\\bcpu\\b.{0,20}[:=]|\\bgpu\\b.{0,20}[:=]|processor|microcode|adapter|graphics card|driver ?(version|date)");

struct FRule
{
	const TCHAR* Pattern;
	bool bKeepFirst; // keeps what the first group found
};

const FRule Rules[] = {
	// The options of an address, such as "?Name=" when a player joins. A name can hold spaces, so up to the end.
	{ TEXT("(\\?)[\\w.%-]+=[^\"\\r\\n]*"), true },
	// The value of a start option without "=", such as -password abc, also as an item of a printed list. Not the next option.
	{ TEXT("((?:^|[^\\w\\-])--?(?:[a-z0-9]+[_\\-])*(?:password|passwd|passphrase|pwd|secret|token|key|credentials?|cookie|otp)[\"']?(?:[ \\t]*[=,][ \\t]*|[ \\t]+))")
		TEXT("(?:\"[^\"\\r\\n]*\"|'[^'\\r\\n]*'|-?[^\\s\"',\\-][^\\s\"',]*)"), true },
	{ TEXT("((?:secret|password|passwd|pwd|passphrase)[\"']?\\s*[:=]\\s*[\"']?)[^\"'&;\\r\\n]+"), true },
	{ TEXT("((?:token|key|auth\\w*|session(?:_?id)?|ticket|credentials?|cookie|signature|\\bsig|nonce)[\"']?\\s*[:=]\\s*[\"']?)(?:(?:bearer|basic)\\s+)?[^\\s\"',;&]+"), true },
	{ TEXT("(\\b(?:bearer|basic)\\s+)[\\w\\-.~+/=]{8,}"), true },
	{ TEXT("\\beyJ[\\w\\-.=]+"), false },
	{ TEXT("[\\w.+%-]+@[\\w-]+(?:\\.[\\w-]+)+"), false },
	{ TEXT("([\\\\/](?:users|home)[\\\\/]+)[^\\\\/\\r\\n:*?\"<>|]+"), true },
	// Ids, network addresses, and anything else that is long and has digits like a token.
	{ TEXT("(?<![0-9a-z])[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}(?![0-9a-z])"), false },
	{ TEXT("(?<![0-9a-z])[0-9a-f]{16,}(?![0-9a-z])"), false },
	{ TEXT("(?<![\\d.])\\d{1,3}(?:\\.\\d{1,3}){3}(?![\\d.])"), false },
	{ TEXT("(?<![0-9a-z:])(?:(?:[0-9a-f]{1,4}:){5,7}[0-9a-f]{1,4}|(?:[0-9a-f]{1,4}:){1,6}(?::[0-9a-f]{1,4}){1,6})(?![0-9a-z:])"), false },
	{ TEXT("(?<![0-9a-z])(?:[0-9a-f]{2}-){5}[0-9a-f]{2}(?![0-9a-z])"), false },
	{ TEXT("(?=[a-z+=-]*\\d)[0-9a-z+=-]{32,}"), false },
	{ TEXT("(?=[a-z_+=-]*\\d)[\\w+=-]{48,}"), false },
};

FString Replace(const FString& Text, const FRegexPattern& Pattern, bool bKeepFirst)
{
	FRegexMatcher Matcher(Pattern, Text);
	FString Out;
	int32 At = 0;
	while (Matcher.FindNext())
	{
		const int32 Keep = bKeepFirst ? Matcher.GetCaptureGroupEnding(1) : Matcher.GetMatchBeginning();
		Out += Text.Mid(At, Keep - At) + TEXT("...");
		At = Matcher.GetMatchEnding();
	}
	return At == 0 ? Text : Out + Text.Mid(At);
}

bool Finds(const FRegexPattern& Pattern, const FString& Text)
{
	return FRegexMatcher(Pattern, Text).FindNext();
}
}

void BlaziumLogText::RememberStart()
{
	if (GLog != nullptr)
	{
		GLog->Flush();
	}
	// Through an open file: Windows tells an old size for a file that is still being written.
	const TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*FPlatformOutputDevices::GetAbsoluteLogFilename(), FILEREAD_AllowWrite | FILEREAD_Silent));
	LogStart = File ? File->TotalSize() : INDEX_NONE;
}

int64 BlaziumLogText::GameStart()
{
	return LogStart;
}

TArray<FString> BlaziumLogText::Names()
{
	return { FPlatformProcess::ComputerName(), FPlatformProcess::UserName(false), FPlatformProcess::UserName(true), FPlatformMisc::GetEnvironmentVariable(TEXT("USERDOMAIN")),
		FPlatformMisc::GetLoginId(), FPlatformMisc::GetDeviceId(), FPlatformMisc::GetEpicAccountId(), FPlatformMisc::GetOperatingSystemId(),
		FPlatformMisc::GetCPUBrand().TrimStartAndEnd(), FPlatformMisc::GetPrimaryGPUBrand().TrimStartAndEnd() };
}

FString BlaziumLogText::Clean(const FString& Text, const FString& Home, const TArray<FString>& Names)
{
	const FRegexPattern Drop(DroppedLines, ERegexPatternFlags::CaseInsensitive);
	if (!Finds(Drop, TEXT("Command Line: ")))
	{
		return FString(); // an engine without regular expressions cannot clean the log
	}
	TArray<TPair<FRegexPattern, bool>> Patterns;
	for (const FString& Name : Names)
	{
		if (Name.Len() > 1)
		{
			Patterns.Emplace(FRegexPattern(TEXT("(?<![0-9a-z])\\Q") + Name + TEXT("\\E(?![0-9a-z])"), ERegexPatternFlags::CaseInsensitive), false);
		}
	}
	for (const FRule& Rule : Rules)
	{
		Patterns.Emplace(FRegexPattern(Rule.Pattern, ERegexPatternFlags::CaseInsensitive), Rule.bKeepFirst);
	}
	FString Slashes = Home.Replace(TEXT("\\"), TEXT("/"));
	Slashes.RemoveFromEnd(TEXT("/"));
	const FString Backslashes = Slashes.Replace(TEXT("/"), TEXT("\\"));

	TArray<FString> All;
	Text.ParseIntoArray(All, TEXT("\n"), false);
	TArray<FString> Kept;
	const FRegexPattern Entry(TEXT("^(?:\\[|\\w+: )"));
	bool bDropped = false;
	for (FString& Line : All)
	{
		Line.RemoveFromEnd(TEXT("\r"));
		Line.LeftInline(MaxLine);
		// An entry can go on in the next lines.
		bDropped = Finds(Drop, Line) || (bDropped && !Finds(Entry, Line));
		if (bDropped)
		{
			continue;
		}
		if (Slashes.Len() > 3)
		{
			Line.ReplaceInline(*Slashes, TEXT("~"));
			Line.ReplaceInline(*Backslashes, TEXT("~"));
		}
		for (const TPair<FRegexPattern, bool>& Pattern : Patterns)
		{
			Line = Replace(Line, Pattern.Key, Pattern.Value);
		}
		Kept.Add(Line);
	}
	return FString::Join(Kept, TEXT("\n"));
}

FString BlaziumLogText::End(const FString& Path, int64 From, int32 Limit, const FString& Home, const TArray<FString>& Names)
{
	const TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path, FILEREAD_AllowWrite | FILEREAD_Silent));
	if (!File || From < 0 || From >= File->TotalSize())
	{
		return FString();
	}
	const int64 Size = File->TotalSize();
	const int64 Begin = FMath::Max<int64>(From, Size - Limit);
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(static_cast<int32>(Size - Begin));
	File->Seek(Begin);
	File->Serialize(Bytes.GetData(), Bytes.Num());
	if (File->IsError())
	{
		return FString();
	}
	// Not from the middle of a line. The rest of a line could hold a value without its name.
	const int32 Skip = Begin > From ? Bytes.IndexOfByKey(static_cast<uint8>('\n')) + 1 : 0;
	if (Begin > From && Skip == 0)
	{
		return FString();
	}
	const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + Skip), Bytes.Num() - Skip);
	return Clean(FString::ConstructFromPtrSize(Text.Get(), Text.Length()), Home, Names);
}
