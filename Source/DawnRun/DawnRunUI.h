#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "DawnRunUI.generated.h"

class UTexture2D;

// Slate screens built in code (no widget assets): the main menu and the in-game Ask Vale panel.
namespace DawnRunUI
{
	// Opens the Ask Vale panel on this player's screen. OnAsk gets the question (quick or typed).
	void OpenAskVale(APlayerController* PC, TFunction<void(const FString&)> OnAsk);
	// The menu key art (Art/Renders/keyart_rooftop.jpg, imported to /Game/UI).
	UTexture2D* KeyArt();
	// Text cards for cutscenes CS01-CS04, E1, E3: title, then body.
	void CutsceneText(FName Id, FString& OutTitle, FString& OutBody);
	// Last connection error (a refused join, a lost host), shown on the menu.
	FString& LastError();
}

// L_Menu's rules: no pawn, just the menu.
UCLASS()
class DAWNRUN_API ADawnRunMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADawnRunMenuGameMode();
};

// Shows the main menu: pick a hero and difficulty, host a listen server, or join a host by IP.
// Hero and difficulty ride the travel URL (?hero=KITE?difficulty=Normal).
UCLASS()
class DAWNRUN_API ADawnRunMenuPC : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	TSharedPtr<class SWidget> Menu;
};
