#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "UObject/Object.h"
#include "BlaziumBugForm.generated.h"

class SBlaziumBugForm;
class UGameViewportClient;
class UWorld;

UENUM(BlueprintType)
enum class EBlaziumBugState : uint8
{
	Sent,
	// There was no connection. The report is on the device and is sent later.
	Saved,
	Failed,
};

USTRUCT(BlueprintType)
struct BLAZIUMGAMES_API FBlaziumBugResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Blazium|Bug report")
	EBlaziumBugState State = EBlaziumBugState::Failed;

	// The ticket, when it was sent.
	UPROPERTY(BlueprintReadOnly, Category = "Blazium|Bug report")
	FString BugUid;

	// The player wanted to send the picture, and it could not be sent or kept.
	UPROPERTY(BlueprintReadOnly, Category = "Blazium|Bug report")
	bool bPictureMissing = false;

	UPROPERTY(BlueprintReadOnly, Category = "Blazium|Bug report")
	FString Code;

	// Why it failed, for the player.
	UPROPERTY(BlueprintReadOnly, Category = "Blazium|Bug report")
	FString Error;
};

// The look and the texts. Give your own translated texts, or translate these with the localization tools.
USTRUCT(BlueprintType)
struct BLAZIUMGAMES_API FBlaziumBugFormOptions
{
	GENERATED_BODY()

	FBlaziumBugFormOptions();

	// The id of this build. Empty uses the one in the project settings of the plugin, then the one in game.blaze.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blazium|Bug report")
	FString BuildId;

	// Text of your own, such as the last checkpoint. It is only sent when the player agrees to the technical details.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blazium|Bug report")
	FString ExtraDetails;

	// Pause the game while the form is open.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blazium|Bug report")
	bool bPauseGame = true;

	// Without a font object the form uses the font of the engine in the size below.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FSlateFontInfo Font;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	int32 TextSize = 13;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FLinearColor PanelColor = FLinearColor(0.015f, 0.018f, 0.025f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FLinearColor FieldColor = FLinearColor(0.04f, 0.048f, 0.07f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FLinearColor TextColor = FLinearColor::White;

	// The control that the keyboard or gamepad is on.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	FLinearColor SelectedColor = FLinearColor(0.02f, 0.15f, 0.55f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText TitleText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText HintText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText PictureText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText DetailsText;

	// Shown instead of DetailsText when ExtraDetails has a text.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText DetailsNoteText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText SendText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText CancelText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText CloseText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText SendingText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText SentText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText SavedText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText NoPictureText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Texts")
	FText NotAvailableText;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBlaziumBugAnswered, const FBlaziumBugResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBlaziumBugClosed);

// A ready "Report a bug" form. It takes a picture of the game before it opens and shows it. The picture and the
// technical details are only sent when the player ticks them, and nothing is sent before the player presses Send.
// It sends through the Blazium library, so call Init first. Windows and Linux.
UCLASS(BlueprintType)
class BLAZIUMGAMES_API UBlaziumBugForm : public UObject
{
	GENERATED_BODY()

public:
	// Returns the open form when there is one. Null without a game window, such as on a dedicated server.
	UFUNCTION(BlueprintCallable, Category = "Blazium|Bug report", meta = (WorldContext = "WorldContextObject"))
	static UBlaziumBugForm* OpenBugForm(const UObject* WorldContextObject, const FBlaziumBugFormOptions& Options);

	UFUNCTION(BlueprintCallable, Category = "Blazium|Bug report")
	void Close();

	UFUNCTION(BlueprintPure, Category = "Blazium|Bug report")
	bool IsOpen() const { return bOpen; }

	// The answer for each report that the player sent with this form.
	UPROPERTY(BlueprintAssignable, Category = "Blazium|Bug report")
	FBlaziumBugAnswered OnAnswered;

	UPROPERTY(BlueprintAssignable, Category = "Blazium|Bug report")
	FBlaziumBugClosed OnClosed;

private:
	friend class SBlaziumBugForm;

	bool Tick(float);
	void TakePicture(int32 Width, int32 Height, const TArray<FColor>& Colors);
	void StopPicture();
	void Show();
	void Send(const FString& Message, bool bPicture, bool bDetails);
	FBlaziumBugResult Report() const;
	FString Details() const;

	UPROPERTY()
	FBlaziumBugFormOptions Options;

	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TSharedPtr<SBlaziumBugForm> Widget;
	FTSTicker::FDelegateHandle Ticker;
	FDelegateHandle Shot;
	TArray<uint8> Pixels; // BGRA, for the preview
	TArray64<uint8> Jpeg;
	FIntPoint PictureSize = FIntPoint::ZeroValue;
	double Opened = 0;
	bool bOpen = false;
	bool bAsked = false;
	bool bPaused = false;

	int32 SendIn = 0; // frames until the waiting report goes, so "Sending..." is on screen first
	FString Message;
	bool bWithPicture = false;
	bool bWithDetails = false;

	// What the game had before.
	bool bIgnoredInput = false;
	bool bCursor = false;
	EMouseCaptureMode Capture = EMouseCaptureMode::CapturePermanently;
	EMouseLockMode Lock = EMouseLockMode::DoNotLock;
};
