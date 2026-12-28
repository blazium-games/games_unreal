#pragma once

#include "CoreMinimal.h"

// What a bug report may take from the log of the game.
namespace BlaziumLogText
{
	// Remembers how long the log is once the engine has started. The lines before it name the computer, the user, the
	// hardware and the command line, in a form that changes with the engine. They are never sent.
	void RememberStart();

	// Where the lines of the game start, or INDEX_NONE when nobody knows. Then no log is sent.
	int64 GameStart();

	// The names and ids of this computer, its user and its hardware.
	TArray<FString> Names();

	// The last lines of a log from From on, at most Limit bytes, without what can name a person or open an account.
	FString End(const FString& Path, int64 From, int32 Limit, const FString& Home, const TArray<FString>& Names);

	FString Clean(const FString& Text, const FString& Home, const TArray<FString>& Names);

	// For a log that the game itself hands over: only the names of the user and the computer, the home folder, and the
	// values of start options. Every line stays, and so do ordinary words.
	FString CleanNames(const FString& Text, const FString& Home, const TArray<FString>& Names);
	FString CleanNames(const FString& Text);
}
