#include "DawnRunHUD.h"

#include "DawnRunCharacter.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"

void ADawnRunHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) { return; }

	const ADawnRunCharacter* Me = Cast<ADawnRunCharacter>(GetOwningPawn());
	if (!Me) { return; }

	const FLinearColor Bone(0.95f, 0.93f, 0.9f, 0.9f);
	const FLinearColor Amber(0.91f, 0.63f, 0.35f, 1.f);
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	UFont* Font = GEngine->GetMediumFont();

	if (!Me->IsDowned())
	{
		DrawLine(CX - 12, CY, CX - 4, CY, Bone, 2.f);
		DrawLine(CX + 4, CY, CX + 12, CY, Bone, 2.f);
		DrawLine(CX, CY - 12, CX, CY - 4, Bone, 2.f);
		DrawLine(CX, CY + 4, CX, CY + 12, Bone, 2.f);
	}

	const float Pct = Me->GetMaxHealth() > 0.f ? Me->GetHealth() / Me->GetMaxHealth() : 0.f;
	const float X = 48.f;
	const float Y = Canvas->ClipY - 70.f;
	DrawText(FString::Printf(TEXT("HEALTH  %d"), FMath::RoundToInt(Me->GetHealth())), Bone, X, Y - 26.f, Font);
	DrawRect(FLinearColor(1, 1, 1, 0.15f), X, Y, 240.f, 3.f);
	DrawRect(Pct > 0.3f ? Bone : FLinearColor(1.f, 0.35f, 0.28f, 1.f), X, Y, 240.f * Pct, 3.f);

	if (Me->IsDowned())
	{
		DrawText(TEXT("DOWNED  -  A TEAMMATE CAN REVIVE YOU"), FLinearColor(1.f, 0.45f, 0.38f, 1.f), CX - 170.f, CY + 60.f, Font);
	}
	else if (Me->GetReviveProgress() > 0.f)
	{
		DrawText(TEXT("REVIVING"), Amber, CX - 40.f, CY + 50.f, Font);
		DrawRect(FLinearColor(1, 1, 1, 0.15f), CX - 100.f, CY + 76.f, 200.f, 3.f);
		DrawRect(Amber, CX - 100.f, CY + 76.f, 200.f * Me->GetReviveProgress(), 3.f);
	}
	else if (Me->FindReviveTarget())
	{
		DrawText(TEXT("HOLD F  TO REVIVE"), Amber, CX - 80.f, CY + 50.f, Font);
	}
}
