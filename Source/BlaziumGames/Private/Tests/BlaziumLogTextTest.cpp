#include "BlaziumLogText.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformOutputDevices.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlaziumLogTextTest, "Blazium.LogText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// All names and values here are invented.
bool FBlaziumLogTextTest::RunTest(const FString& Parameters)
{
	const FString Home = TEXT("C:/Homes/ann.lee/");
	const TArray<FString> Names = { TEXT("ANNS-DESK"), TEXT("Ann Lee"), TEXT("AnnLee"), FString(), TEXT("a1b2c3d4e5f60718293a4b5c6d7e8f90") };
	const FString Boot = TEXT("Log file open, 12/26/26 20:21:01\n")
		TEXT("LogCsvProfiler: Display: Metadata set : commandline=\"\" C:\\Homes\\ann.lee\\Game.uproject -AUTH_PASSWORD=opensesame\"\n")
		TEXT("LogCsvProfiler: Display: Metadata set : loginid=\"a1b2c3d4e5f60718293a4b5c6d7e8f90\"\n")
		TEXT("LogCsvProfiler: Display: Metadata set : cpu=\"AuthenticInvented|Invented Chip 9\"\n")
		TEXT("LogInit: Computer: ANNS-DESK\n")
		TEXT("LogInit: User: AnnLee\n")
		TEXT("LogInit: CPU Page size=4096, Cores=12\n")
		TEXT("LogInit: MachineId=A1B2C3D4E5F60718293A4B5C6D7E8F90\n")
		TEXT("LogInit: DeviceId=device-of-ann\n")
		TEXT("LogInit: LoginId=a1b2c3d4e5f60718293a4b5c6d7e8f90, EpicAccountId=0f1e2d3c4b5a69788796a5b4c3d2e1f0\n")
		TEXT("LogInit: OS: Windows 10 (22H2) [10.0.19045.6937] (), CPU: Invented Chip 9, GPU: Invented Card 5\n")
		TEXT("LogInit: CPU Model ID: 17710, microcode revision: 0\n")
		TEXT("LogInit: Command Line: -AUTH_LOGIN=ann -AUTH_PASSWORD=opensesame\n -more=opensesame\n")
		TEXT("LogD3D12RHI: Found D3D12 adapter 0: Invented Card 5\n");
	const FString Game = TEXT("[2026.12.27-03.21.11:536][  0]LogTemp: opened the chest\n")
		TEXT("[2026.12.27-03.21.12:001][ 12]LogTemp: Error: door 3 at X=12.5 Y=-3.25 Z=100.0, code 126\n")
		TEXT("[2026.12.27-03.21.12:002][ 12]LogOutputDevice: Error: [Callstack] 0x00007ff6a1b2c3d4 Game.exe!ADoor::Open() [Door.cpp:41]\n")
		TEXT("[2026.12.27-03.21.12:003][ 12]LogStreaming: Warning: /Game/Maps/Level_03.Level_03 took 0.047 seconds");
	const FString Later = TEXT("\n[2026.12.27-03.21.13:000][ 20]LogNet: Browse: 203.0.113.7/Game/Maps/Level_03?Name=Ann Lee?key=opensesame\n")
		TEXT("[2026.12.27-03.21.13:001][ 20]LogNet: Login request: ?Name=Ann userId: NULL:ANNS-DESK-A1B2C3D4E5F60718293A4B5C6D7E8F90 platform: NULL\n")
		TEXT("[2026.12.27-03.21.13:002][ 20]LogTemp: saved C:\\Homes\\ann.lee\\save.dat for Ann Lee on anns-desk\n")
		TEXT("[2026.12.27-03.21.13:003][ 20]LogTemp: copied E:\\Users\\ann.lee\\a.dat to /home/annlee/a.dat\n")
		TEXT("[2026.12.27-03.21.13:004][ 20]LogHttp: GET https://example.test/v1/me?access_token=opensesame&x=1\n")
		TEXT("[2026.12.27-03.21.13:005][ 20]LogHttp: Authorization: Bearer opensesame1234\n")
		TEXT("[2026.12.27-03.21.13:006][ 20]LogTemp: session eyJhbGciOiJub25lIn0.eyJzdWIiOiJhbm4ifQ.opensesame\n")
		TEXT("[2026.12.27-03.21.13:007][ 20]LogTemp: api_key = 'opensesame', password: open sesame\n")
		TEXT("[2026.12.27-03.21.13:008][ 20]LogTemp: mail ann.lee@example.test, steam 76561190000000001, fe80::1ff:fe23:4567:890a, 0a-1b-2c-3d-4e-5f\n")
		TEXT("[2026.12.27-03.21.13:009][ 20]LogTemp: opaque Zq8Xw2Lm5Np7Rt1Vb4Kc9Hd3Gf6Js0Ya end");
	const TCHAR* const Private[] = { TEXT("ann"), TEXT("opensesame"), TEXT("open sesame"), TEXT("a1b2c3d4e5"), TEXT("0f1e2d3c"), TEXT("Invented"), TEXT("17710"), TEXT("203.0.113"), TEXT("eyJ"), TEXT("76561190"),
		TEXT("fe23"), TEXT("0a-1b"), TEXT("Zq8X"), TEXT("example.test,") };
	const auto Safe = [this, &Private](const FString& What, const FString& Text)
	{
		for (const TCHAR* const Value : Private)
		{
			TestFalse(What + TEXT(" holds ") + Value, Text.Contains(Value));
		}
	};

	const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("BlaziumLog"), TEXT(".log"));
	const auto Save = [this, &Path](const FString& Text)
	{
		TestTrue(TEXT("saved"), FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	};
	constexpr int32 Limit = 64 * 1024;

	// A short game: only its own lines, unchanged.
	Save(Boot + Game);
	TestEqual(TEXT("a short log"), BlaziumLogText::End(Path, Boot.Len(), Limit, Home, Names), Game);
	TestEqual(TEXT("nobody knows where the game starts"), BlaziumLogText::End(Path, INDEX_NONE, Limit, Home, Names), FString());
	TestEqual(TEXT("another, shorter file"), BlaziumLogText::End(Path, 1000000, Limit, Home, Names), FString());

	// The same values come back in later lines.
	Save(Boot + Game + Later);
	FString Text = BlaziumLogText::End(Path, Boot.Len(), Limit, Home, Names);
	Safe(TEXT("a short log"), Text);
	TestTrue(TEXT("the rest stays"), Text.StartsWith(Game) && Text.Contains(TEXT("saved ~\\save.dat for ... on ...")) && Text.EndsWith(TEXT("opaque ... end")));

	// A long game.
	FString Long = Boot;
	while (Long.Len() < Limit * 2)
	{
		Long += TEXT("[2026.12.27-03.21.11:536][  0]LogTemp: another line\n");
	}
	Save(Long + Game + Later);
	Text = BlaziumLogText::End(Path, Boot.Len(), Limit, Home, Names);
	Safe(TEXT("a long log"), Text);
	TestTrue(TEXT("the last lines, from the start of a line"), Text.Len() > Limit / 2 && Text.Len() <= Limit && Text.StartsWith(TEXT("[2026")) && Text.Contains(Game));

	// Even if an engine wrote its start block again later.
	Text = BlaziumLogText::Clean(Boot + Game, Home, Names);
	Safe(TEXT("the start block"), Text);
	TestTrue(TEXT("the game's lines stay"), Text.EndsWith(Game));
	TestTrue(TEXT("a very long line is cut"), BlaziumLogText::Clean(FString::ChrN(5000, TEXT('x')), Home, Names).Len() <= 2000);

	// Start options, as in the test of Blazium Engine. A name of two letters goes too.
	const TCHAR* const Options[][2] = {
		{ TEXT("game --password hunter2 --level 3"), TEXT("game --password ... --level 3") },
		{ TEXT("game --token abc -secret def"), TEXT("game --token ... -secret ...") },
		{ TEXT("--api-key 'a b' --auth_token \"c d\""), TEXT("--api-key ... --auth_token ...") },
		{ TEXT("[\"--token\", \"abc\", \"--fullscreen\"]"), TEXT("[\"--token\", ..., \"--fullscreen\"]") },
		{ TEXT("--token --fullscreen"), TEXT("--token --fullscreen") },
		{ TEXT("--keyboard fr --monkey 2"), TEXT("--keyboard fr --monkey 2") },
		{ TEXT("Unexpected token - password reset failed"), TEXT("Unexpected token - password reset failed") },
		{ TEXT("Al and pal"), TEXT("... and pal") },
	};
	for (const TCHAR* const* const Option : Options)
	{
		TestEqual(FString(TEXT("a start option: ")) + Option[0], BlaziumLogText::Clean(Option[0], FString(), { TEXT("al") }), FString(Option[1]));
	}

	// A log that the game itself hands over keeps its lines and ordinary words. TestEqual compares FString without capitals.
	const TCHAR* const Own[][2] = {
		{ TEXT("Hello marigold, on Mari-Desktop."), TEXT("Hello ..., on ....") },
		{ TEXT("marigolds grow, Marigold_2 too"), TEXT("marigolds grow, ..._2 too") },
		{ TEXT("/root/Main user://logs/game.log localhost"), TEXT("/root/Main user://logs/game.log localhost") },
		{ TEXT("al sent x to Al, also AL and pal"), TEXT("... sent x to Al, also AL and pal") },
		{ TEXT("open E:\\Profiles\\Mari Gold\\save.dat"), TEXT("open ...\\save.dat") },
		{ TEXT("open e:/profiles/mari gold/save.dat"), TEXT("open .../save.dat") },
		{ TEXT("{\"p\":\"E:\\\\Profiles\\\\Mari Gold\\\\x\"}"), TEXT("{\"p\":\"...\\\\x\"}") },
		{ TEXT("E:/Profiles/Marigolden/x"), TEXT("E:/Profiles/Marigolden/x") },
		{ TEXT("Mari Gold is here"), TEXT("... is here") },
		{ TEXT("game --password hunter2 --level 3"), TEXT("game --password ... --level 3") },
		{ TEXT("cpu: 9, userId: 5, door 3"), TEXT("cpu: 9, userId: 5, door 3") },
	};
	for (const TCHAR* const* const Line : Own)
	{
		const FString Cleaned = BlaziumLogText::CleanNames(Line[0], TEXT("E:\\Profiles\\Mari Gold"), { TEXT("Marigold"), TEXT("al"), TEXT("x"), TEXT("MARI-DESKTOP"), TEXT("root"), TEXT("user"), TEXT("localhost"), FString() });
		TestTrue(FString(TEXT("a log of the game: ")) + Line[0] + TEXT(" became ") + Cleaned, Cleaned.Equals(Line[1], ESearchCase::CaseSensitive));
	}
	TestTrue(TEXT("a home folder below the root"), BlaziumLogText::CleanNames(TEXT("no file /root/a"), TEXT("/root"), {}) == TEXT("no file /root/a"));
	IFileManager::Get().Delete(*Path);
	TestEqual(TEXT("no file"), BlaziumLogText::End(Path, 0, Limit, Home, Names), FString());

	// The log of this very run.
	Text = BlaziumLogText::End(FPlatformOutputDevices::GetAbsoluteLogFilename(), BlaziumLogText::GameStart(), 16 * Limit, FPlatformProcess::UserHomeDir(), BlaziumLogText::Names());
	TestTrue(TEXT("the start of the game is known"), BlaziumLogText::GameStart() > 0 && !Text.IsEmpty());
	TestFalse(TEXT("the log of this run names the computer"), Text.Contains(FPlatformProcess::ComputerName()));
	TestFalse(TEXT("the log of this run names the user"), Text.Contains(FPlatformProcess::UserName(false)));
	TestFalse(TEXT("the log of this run has the start block"), Text.Contains(TEXT("MachineId")) || Text.Contains(TEXT("Command Line")) || Text.Contains(FPlatformMisc::GetLoginId()));
	return true;
}

#endif
