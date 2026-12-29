#include "BlaziumNativeCrashes.h"

#include "BlaziumNativeWindows.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Runtime/Launch/Resources/Version.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "BlaziumNativeCrashForm"

namespace BlaziumNative
{
	class SCrashQuestion;
	static TSharedPtr<SCrashQuestion> Active;
	static bool Opening = false;

	class SCrashQuestion final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCrashQuestion) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&)
		{
			const FSlateNoResource None;
			CheckStyle.SetCheckBoxType(ESlateCheckBoxType::ToggleButton)
				.SetUncheckedImage(None).SetUncheckedHoveredImage(None).SetUncheckedPressedImage(None)
				.SetCheckedImage(None).SetCheckedHoveredImage(None).SetCheckedPressedImage(None)
				.SetUndeterminedImage(None).SetUndeterminedHoveredImage(None).SetUndeterminedPressedImage(None)
				.SetPadding(FMargin(0));
			ButtonStyle.SetNormal(White).SetHovered(White).SetPressed(White).SetDisabled(White)
				.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));

			TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
				[Label(LOCTEXT("Title", "Send a crash report?"), 19, true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[Label(LOCTEXT("Purpose", "The game crashed last time. You can send the developer a report through Blazium to help find the cause."))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
				[Label(LOCTEXT("Data", "The report includes a random report number, game and build details, engine version, system type, crash and send times, and whether a reduced dump is available to send. It has no player ID."))]
				+ SVerticalBox::Slot().AutoHeight()
				[AttachmentChoice()]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 12)
				[Label(LOCTEXT("Reduction", "This adds the error code, the game executable’s name and size in memory, debug identifiers and code locations. If the dump can’t be prepared, only the report is sent."))]
				+ SVerticalBox::Slot().AutoHeight()
				[Label(LOCTEXT("Privacy", "The original files stay on this device. Blazium doesn’t send raw memory, logs or file paths. You won’t be asked again about this crash."))];

			ChildSlot
			[
				SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.74f)).Padding(0)
				[
					SNew(SDPIScaler).DPIScale(this, &SCrashQuestion::ScaleForViewport)
					[
						SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(SBox).WidthOverride(this, &SCrashQuestion::PanelWidth).MaxDesiredHeight(this, &SCrashQuestion::PanelHeight)
							[
								SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor(0.015f, 0.023f, 0.044f)).Padding(22)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().FillHeight(1)
									[SAssignNew(Scroll, SScrollBox) + SScrollBox::Slot()[Body]]
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 0)
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().FillWidth(1)
										[ActionButton(Decline, LOCTEXT("Decline", "No thanks"), false)]
										+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(12)]
										+ SHorizontalBox::Slot().FillWidth(1)
										[ActionButton(Submit, LOCTEXT("Submit", "Send report"), true)]
									]
								]
							]
						]
					]
				]
			];
		}

		void Present(UWorld* World, UGameViewportClient* Port, FGuid Scope, uint64 Id, FBlaziumCrashPermission Check)
		{
			OwnerWorld = World;
			Viewport = Port;
			Player = Scope;
			Question = Id;
			Permission = Check;
			Cleanup = FWorldDelegates::OnWorldCleanup.AddSP(this, &SCrashQuestion::OnCleanup);
			bIgnored = Port->IgnoreInput();
			Capture = Port->GetMouseCaptureMode();
			Lock = Port->GetMouseLockMode();
			Controller = World->GetFirstPlayerController();
			if (APlayerController* PC = Controller.Get())
			{
				bCursor = PC->bShowMouseCursor;
				PC->bShowMouseCursor = true;
				PC->FlushPressedKeys();
			}
			Port->SetIgnoreInput(true);
			Port->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
			Port->SetMouseLockMode(EMouseLockMode::DoNotLock);
			FSlateApplication& Slate = FSlateApplication::Get();
			PreviousFocus = Slate.GetKeyboardFocusedWidget();
			Port->AddViewportWidgetContent(SharedThis(this), 32100);
			Slate.ReleaseAllPointerCapture();
			if (Active.Get() == this) Slate.SetAllUserFocus(Decline, EFocusCause::SetDirectly);
		}

		void Dismiss()
		{
			FWorldDelegates::OnWorldCleanup.Remove(Cleanup);
			if (UGameViewportClient* Port = Viewport.Get())
			{
				Port->RemoveViewportWidgetContent(SharedThis(this));
				Port->SetIgnoreInput(bIgnored);
				Port->SetMouseCaptureMode(Capture);
				Port->SetMouseLockMode(Lock);
			}
			if (APlayerController* PC = Controller.Get()) PC->bShowMouseCursor = bCursor;
			if (FSlateApplication::IsInitialized() && !Active)
			{
				if (TSharedPtr<SWidget> Focus = PreviousFocus.Pin())
					FSlateApplication::Get().SetAllUserFocus(Focus, EFocusCause::SetDirectly);
				else if (Viewport.IsValid()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
			}
		}

		virtual FReply OnPreviewKeyDown(const FGeometry&, const FKeyEvent& Event) override
		{
			const FKey Key = Event.GetKey();
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 7)
			const FKey BackKey = EKeys::Virtual_Gamepad_Back.GetVirtualKey();
#else
			const FKey BackKey = EKeys::Virtual_Back;
#endif
			if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_Special_Left ||
				Key == BackKey || Key == EKeys::Gamepad_FaceButton_Right)
				return Respond(false);
			const bool bPageDown = Key == EKeys::PageDown || Key == EKeys::Gamepad_RightShoulder;
			if (bPageDown || Key == EKeys::PageUp || Key == EKeys::Gamepad_LeftShoulder)
			{
				const float Limit = FMath::Max(0.f, Scroll->GetScrollOffsetOfEnd());
				Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() + (bPageDown ? 120.f : -120.f), 0.f, Limit));
				return FReply::Handled();
			}
			if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom)
			{
				if (Event.IsRepeat()) return FReply::Handled();
				if (Include->HasUserFocus(Event.GetUserIndex()).IsSet())
					Include->SetIsChecked(Include->IsChecked() ? ECheckBoxState::Unchecked : ECheckBoxState::Checked);
				else if (Decline->HasUserFocus(Event.GetUserIndex()).IsSet()) return Respond(false);
				else if (Submit->HasUserFocus(Event.GetUserIndex()).IsSet()) return Respond(true);
				return FReply::Handled();
			}
			if (Key == EKeys::Tab || Key == EKeys::Right || Key == EKeys::Left ||
				Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Left ||
				Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Down)
			{
				const bool Back = Event.IsShiftDown() || Key == EKeys::Up || Key == EKeys::Left ||
					Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Left;
				const int32 Index = Include->HasAnyUserFocus().IsSet() ? 0 : Submit->HasAnyUserFocus().IsSet() ? 2 : 1;
				const int32 Next = (Index + (Back ? 2 : 1)) % 3;
				const TSharedPtr<SWidget> Targets[] = {Include, Decline, Submit};
				FSlateApplication::Get().SetAllUserFocus(Targets[Next], EFocusCause::Navigation);
				if (Next == 0) Scroll->ScrollDescendantIntoView(Include);
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override { return FReply::Handled(); }
		virtual FReply OnKeyUp(const FGeometry&, const FKeyEvent&) override { return FReply::Handled(); }
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }
		virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Default); }
		virtual FNavigationReply OnNavigation(const FGeometry&, const FNavigationEvent&) override { return FNavigationReply::Stop(); }

	private:
		void OnCleanup(UWorld* World, bool, bool)
		{
			if (Active.Get() == this && (!OwnerWorld.IsValid() || OwnerWorld.Get() == World)) Respond(false);
		}

		FReply Respond(bool bSend)
		{
			if (bResolving || Active.Get() != this || PendingQuestion(Player) != Question) return FReply::Handled();
			const TSharedRef<SCrashQuestion> KeepAlive = SharedThis(this);
			bResolving = true;
			const bool bAttach = bSend && Include->IsChecked();
			const bool bAllowed = !bSend || (Permission.IsBound() && Permission.Execute(Player));
			// The game's permission callback may itself switch accounts or end this session.
			if (Active.Get() == this && PendingQuestion(Player) == Question)
			{
				if (!bAllowed || !OwnerWorld.IsValid() || !Viewport.IsValid())
					UBlaziumNativeCrashes::EndNativeCrashSession();
				else
					UBlaziumNativeCrashes::AnswerNativeCrash(Player, true, true, true, bSend, bAttach);
			}
			return FReply::Handled();
		}

		TSharedRef<SWidget> Label(const FText& Text, int32 Size = 13, bool bBold = false)
		{
			return SNew(STextBlock).Text(Text).AutoWrapText(true).ColorAndOpacity(FLinearColor::White)
				.Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size));
		}

		FLinearColor Background(const TSharedPtr<SWidget>& Control) const
		{
			return Control.IsValid() && (Control->HasAnyUserFocus().IsSet() || Control->IsHovered())
				? FLinearColor(0.025f, 0.17f, 0.54f) : FLinearColor(0.055f, 0.075f, 0.13f);
		}

		FSlateColor AttachmentColor() const { return FSlateColor(Background(Include)); }
		FSlateColor ActionColor(bool bSend) const { return FSlateColor(Background(bSend ? Submit : Decline)); }
		EVisibility CheckVisibility() const
		{
			return Include.IsValid() && Include->IsChecked() ? EVisibility::HitTestInvisible : EVisibility::Hidden;
		}

		TSharedRef<SWidget> AttachmentChoice()
		{
			return SNew(SBorder).BorderImage(&White).Padding(FMargin(10, 9))
				.BorderBackgroundColor(this, &SCrashQuestion::AttachmentColor)
				[
					SAssignNew(Include, SCheckBox).Tag(TEXT("Blazium.Crash.Dump")).Style(&CheckStyle).IsChecked(ECheckBoxState::Unchecked)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBox).WidthOverride(20).HeightOverride(20)
							[
								SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor::White).Padding(2)
								[
									SNew(SBorder).BorderImage(&White).BorderBackgroundColor(FLinearColor(0.01f, 0.02f, 0.04f)).Padding(3)
									[
										SNew(SImage).Image(&White).ColorAndOpacity(FSlateColor(FLinearColor::White))
										.Visibility(this, &SCrashQuestion::CheckVisibility)
									]
								]
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10, 0, 0, 0)
						[Label(LOCTEXT("Attachment", "Include a reduced crash dump"), 13, true)]
					]
				];
		}

		TSharedRef<SWidget> ActionButton(TSharedPtr<SButton>& Button, const FText& Text, bool bSend)
		{
			return SNew(SBox).MinDesiredHeight(46)
			[
				SAssignNew(Button, SButton).ButtonStyle(&ButtonStyle).HAlign(HAlign_Fill).VAlign(VAlign_Center)
				.Tag(bSend ? TEXT("Blazium.Crash.Send") : TEXT("Blazium.Crash.No"))
				.ButtonColorAndOpacity(this, &SCrashQuestion::ActionColor, bSend)
				.OnClicked(this, &SCrashQuestion::Respond, bSend)
				[
					SNew(STextBlock).Text(Text).Justification(ETextJustify::Center).AutoWrapText(true)
					.ColorAndOpacity(FLinearColor::White).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
				]
			];
		}

		FVector2D Window() const
		{
			FVector2D Size(1280, 720);
			if (Viewport.IsValid()) Viewport->GetViewportSize(Size);
			return Size;
		}

		float ScaleForViewport() const
		{
			const FVector2D Size = Window();
			const float Game = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
			return FMath::Clamp(float(Size.Y) / 900.f, 0.85f, 1.8f) / FMath::Max(Game, 0.01f);
		}

		FOptionalSize PanelWidth() const { return FMath::Clamp(float(Window().X) / FMath::Clamp(float(Window().Y) / 900.f, 0.85f, 1.8f) - 24.f, 200.f, 560.f); }
		FOptionalSize PanelHeight() const { return FMath::Max(132.f, float(Window().Y) / FMath::Clamp(float(Window().Y) / 900.f, 0.85f, 1.8f) - 24.f); }

		TWeakObjectPtr<UWorld> OwnerWorld;
		TWeakObjectPtr<UGameViewportClient> Viewport;
		TWeakObjectPtr<APlayerController> Controller;
		TWeakPtr<SWidget> PreviousFocus;
		TSharedPtr<SCheckBox> Include;
		TSharedPtr<SButton> Decline, Submit;
		TSharedPtr<SScrollBox> Scroll;
		FSlateColorBrush White = FSlateColorBrush(FLinearColor::White);
		FButtonStyle ButtonStyle;
		FCheckBoxStyle CheckStyle;
		EMouseCaptureMode Capture = EMouseCaptureMode::CapturePermanently;
		EMouseLockMode Lock = EMouseLockMode::DoNotLock;
		FDelegateHandle Cleanup;
		FGuid Player;
		uint64 Question = 0;
		FBlaziumCrashPermission Permission;
		bool bIgnored = false, bCursor = false, bResolving = false;
	};

	void HideForm()
	{
		// Restoring focus may call back into the game before this answer is consumed.
		TGuardValue<bool> Guard(Opening, true);
		TSharedPtr<SCrashQuestion> Form = MoveTemp(Active);
		if (Form.IsValid()) Form->Dismiss();
	}
}

bool UBlaziumNativeCrashes::ShowNativeCrashForm(const UObject* WorldContextObject, FGuid LocalPlayerScope,
	FBlaziumCrashPermission CheckPermission)
{
	using namespace BlaziumNative;
	if (!IsInGameThread() || Opening || Active.IsValid() || !GEngine || !FSlateApplication::IsInitialized()) return false;
	const uint64 Id = PendingQuestion(LocalPlayerScope);
	if (!Id) return false;
	TGuardValue<bool> Guard(Opening, true);
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	TWeakObjectPtr<UWorld> SourceWorld(World);
	if (!CheckPermission.IsBound() || !CheckPermission.Execute(LocalPlayerScope))
	{
		if (PendingQuestion(LocalPlayerScope) == Id) EndNativeCrashSession();
		return false;
	}
	if (!SourceWorld.IsValid() || PendingQuestion(LocalPlayerScope) != Id) return false;
	UGameInstance* Game = World->GetGameInstance();
	UGameViewportClient* Viewport = Game ? Game->GetGameViewportClient() : nullptr;
	if (!Viewport || !World->IsGameWorld()) return false;
	TSharedRef<SCrashQuestion> Form = SNew(SCrashQuestion);
	Active = Form;
	Form->Present(World, Viewport, LocalPlayerScope, Id, CheckPermission);
	return Active.Get() == &Form.Get();
}

#undef LOCTEXT_NAMESPACE
