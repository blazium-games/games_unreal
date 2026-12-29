#include "BlaziumGamesModule.h"

#include "BlaziumApi.h"
#include "BlaziumNativeWindows.h"
#include "BlaziumLogText.h"
#include "Engine/Engine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/EngineVersionComparison.h"

IMPLEMENT_MODULE(FBlaziumGamesModule, BlaziumGames)

void FBlaziumGamesModule::StartupModule()
{
	if (GEngine != nullptr && GEngine->IsInitialized())
	{
		BlaziumLogText::RememberStart();
		return;
	}
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	FCoreDelegates::OnPostEngineInit.AddStatic(&BlaziumLogText::RememberStart);
#else
	FCoreDelegates::GetOnPostEngineInit().AddStatic(&BlaziumLogText::RememberStart);
#endif
}

void FBlaziumGamesModule::ShutdownModule()
{
	FBlaziumApi::Get().Release();
	BlaziumNative::Drain();
}
