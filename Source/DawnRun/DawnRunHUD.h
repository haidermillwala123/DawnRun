#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "DawnRunHUD.generated.h"

// shortcut: Canvas HUD for the greybox; the v2 UMG HUD from the mockup replaces it on day 9
UCLASS()
class DAWNRUN_API ADawnRunHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void Text(const FString& S, float X, float Y, const FLinearColor& Color, float Scale, bool bCenter);
};
