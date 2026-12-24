#include "BlaziumScreenshot.h"

#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumScreenshotTest, "Blazium.BugScreenshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlaziumScreenshotTest::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("BlaziumShot"), TEXT(".png"));
	const TArray<uint8> Png = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3, 0 };
	FString Missing;
	TestTrue(TEXT("saved"), FFileHelper::SaveArrayToFile(Png, *Path));
	TestEqual(TEXT("the page gets the picture"), BlaziumScreenshot::Check(Path, 1024, true, Missing), FString(TEXT("data:image/png;base64,iVBORw0KGgoBAgMA")));
	TestEqual(TEXT("the library gets the path"), BlaziumScreenshot::Check(Path, 1024, false, Missing), Path);
	TestEqual(TEXT("nothing is missing"), Missing, FString());
	TestEqual(TEXT("no path, no picture"), BlaziumScreenshot::Check(FString(), 1024, true, Missing) + Missing, FString());

	TestEqual(TEXT("too large"), BlaziumScreenshot::Check(Path, 4, true, Missing), FString());
	TestTrue(TEXT("too large has a reason"), Missing.Contains(TEXT("larger")));
	FFileHelper::SaveStringToFile(TEXT("this is not a picture"), *Path);
	TestEqual(TEXT("wrong kind"), BlaziumScreenshot::Check(Path, 1024, false, Missing), FString());
	TestEqual(TEXT("wrong kind has a reason"), Missing, FString(TEXT("the file is not a PNG, JPEG or WebP")));
	IFileManager::Get().Delete(*Path);
	TestEqual(TEXT("no file"), BlaziumScreenshot::Check(Path, 1024, true, Missing), FString());
	TestEqual(TEXT("no file has a reason"), Missing, FString(TEXT("the file could not be read")));

	TestEqual(TEXT("noted"), BlaziumScreenshot::Note(TEXT("{\"ok\":true}"), Missing), FString(TEXT("{\"screenshot_missing\":\"the file could not be read\",\"ok\":true}")));
	TestEqual(TEXT("noted in an empty object"), BlaziumScreenshot::Note(TEXT("{}"), TEXT("x")), FString(TEXT("{\"screenshot_missing\":\"x\"}")));
	TestEqual(TEXT("unchanged"), BlaziumScreenshot::Note(TEXT("{\"ok\":true}"), FString()), FString(TEXT("{\"ok\":true}")));
	return true;
}

#endif
