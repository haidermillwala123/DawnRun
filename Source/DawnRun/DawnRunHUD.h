#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "DawnRunHUD.generated.h"

// shortcut: Canvas HUD for the greybox; a styled UMG HUD from the mockup can replace it later
UCLASS()
class DAWNRUN_API ADawnRunHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void Text(const FString& S, float X, float Y, const FLinearColor& Color, float Scale, bool bCenter);
	void Diamond(const FVector& World, const FString& Label, const FLinearColor& Color, float W, float H);
	void Bar(float CX, float Y, float Width, float Pct, const FLinearColor& Color, const FString& Label);
	// Returns true when a full-screen card (cutscene or end screen) was drawn.
	bool DrawCards(class ADawnRunGameState* GS, float W, float H);

	// Last Vale line and ping already heard, so each plays its sound once.
	float HeardValeTime = -1.f;
	float HeardPingTime = -1.f;
};
