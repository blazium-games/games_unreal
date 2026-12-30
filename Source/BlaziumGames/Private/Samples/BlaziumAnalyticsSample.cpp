#include "BlaziumAnalyticsSample.h"

#include "BlaziumApi.h"
#include "BlaziumTestMode.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogBlaziumSample, Log, All);

static const TCHAR* const SampleSection = TEXT("BlaziumAnalyticsSample");
static const TCHAR* const SampleChoice = TEXT("Allowed");

void ABlaziumAnalyticsSample::BeginPlay()
{
	Super::BeginPlay();
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (Viewport == nullptr)
	{
		return;
	}
	// In test mode the editor sends the events itself. A game on Windows or Linux needs the library.
	if (!FBlaziumTestMode::IsEnabled() && !FBlaziumApi::Get().IsClientSession())
	{
		FString Error;
		bOpenedClient = FBlaziumApi::Get().InitClient(Error) == EBlaziumInitResult::OK;
		if (!Error.IsEmpty())
		{
			Say(TEXT("InitClient: ") + Error);
		}
	}

	Panel = SNew(SDPIScaler).DPIScale_Lambda([Weak = TWeakObjectPtr<UGameViewportClient>(Viewport)]()
	{
		// Unreal makes everything smaller in a small window. Keep the text readable.
		FVector2D Size(1280, 720);
		if (Weak.IsValid())
		{
			Weak->GetViewportSize(Size);
		}
		const float Game = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
		return FMath::Max(1.f, static_cast<float>(FMath::Min(Size.X, Size.Y)) / 900.f) / FMath::Max(Game, 0.01f);
	})
	[
		SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(20)
		[
			SNew(SBox).WidthOverride(330)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.015f, 0.018f, 0.025f)).Padding(16)
				[
					SAssignNew(Lines, SVerticalBox)
				]
			]
		]
	];
	Viewport->AddViewportWidgetContent(Panel.ToSharedRef());
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController())
	{
		Player->SetShowMouseCursor(true);
		Player->SetInputMode(FInputModeUIOnly());
	}

	bool bSaved = false;
	if (GConfig->GetBool(SampleSection, SampleChoice, bSaved, GGameUserSettingsIni))
	{
		Choose(bSaved); // a browser game needs the choice at each start
	}
	Draw();
}

void ABlaziumAnalyticsSample::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport(); Viewport != nullptr && Panel.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
	}
	Lines.Reset();
	Panel.Reset();
	if (bOpenedClient)
	{
		FBlaziumApi::Get().ShutdownClient();
		bOpenedClient = false;
	}
	Super::EndPlay(Reason);
}

// Call this from your settings menu too, so that players can change their mind.
void ABlaziumAnalyticsSample::Choose(bool bAllowed)
{
	Last.Reset();
	Started = 0;
	Allowed = bAllowed;
	GConfig->SetBool(SampleSection, SampleChoice, bAllowed, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	FBlaziumApi::Get().SetConsent(bAllowed ? TEXT("{\"usage\":true,\"errors\":true}") : TEXT("false"));
}

void ABlaziumAnalyticsSample::Say(const FString& Text)
{
	Last = Text;
	UE_LOG(LogBlaziumSample, Display, TEXT("%s"), *Text);
}

void ABlaziumAnalyticsSample::Draw()
{
	Lines->ClearChildren();
	const auto Line = [this](const FString& Text)
	{
		Lines->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).AutoWrapText(true).WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping).ColorAndOpacity(FLinearColor::White).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
		];
	};
	const auto Button = [this](const TCHAR* Text, TFunction<void()> Press)
	{
		Lines->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(12, 8)).OnClicked_Lambda([this, Press]()
			{
				Press();
				Draw();
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
			]
		];
	};

	if (!Allowed.IsSet())
	{
		Line(TEXT("May we record how you play, such as the levels you finish? We do not record your name. The game works the same if you say no."));
		Button(TEXT("Yes, record it"), [this]() { Choose(true); });
		Button(TEXT("No"), [this]() { Choose(false); });
		return;
	}
	if (Started == 0)
	{
		Button(TEXT("Start level 1"), [this]()
		{
			Started = FPlatformTime::Seconds();
			// The library drops events after a refusal. Test mode does not know the choice, so ask here.
			Say(Allowed.GetValue() ? TEXT("level_start: ") + FBlaziumApi::Get().LevelStart(TEXT("level-1")) : FString(TEXT("Nothing is sent.")));
		});
	}
	else
	{
		Button(TEXT("Finish level 1"), [this]()
		{
			const FString Fields = FString::Printf(TEXT("{\"score\":120,\"seconds\":%d}"), static_cast<int32>(FPlatformTime::Seconds() - Started));
			Started = 0;
			Say(Allowed.GetValue() ? TEXT("level_complete: ") + FBlaziumApi::Get().LevelComplete(TEXT("level-1"), Fields) : FString(TEXT("Nothing is sent.")));
		});
	}
	if (Allowed.GetValue())
	{
		Button(TEXT("Stop recording"), [this]() { Choose(false); });
	}
	else
	{
		Button(TEXT("Allow recording"), [this]() { Choose(true); });
	}
	Button(TEXT("Delete my data"), [this]() { Say(TEXT("Delete my data: ") + FBlaziumApi::Get().DeleteMyData()); });
	if (!Last.IsEmpty())
	{
		Line(Last);
	}
}
