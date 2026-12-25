#include "BlaziumScreenshot.h"

#include "HAL/FileManager.h"
#include "Misc/Base64.h"
#include "Serialization/Archive.h"
#include "Templates/UniquePtr.h"

FString BlaziumScreenshot::Check(const FString& Path, int64 Limit, bool bInline, FString& OutMissing)
{
	if (Path.IsEmpty())
	{
		return FString();
	}
	const TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path));
	if (!File)
	{
		OutMissing = TEXT("the file could not be read");
		return FString();
	}
	const int64 Size = File->TotalSize();
	if (Size > Limit)
	{
		OutMissing = FString::Printf(TEXT("the file is larger than %d MiB"), static_cast<int32>(Limit / (1024 * 1024)));
		return FString();
	}
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(static_cast<int32>(bInline ? Size : FMath::Min<int64>(Size, 12)));
	File->Serialize(Bytes.GetData(), Bytes.Num());
	if (File->IsError())
	{
		OutMissing = TEXT("the file could not be read");
		return FString();
	}
	const TCHAR* Type = nullptr;
	if (Bytes.Num() >= 12)
	{
		const uint8* Head = Bytes.GetData();
		if (FMemory::Memcmp(Head, "\x89PNG\r\n\x1a\n", 8) == 0)
		{
			Type = TEXT("png");
		}
		else if (FMemory::Memcmp(Head, "\xff\xd8\xff", 3) == 0)
		{
			Type = TEXT("jpeg");
		}
		else if (FMemory::Memcmp(Head, "RIFF", 4) == 0 && FMemory::Memcmp(Head + 8, "WEBP", 4) == 0)
		{
			Type = TEXT("webp");
		}
	}
	if (Type == nullptr)
	{
		OutMissing = TEXT("the file is not a PNG, JPEG or WebP");
		return FString();
	}
	return bInline ? FString(TEXT("data:image/")) + Type + TEXT(";base64,") + FBase64::Encode(Bytes) : Path;
}

FString BlaziumScreenshot::Note(const FString& Reply, const FString& Missing)
{
	if (Missing.IsEmpty() || !Reply.StartsWith(TEXT("{")))
	{
		return Reply;
	}
	const FString Rest = Reply.Mid(1);
	return FString(TEXT("{\"screenshot_missing\":\"")) + Missing + TEXT("\"") + (Rest.StartsWith(TEXT("}")) ? TEXT("") : TEXT(",")) + Rest;
}
