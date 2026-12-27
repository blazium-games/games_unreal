#include "BlaziumBugAnswer.h"

#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumBugFormTest, "Blazium.BugForm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlaziumBugFormTest::RunTest(const FString& Parameters)
{
	FBlaziumBugResult Result = BlaziumBugAnswer::Read(TEXT("{\"ok\":true,\"bug_uid\":\"bug_1\",\"signed_in\":true,\"screenshot_sent\":true}"), true, false);
	TestTrue(TEXT("sent"), Result.State == EBlaziumBugState::Sent && Result.BugUid == TEXT("bug_1") && !Result.bPictureMissing);
	Result = BlaziumBugAnswer::Read(TEXT("{\"ok\":true,\"screenshot_sent\":false}"), true, false);
	TestTrue(TEXT("sent without the picture"), Result.State == EBlaziumBugState::Sent && Result.bPictureMissing);
	Result = BlaziumBugAnswer::Read(TEXT("{\"ok\":true,\"screenshot_sent\":false}"), false, false);
	TestFalse(TEXT("the player sent no picture"), Result.bPictureMissing);
	Result = BlaziumBugAnswer::Read(TEXT("{\"ok\":true,\"bug_uid\":\"bug_2\"}"), true, false);
	TestFalse(TEXT("the launcher does not mention the picture"), Result.bPictureMissing);
	Result = BlaziumBugAnswer::Read(TEXT("{\"ok\":true,\"saved\":true,\"waiting\":1,\"screenshot_saved\":true}"), true, true);
	TestTrue(TEXT("kept for later"), Result.State == EBlaziumBugState::Saved && !Result.bPictureMissing);
	Result = BlaziumBugAnswer::Read(TEXT("{\"ok\":false,\"code\":\"4033\",\"error\":\"your account cannot send reports\"}"), true, false);
	TestTrue(TEXT("a refusal gives its reason"), Result.State == EBlaziumBugState::Failed && Result.Code == TEXT("4033") && Result.Error == TEXT("your account cannot send reports"));
	Result = BlaziumBugAnswer::Read(FString(), false, false);
	TestTrue(TEXT("no library"), Result.State == EBlaziumBugState::Failed && Result.Code == TEXT("not_available") && Result.Error.IsEmpty());

	FBlaziumBugFormOptions Options;
	TestFalse(TEXT("no note from the game"), BlaziumBugAnswer::DetailsLabel(Options).ToString().Contains(TEXT("note from the game")));
	Options.ExtraDetails = TEXT("level: 3");
	TestTrue(TEXT("a note from the game"), BlaziumBugAnswer::DetailsLabel(Options).ToString().EndsWith(TEXT("last log lines, and a note from the game)")));

	const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("BlaziumLog"), TEXT(".log"));
	TestTrue(TEXT("saved"), FFileHelper::SaveStringToFile(TEXT("first line\nopened C:\\Homes\\ann\\save.dat\nand C:/Homes/ann/x"), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	TestEqual(TEXT("whole log"), BlaziumBugAnswer::LogEnd(Path, 1000, TEXT("C:/Homes/ann/")), FString(TEXT("first line\nopened ~\\save.dat\nand ~/x")));
	TestEqual(TEXT("the end of it, from the start of a line"), BlaziumBugAnswer::LogEnd(Path, 30, TEXT("C:/Homes/ann/")), FString(TEXT("and ~/x")));
	IFileManager::Get().Delete(*Path);
	TestEqual(TEXT("no file"), BlaziumBugAnswer::LogEnd(Path, 1000, FString()), FString());
	return true;
}

#endif
