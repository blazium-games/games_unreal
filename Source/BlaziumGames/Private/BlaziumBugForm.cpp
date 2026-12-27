#include "BlaziumBugForm.h"

#include "BlaziumApi.h"
#include "BlaziumBugAnswer.h"
#include "BlaziumGamesSettings.h"
#include "BlaziumSubsystem.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformOutputDevices.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "UnrealClient.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BlaziumBugForm"

namespace
{
constexpr int32 MaxPictureSide = 1600;
constexpr int32 LogTail = 64 * 1024;
constexpr double PictureSeconds = 2; // without a picture by then, the form opens without one
}

FBlaziumBugFormOptions::FBlaziumBugFormOptions()
	: TitleText(LOCTEXT("Title", "Report a bug"))
	, HintText(LOCTEXT("Hint", "What happened, and what did you expect?"))
	, PictureText(LOCTEXT("Picture", "Send this picture"))
	, DetailsText(LOCTEXT("Details", "Send technical details (scene, time, engine, system, window size, language, last log lines)"))
	, DetailsNoteText(LOCTEXT("DetailsNote", "Send technical details (scene, time, engine, system, window size, language, last log lines, and a note from the game)"))
	, SendText(LOCTEXT("Send", "Send"))
	, CancelText(LOCTEXT("Cancel", "Cancel"))
	, CloseText(LOCTEXT("Close", "Close"))
	, SendingText(LOCTEXT("Sending", "Sending..."))
	, SentText(LOCTEXT("Sent", "Thank you. The report was sent."))
	, SavedText(LOCTEXT("Saved", "There is no connection. The report is kept on this device and is sent later."))
	, NoPictureText(LOCTEXT("NoPicture", "The picture could not be sent. The report was sent without it."))
	, NotAvailableText(LOCTEXT("NotAvailable", "This version of the game cannot send reports."))
{
}

const FText& BlaziumBugAnswer::DetailsLabel(const FBlaziumBugFormOptions& Options)
{
	return Options.ExtraDetails.IsEmpty() ? Options.DetailsText : Options.DetailsNoteText;
}

FBlaziumBugResult BlaziumBugAnswer::Read(const FString& Reply, bool bWithPicture, bool bSaved)
{
	FBlaziumBugResult Result;
	TSharedPtr<FJsonObject> Answer;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Reply), Answer) || !Answer.IsValid())
	{
		Result.Code = TEXT("not_available");
		return Result;
	}
	bool bOk = false;
	if (Answer->TryGetBoolField(TEXT("ok"), bOk) && bOk)
	{
		Result.State = bSaved ? EBlaziumBugState::Saved : EBlaziumBugState::Sent;
		Answer->TryGetStringField(TEXT("bug_uid"), Result.BugUid);
		// The launcher does not say it, so only a clear no counts.
		bool bPicture = true;
		Answer->TryGetBoolField(bSaved ? TEXT("screenshot_saved") : TEXT("screenshot_sent"), bPicture);
		Result.bPictureMissing = bWithPicture && (!bPicture || Answer->HasField(TEXT("screenshot_missing")));
		return Result;
	}
	Answer->TryGetStringField(TEXT("code"), Result.Code);
	if (!Answer->TryGetStringField(TEXT("error"), Result.Error))
	{
		Answer->TryGetStringField(TEXT("message"), Result.Error);
	}
	if (Result.Error.IsEmpty())
	{
		Result.Error = Result.Code;
	}
	return Result;
}

FString BlaziumBugAnswer::LogEnd(const FString& Path, int32 Limit, const FString& Home)
{
	const TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path, FILEREAD_AllowWrite | FILEREAD_Silent));
	if (!File)
	{
		return FString();
	}
	const int64 Size = File->TotalSize();
	const int64 Start = FMath::Max<int64>(0, Size - Limit);
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(static_cast<int32>(Size - Start));
	File->Seek(Start);
	File->Serialize(Bytes.GetData(), Bytes.Num());
	if (File->IsError())
	{
		return FString();
	}
	int32 From = 0;
	if (Start > 0)
	{
		// Not from the middle of a line.
		const int32 Line = Bytes.IndexOfByKey(static_cast<uint8>('\n'));
		From = Line + 1;
	}
	const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + From), Bytes.Num() - From);
	FString Out = FString::ConstructFromPtrSize(Text.Get(), Text.Length());
	FString Slashes = Home.Replace(TEXT("\\"), TEXT("/"));
	Slashes.RemoveFromEnd(TEXT("/"));
	if (Slashes.Len() > 3)
	{
		Out.ReplaceInline(*Slashes, TEXT("~"));
		Out.ReplaceInline(*Slashes.Replace(TEXT("/"), TEXT("\\")), TEXT("~"));
	}
	return Out;
}

// ---- the window ----------------------------------------------------------------------------------------

class SBlaziumBugForm : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SBlaziumBugForm) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, UBlaziumBugForm* InForm)
	{
		Form = InForm;
		const FBlaziumBugFormOptions& Options = InForm->Options;
		const FSlateFontInfo Font = Options.Font.HasValidFont() ? Options.Font : FCoreStyle::GetDefaultFontStyle("Regular", Options.TextSize);
		FSlateFontInfo Large = Font;
		Large.Size += 4;
		const FSlateColor Color(Options.TextColor);

		// The form draws its own checkbox: the one of the engine cannot be seen on a dark panel.
		const FSlateNoResource None;
		CheckStyle.SetCheckBoxType(ESlateCheckBoxType::ToggleButton)
			.SetUncheckedImage(None).SetUncheckedHoveredImage(None).SetUncheckedPressedImage(None)
			.SetCheckedImage(None).SetCheckedHoveredImage(None).SetCheckedPressedImage(None)
			.SetUndeterminedImage(None).SetUndeterminedHoveredImage(None).SetUndeterminedPressedImage(None)
			.SetPadding(FMargin(0));
		ButtonStyle.SetNormal(White).SetHovered(White).SetPressed(White).SetDisabled(White).SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));

		TSharedRef<SVerticalBox> Fields = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
			[
				SNew(STextBlock).Text(Options.TitleText).Font(Large).ColorAndOpacity(Color).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
			[
				SNew(SBox).HeightOverride(120)
				[
					SNew(SBorder).BorderImage(&White).Padding(FMargin(2)).BorderBackgroundColor(this, &SBlaziumBugForm::FieldEdge)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SAssignNew(Message, SMultiLineEditableTextBox)
							.Font(Font)
							.Padding(FMargin(8, 6))
							.ForegroundColor(Color)
							.FocusedForegroundColor(Color)
							.BackgroundColor(Options.FieldColor)
							.AutoWrapText(true)
							.AllowContextMenu(false)
							.ClearKeyboardFocusOnCommit(false)
							.OnVerifyTextChanged_Lambda([](const FText& Text, FText&) { return Text.ToString().Len() <= 4000; })
							.OnKeyDownHandler(this, &SBlaziumBugForm::KeyInText)
						]
						// The hint of the text box itself is too dark to read.
						+ SOverlay::Slot().Padding(FMargin(12, 6)).VAlign(VAlign_Top)
						[
							SNew(STextBlock).Text(Options.HintText).Font(Font).ColorAndOpacity(FSlateColor(Quiet())).AutoWrapText(true)
							.Visibility_Lambda([this]() { return Message.IsValid() && Message->GetText().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
						]
					]
				]
			];
		if (InForm->Pixels.Num() > 0)
		{
			static int32 Number = 0;
			Picture = FSlateDynamicImageBrush::CreateWithImageData(*FString::Printf(TEXT("BlaziumBugPicture_%d"), ++Number), FVector2D(InForm->PictureSize), InForm->Pixels);
			Fields->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(SBox).HeightOverride(140)
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
					[
						SNew(SImage).Image(Picture.Get()).ColorAndOpacity_Lambda([this]() { return FSlateColor(FLinearColor(1, 1, 1, IsOn(SendPicture) ? 1.f : 0.25f)); })
					]
				]
			];
			Fields->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Choice(SendPicture, Options.PictureText, Font)];
		}
		Fields->AddSlot().AutoHeight()[Choice(SendDetails, BlaziumBugAnswer::DetailsLabel(Options), Font)];

		ChildSlot
		[
			SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.6f)).Padding(0)
			[
				SNew(SDPIScaler).DPIScale(this, &SBlaziumBugForm::OwnScale)
				[
					SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(this, &SBlaziumBugForm::PanelWidth).MaxDesiredHeight(this, &SBlaziumBugForm::PanelHeight)
						[
							SNew(SBorder).BorderImage(&White).BorderBackgroundColor(Options.PanelColor).Padding(FMargin(16))
							[
								// The status and the buttons stay in view on a small screen. Only the fields scroll.
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().FillHeight(1)
								[
									SAssignNew(Scroll, SScrollBox)
									+ SScrollBox::Slot()[Fields]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
								[
									SAssignNew(Status, STextBlock).Font(Font).ColorAndOpacity(Color).AutoWrapText(true).Visibility(EVisibility::Collapsed)
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1)[Button(CancelButton, CancelLabel, Options.CancelText, Font, &SBlaziumBugForm::Cancel)]
									+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(Gap, SBox).WidthOverride(12)]
									+ SHorizontalBox::Slot().FillWidth(1)[Button(SendButton, SendLabel, Options.SendText, Font, &SBlaziumBugForm::Send)]
								]
							]
						]
					]
				]
			]
		];
	}

	~SBlaziumBugForm()
	{
		if (Picture.IsValid())
		{
			Picture->ReleaseResource();
		}
	}

	TSharedPtr<SWidget> First() const { return Message; }

	void Answer(const FBlaziumBugResult& Result)
	{
		const FBlaziumBugFormOptions& Options = Form->Options;
		if (Result.State == EBlaziumBugState::Failed)
		{
			SendButton->SetEnabled(true);
			Say(Result.Error.IsEmpty() ? Options.NotAvailableText : FText::FromString(Result.Error));
			Focus(SendButton);
			return;
		}
		const FText Text = Result.State == EBlaziumBugState::Sent ? Options.SentText : Options.SavedText;
		Say(Result.bPictureMissing ? FText::Format(INVTEXT("{0}\n{1}"), Text, Options.NoPictureText) : Text);
		Scroll->SetVisibility(EVisibility::Collapsed);
		SendButton->SetVisibility(EVisibility::Collapsed);
		Gap->SetVisibility(EVisibility::Collapsed);
		CancelLabel->SetText(Options.CloseText);
		Focus(CancelButton);
	}

	virtual bool SupportsKeyboardFocus() const override { return true; }

	// Nothing reaches the game behind the form.
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnTouchStarted(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
	virtual FReply OnKeyUp(const FGeometry&, const FKeyEvent&) override { return FReply::Handled(); }
	virtual FReply OnKeyChar(const FGeometry&, const FCharacterEvent&) override { return FReply::Handled(); }
	virtual FReply OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent&) override { return FReply::Unhandled(); }
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Default); }

	virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override
	{
		if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::Gamepad_FaceButton_Right)
		{
			Cancel();
			return FReply::Handled();
		}
		// The arrows, Tab and the cross move through the controls. The engine does that for what is not handled here.
		return FSlateApplication::Get().GetNavigationDirectionFromKey(Event) != EUINavigation::Invalid ? FReply::Unhandled() : FReply::Handled();
	}

	// The keyboard and the gamepad stay inside the form.
	virtual FNavigationReply OnNavigation(const FGeometry&, const FNavigationEvent& Event) override
	{
		const EUINavigation Way = Event.GetNavigationType();
		return Way == EUINavigation::Next || Way == EUINavigation::Previous ? FNavigationReply::Wrap() : FNavigationReply::Stop();
	}

private:
	static bool IsOn(const TSharedPtr<SCheckBox>& Box) { return Box.IsValid() && Box->IsChecked(); }

	// Between text and panel, for the hint and the frame of a checkbox.
	FLinearColor Quiet() const { return FMath::Lerp(Form->Options.PanelColor, Form->Options.TextColor, 0.45f); }

	static void Focus(const TSharedPtr<SWidget>& Target)
	{
		FSlateApplication::Get().SetAllUserFocus(Target, EFocusCause::Navigation);
	}

	void Say(const FText& Text)
	{
		Status->SetText(Text);
		Status->SetVisibility(EVisibility::HitTestInvisible);
	}

	TSharedRef<SWidget> Choice(TSharedPtr<SCheckBox>& Box, const FText& Text, const FSlateFontInfo& Font)
	{
		TSharedPtr<SCheckBox>* Slot = &Box;
		return SNew(SBorder).BorderImage(&White).Padding(FMargin(6, 10))
			.BorderBackgroundColor_Lambda([this, Slot]() { return FSlateColor(Slot->IsValid() && (*Slot)->HasAnyUserFocus().IsSet() ? Form->Options.SelectedColor : FLinearColor::Transparent); })
			[
				SAssignNew(Box, SCheckBox).Style(&CheckStyle)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(20).HeightOverride(20)
						[
							SNew(SBorder).BorderImage(&White).BorderBackgroundColor(Quiet()).Padding(FMargin(2))
							[
								SNew(SBorder).BorderImage(&White).BorderBackgroundColor(Form->Options.PanelColor).Padding(FMargin(3))
								[
									SNew(SImage).Image(&White).ColorAndOpacity(FSlateColor(Form->Options.TextColor))
									.Visibility_Lambda([Slot]() { return IsOn(*Slot) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
								]
							]
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(FMargin(10, 0, 0, 0))
					[
						SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(FSlateColor(Form->Options.TextColor)).AutoWrapText(true)
					]
				]
			];
	}

	TSharedRef<SWidget> Button(TSharedPtr<SButton>& Made, TSharedPtr<STextBlock>& Label, const FText& Text, const FSlateFontInfo& Font, void (SBlaziumBugForm::*Do)())
	{
		TSharedPtr<SButton>* Slot = &Made;
		return SNew(SBox).MinDesiredHeight(44)
			[
				SAssignNew(Made, SButton).ButtonStyle(&ButtonStyle).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ButtonColorAndOpacity_Lambda([this, Slot]() { return Slot->IsValid() && ((*Slot)->HasAnyUserFocus().IsSet() || (*Slot)->IsHovered()) ? Form->Options.SelectedColor : Form->Options.FieldColor; })
				.OnClicked_Lambda([this, Do]() { (this->*Do)(); return FReply::Handled(); })
				[
					SAssignNew(Label, STextBlock).Text(Text).Font(Font).ColorAndOpacity(FSlateColor(Form->Options.TextColor))
				]
			];
	}

	// Tab leaves the text. Escape only ends the writing: a second press closes the form.
	FReply KeyInText(const FGeometry&, const FKeyEvent& Event)
	{
		if (Event.GetKey() == EKeys::Tab || Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::Gamepad_DPad_Down || Event.GetKey() == EKeys::Gamepad_LeftStick_Down)
		{
			const bool bBack = Event.GetKey() == EKeys::Tab && Event.IsShiftDown();
			Focus(bBack ? TSharedPtr<SWidget>(SendButton) : SendPicture.IsValid() ? TSharedPtr<SWidget>(SendPicture) : TSharedPtr<SWidget>(SendDetails));
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	void Cancel()
	{
		if (Form.IsValid())
		{
			Form->Close();
		}
	}

	void Send()
	{
		const FString Text = Message->GetText().ToString().TrimStartAndEnd();
		if (Text.IsEmpty())
		{
			Say(Form->Options.HintText);
			Focus(Message);
			return;
		}
		SendButton->SetEnabled(false);
		Say(Form->Options.SendingText);
		Form->Send(Text, IsOn(SendPicture), IsOn(SendDetails));
	}

	FSlateColor FieldEdge() const { return FSlateColor(Message.IsValid() && Message->HasFocusedDescendants() ? Form->Options.SelectedColor : Form->Options.FieldColor); }

	FVector2D Window() const
	{
		FVector2D Size(1280, 720);
		if (Form.IsValid() && Form->Viewport.IsValid())
		{
			Form->Viewport->GetViewportSize(Size);
		}
		return FVector2D(FMath::Max(1.0, Size.X), FMath::Max(1.0, Size.Y));
	}

	// Larger units on a large screen, and never so large that the panel does not fit.
	float Unit() const
	{
		const FVector2D Size = Window();
		return FMath::Max(0.5f, FMath::Min(FMath::Max(1.f, static_cast<float>(FMath::Min(Size.X, Size.Y)) / 900.f), static_cast<float>(Size.X) / 320.f));
	}

	// Unreal already scales everything on the screen of the game, down to less than half in a small window.
	float OwnScale() const
	{
		const FVector2D Size = Window();
		const float Game = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
		return Unit() / FMath::Max(Game, 0.01f);
	}

	FOptionalSize PanelWidth() const { return FMath::Min(560.f, static_cast<float>(Window().X) / Unit() - 24.f); }
	FOptionalSize PanelHeight() const { return FMath::Max(120.f, static_cast<float>(Window().Y) / Unit() - 24.f); }

	TWeakObjectPtr<UBlaziumBugForm> Form;
	const FSlateColorBrush White = FSlateColorBrush(FLinearColor::White);
	FButtonStyle ButtonStyle;
	FCheckBoxStyle CheckStyle;
	TSharedPtr<FSlateDynamicImageBrush> Picture;
	TSharedPtr<SMultiLineEditableTextBox> Message;
	TSharedPtr<SCheckBox> SendPicture;
	TSharedPtr<SCheckBox> SendDetails;
	TSharedPtr<SScrollBox> Scroll;
	TSharedPtr<STextBlock> Status;
	TSharedPtr<SBox> Gap;
	TSharedPtr<SButton> CancelButton;
	TSharedPtr<SButton> SendButton;
	TSharedPtr<STextBlock> CancelLabel;
	TSharedPtr<STextBlock> SendLabel;
};

// ---- the form ------------------------------------------------------------------------------------------

UBlaziumBugForm* UBlaziumBugForm::OpenBugForm(const UObject* WorldContextObject, const FBlaziumBugFormOptions& Options)
{
	UWorld* World = GEngine != nullptr ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	UGameInstance* Game = World != nullptr ? World->GetGameInstance() : nullptr;
	UBlaziumSubsystem* Owner = Game != nullptr ? Game->GetSubsystem<UBlaziumSubsystem>() : nullptr;
	if (Owner == nullptr || Game->GetGameViewportClient() == nullptr || !FSlateApplication::IsInitialized())
	{
		return nullptr;
	}
	if (Owner->BugForm != nullptr && Owner->BugForm->IsOpen())
	{
		return Owner->BugForm;
	}
	UBlaziumBugForm* Form = NewObject<UBlaziumBugForm>(Owner);
	Owner->BugForm = Form;
	Form->Options = Options;
	Form->World = World;
	Form->Viewport = Game->GetGameViewportClient();
	Form->bOpen = true;
	Form->Opened = FPlatformTime::Seconds();
	Form->Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(Form, &UBlaziumBugForm::Tick));
	return Form;
}

bool UBlaziumBugForm::Tick(float)
{
	if (!Viewport.IsValid())
	{
		Close();
		return false;
	}
	if (!Widget.IsValid())
	{
		if (Jpeg.Num() > 0 || FPlatformTime::Seconds() - Opened > PictureSeconds)
		{
			StopPicture();
			Show();
		}
		else if (!bAsked && !FScreenshotRequest::IsScreenshotRequested()) // not into a picture the game has asked for
		{
			bAsked = true;
			Shot = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UBlaziumBugForm::TakePicture);
			FScreenshotRequest::RequestScreenshot(false);
		}
		return true;
	}
	if (SendIn > 0 && --SendIn == 0)
	{
		const FBlaziumBugResult Result = Report();
		Message.Empty();
		Widget->Answer(Result);
		OnAnswered.Broadcast(Result);
	}
	return bOpen;
}

void UBlaziumBugForm::StopPicture()
{
	UGameViewportClient::OnScreenshotCaptured().Remove(Shot);
	Shot.Reset();
}

// Small enough for the report of a guest (2 MiB).
void UBlaziumBugForm::TakePicture(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	if (!bOpen || Width <= 0 || Height <= 0 || Colors.Num() < Width * Height)
	{
		return;
	}
	const float Scale = FMath::Min(1.f, static_cast<float>(MaxPictureSide) / FMath::Max(Width, Height));
	PictureSize = FIntPoint(FMath::Max(1, static_cast<int32>(Width * Scale)), FMath::Max(1, static_cast<int32>(Height * Scale)));
	TArray<FColor> Small;
	if (Scale < 1.f)
	{
		Small.SetNumUninitialized(PictureSize.X * PictureSize.Y);
		FImageUtils::ImageResize(Width, Height, Colors, PictureSize.X, PictureSize.Y, Small, true);
	}
	else
	{
		Small = Colors;
	}
	for (FColor& Color : Small)
	{
		Color.A = 255;
	}
	if (!FImageUtils::CompressImage(Jpeg, TEXT("jpg"), FImageView(Small.GetData(), PictureSize.X, PictureSize.Y), 80))
	{
		Jpeg.Empty();
		return;
	}
	Pixels.SetNumUninitialized(Small.Num() * sizeof(FColor));
	FMemory::Memcpy(Pixels.GetData(), Small.GetData(), Pixels.Num()); // FColor is BGRA in memory
}

void UBlaziumBugForm::Show()
{
	Widget = SNew(SBlaziumBugForm, this);
	Pixels.Empty();
	Viewport->AddViewportWidgetContent(Widget.ToSharedRef(), 32000);
	bIgnoredInput = Viewport->IgnoreInput();
	Capture = Viewport->GetMouseCaptureMode();
	Lock = Viewport->GetMouseLockMode();
	Viewport->SetIgnoreInput(true);
	Viewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
	Viewport->SetMouseLockMode(EMouseLockMode::DoNotLock);
	if (UWorld* Here = World.Get())
	{
		if (APlayerController* Player = Here->GetFirstPlayerController())
		{
			bCursor = Player->bShowMouseCursor;
			Player->bShowMouseCursor = true;
			Player->FlushPressedKeys();
		}
		if (Options.bPauseGame && !UGameplayStatics::IsGamePaused(Here))
		{
			bPaused = UGameplayStatics::SetGamePaused(Here, true);
		}
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	Slate.ReleaseAllPointerCapture();
	Slate.SetAllUserFocus(Widget->First(), EFocusCause::SetDirectly);
}

void UBlaziumBugForm::Close()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;
	StopPicture();
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	Ticker.Reset();
	const bool bShown = Widget.IsValid();
	if (bShown && Viewport.IsValid())
	{
		Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
		Viewport->SetIgnoreInput(bIgnoredInput);
		Viewport->SetMouseCaptureMode(Capture);
		Viewport->SetMouseLockMode(Lock);
	}
	Widget.Reset();
	Pixels.Empty();
	Jpeg.Empty();
	Message.Empty();
	SendIn = 0;
	if (UWorld* Here = World.Get(); Here != nullptr && bShown)
	{
		if (APlayerController* Player = Here->GetFirstPlayerController())
		{
			Player->bShowMouseCursor = bCursor;
		}
		if (bPaused)
		{
			UGameplayStatics::SetGamePaused(Here, false);
			bPaused = false;
		}
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
	}
	OnClosed.Broadcast();
}

// ---- sending -------------------------------------------------------------------------------------------

void UBlaziumBugForm::Send(const FString& InMessage, bool bPicture, bool bDetails)
{
	Message = InMessage;
	bWithPicture = bPicture && Jpeg.Num() > 0;
	bWithDetails = bDetails;
	SendIn = 3;
}

FBlaziumBugResult UBlaziumBugForm::Report() const
{
	const FString Version = GetDefault<UGeneralProjectSettings>()->ProjectVersion;
	const FString Build = Options.BuildId.IsEmpty() ? GetDefault<UBlaziumGamesSettings>()->BuildId : Options.BuildId;
#if PLATFORM_WINDOWS
	const FString Os = TEXT("windows");
#elif PLATFORM_LINUX
	const FString Os = TEXT("linux");
#else
	const FString Os = FString(FPlatformProperties::IniPlatformName()).ToLower();
#endif
#if PLATFORM_CPU_ARM_FAMILY
	const FString Arch = TEXT("arm64");
#else
	const FString Arch = TEXT("x86_64");
#endif
	const FString Log = bWithDetails ? Details() : FString();
	// The library reads the picture from a file. It is gone again after this call.
	FString Path;
	if (bWithPicture)
	{
		Path = FPaths::ConvertRelativePathToFull(FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("BlaziumBug"), TEXT(".jpg")));
		if (!FFileHelper::SaveArrayToFile(Jpeg, *Path))
		{
			Path.Empty();
		}
	}
	FBlaziumApi& Api = FBlaziumApi::Get();
	FBlaziumBugResult Result = BlaziumBugAnswer::Read(Api.ReportBug(Message, Version, Os, Arch, Log, Build, Path), bWithPicture, false);
	if (Result.Code == TEXT("service_unavailable"))
	{
		const FBlaziumBugResult Kept = BlaziumBugAnswer::Read(Api.SaveBugReport(Message, Version, Os, Arch, Log, Build, Path), bWithPicture, true);
		// A game that the launcher started keeps no reports. Then the first reason is the useful one.
		if (Kept.State == EBlaziumBugState::Saved || Kept.Code == TEXT("too_many_saved"))
		{
			Result = Kept;
		}
	}
	if (Result.State != EBlaziumBugState::Failed && bWithPicture && Path.IsEmpty())
	{
		Result.bPictureMissing = true;
	}
	if (!Path.IsEmpty())
	{
		IFileManager::Get().Delete(*Path, false, true, true);
	}
	return Result;
}

FString UBlaziumBugForm::Details() const
{
	FString Text;
	if (const UWorld* Here = World.Get())
	{
		Text += TEXT("scene: ") + UWorld::RemovePIEPrefix(Here->GetMapName()) + TEXT("\n");
	}
	Text += TEXT("time: ") + FDateTime::UtcNow().ToString(TEXT("%Y-%m-%d %H:%M:%SZ")) + TEXT("\n");
	Text += TEXT("engine: Unreal ") + FEngineVersion::Current().ToString(EVersionComponent::Patch) + TEXT("\n");
	Text += TEXT("system: ") + FPlatformMisc::GetOSVersion() + TEXT("\n");
	if (Viewport.IsValid())
	{
		FVector2D Size;
		Viewport->GetViewportSize(Size);
		Text += FString::Printf(TEXT("window: %d x %d\n"), static_cast<int32>(Size.X), static_cast<int32>(Size.Y));
	}
	Text += TEXT("language: ") + FPlatformMisc::GetDefaultLanguage() + TEXT("\n");
	if (!Options.ExtraDetails.IsEmpty())
	{
		Text += TEXT("\n") + Options.ExtraDetails + TEXT("\n");
	}
	if (GLog != nullptr)
	{
		GLog->Flush();
	}
	const FString Log = BlaziumBugAnswer::LogEnd(FPlatformOutputDevices::GetAbsoluteLogFilename(), LogTail, FPlatformProcess::UserHomeDir());
	return Log.IsEmpty() ? Text : Text + TEXT("\n") + Log;
}

#undef LOCTEXT_NAMESPACE
