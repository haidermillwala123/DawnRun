#include "DawnRunHUD.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameState.h"
#include "DawnRunZombie.h"
#include "EngineUtils.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

namespace
{
	const FLinearColor OffWhite(0.95f, 0.93f, 0.90f);
	const FLinearColor Amber(0.91f, 0.63f, 0.35f);
	const FLinearColor Danger(0.85f, 0.15f, 0.12f);
	const FLinearColor Dim(0.f, 0.f, 0.f, 0.55f);
}

void ADawnRunHUD::Text(const FString& S, float X, float Y, const FLinearColor& Color, float Scale, bool bCenter)
{
	UFont* Font = GEngine->GetLargeFont();
	float W = 0.f, H = 0.f;
	GetTextSize(S, W, H, Font, Scale);
	DrawText(S, Color, bCenter ? X - W * 0.5f : X, Y, Font, Scale);
}

void ADawnRunHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) { return; }

	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	const float CX = W * 0.5f;
	const float CY = H * 0.5f;
	const float Now = GetWorld()->GetTimeSeconds();

	ADawnRunCharacter* Me = Cast<ADawnRunCharacter>(GetOwningPawn());
	ADawnRunGameState* GS = GetWorld()->GetGameState<ADawnRunGameState>();

	// Damage flash: red edges for a moment after taking a hit.
	if (Me)
	{
		const float SinceHit = Now - Me->GetLastDamagedTime();
		if (SinceHit < 0.45f)
		{
			const float A = 0.35f * (1.f - SinceHit / 0.45f);
			const float E = W * 0.06f;
			DrawRect(FLinearColor(Danger.R, 0.f, 0.f, A), 0, 0, E, H);
			DrawRect(FLinearColor(Danger.R, 0.f, 0.f, A), W - E, 0, E, H);
			DrawRect(FLinearColor(Danger.R, 0.f, 0.f, A), 0, 0, W, E * 0.6f);
			DrawRect(FLinearColor(Danger.R, 0.f, 0.f, A), 0, H - E * 0.6f, W, E * 0.6f);
		}
		if (Me->IsDowned()) { DrawRect(FLinearColor(0.25f, 0.f, 0.f, 0.35f), 0, 0, W, H); }
	}

	// End of run: big result card, nothing else.
	if (GS && (GS->Phase == ERunPhase::Won || GS->Phase == ERunPhase::Lost))
	{
		const bool bWon = GS->Phase == ERunPhase::Won;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.7f), 0, 0, W, H);
		Text(bWon ? TEXT("EXTRACTED") : TEXT("RUN LOST"), CX, CY - 90.f, bWon ? Amber : Danger, 3.f, true);
		Text(GS->ResultText, CX, CY, OffWhite, 1.3f, true);
		Text(FString::Printf(TEXT("ZOMBIES KILLED  %d"), GS->Kills), CX, CY + 40.f, OffWhite, 1.1f, true);
		Text(TEXT("NEW RUN STARTING..."), CX, CY + 90.f, FLinearColor(1, 1, 1, 0.5f), 1.f, true);
		return;
	}

	// Crosshair, with a hit marker (amber hit, red kill).
	const float Gap = 6.f, Len = 8.f;
	const FLinearColor Cross(1.f, 1.f, 1.f, 0.85f);
	DrawLine(CX - Gap - Len, CY, CX - Gap, CY, Cross, 2.f);
	DrawLine(CX + Gap, CY, CX + Gap + Len, CY, Cross, 2.f);
	DrawLine(CX, CY - Gap - Len, CX, CY - Gap, Cross, 2.f);
	DrawLine(CX, CY + Gap, CX, CY + Gap + Len, Cross, 2.f);
	if (Me && Now - Me->GetLastHitMarkerTime() < 0.15f)
	{
		const FLinearColor HM = Me->WasLastHitKill() ? Danger : (Me->WasLastHitHeadshot() ? OffWhite : Amber);
		const float A = 7.f, B = Me->WasLastHitHeadshot() ? 20.f : 15.f;
		DrawLine(CX - B, CY - B, CX - A, CY - A, HM, 2.5f);
		DrawLine(CX + B, CY - B, CX + A, CY - A, HM, 2.5f);
		DrawLine(CX - B, CY + B, CX - A, CY + A, HM, 2.5f);
		DrawLine(CX + B, CY + B, CX + A, CY + A, HM, 2.5f);
	}

	if (GS)
	{
		// Top centre: sunrise clock and the current objective.
		const int32 Secs = FMath::CeilToInt(GS->SecondsToSunrise);
		const bool bLate = Secs <= 60;
		DrawRect(Dim, CX - 230.f, 14.f, 460.f, 74.f);
		Text(FString::Printf(TEXT("SUNRISE  %d:%02d"), Secs / 60, Secs % 60), CX, 20.f, bLate ? Danger : Amber, 1.4f, true);
		Text(GS->GetObjectiveText(), CX, 54.f, OffWhite, 1.f, true);
		if (GS->Phase == ERunPhase::HoldLab)
		{
			DrawRect(FLinearColor(1, 1, 1, 0.15f), CX - 200.f, 94.f, 400.f, 8.f);
			DrawRect(Amber, CX - 200.f, 94.f, 400.f * GS->HoldProgress, 8.f);
			Text(FString::Printf(TEXT("CURE  %d%%"), FMath::RoundToInt(GS->HoldProgress * 100.f)), CX, 106.f, Amber, 0.9f, true);
		}

		// Objective marker: a diamond projected onto the screen (clamped to the edges when off-screen).
		const FString Label = GS->GetObjectiveLabel();
		if (!Label.IsEmpty() && Me)
		{
			const FVector World = FVector(GS->ObjectiveLocation) + FVector(0, 0, 120.f);
			const FVector ToTarget = World - Me->GetActorLocation();
			FVector Screen = Project(World);
			const bool bBehind = FVector::DotProduct(ToTarget, Me->GetControlRotation().Vector()) < 0.f;
			float SX = Screen.X, SY = Screen.Y;
			if (bBehind) { SX = W - SX; SY = H - 60.f; }
			SX = FMath::Clamp(SX, 40.f, W - 40.f);
			SY = FMath::Clamp(SY, 130.f, H - 60.f);
			const float D = 9.f;
			DrawLine(SX, SY - D, SX + D, SY, Amber, 2.f);
			DrawLine(SX + D, SY, SX, SY + D, Amber, 2.f);
			DrawLine(SX, SY + D, SX - D, SY, Amber, 2.f);
			DrawLine(SX - D, SY, SX, SY - D, Amber, 2.f);
			Text(FString::Printf(TEXT("%s  %dm"), *Label, FMath::RoundToInt(ToTarget.Size() / 100.f)), SX, SY + 14.f, Amber, 0.85f, true);
		}

		const float SNow = GS->GetServerWorldTimeSeconds();

		// Marked zombies (KITE's scan): red diamonds through walls.
		for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || It->MarkedUntil <= SNow || !Me) { continue; }
			const FVector P = It->GetActorLocation() + FVector(0, 0, 60.f);
			if (FVector::DotProduct(P - Me->GetActorLocation(), Me->GetControlRotation().Vector()) <= 0.f) { continue; }
			const FVector S = Project(P);
			const float D = 7.f;
			const FLinearColor MC(1.f, 0.2f, 0.15f, 0.9f);
			DrawLine(S.X, S.Y - D, S.X + D, S.Y, MC, 2.f);
			DrawLine(S.X + D, S.Y, S.X, S.Y + D, MC, 2.f);
			DrawLine(S.X, S.Y + D, S.X - D, S.Y, MC, 2.f);
			DrawLine(S.X - D, S.Y, S.X, S.Y - D, MC, 2.f);
		}

		// Teammate tags: hero name in hero colour, red when down, cure icon on the carrier.
		for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || !Me || It->IsDead()) { continue; }
			const FVector P = It->GetActorLocation() + FVector(0, 0, 120.f);
			if (FVector::DotProduct(P - Me->GetActorLocation(), Me->GetControlRotation().Vector()) <= 0.f) { continue; }
			const FVector S = Project(P);
			const FString Tag = FString::Printf(TEXT("%s%s%s"), It->GetHeroInfo().Name, It->HasCure() ? TEXT("  [CURE]") : TEXT(""), It->IsDowned() ? TEXT("  DOWN") : TEXT(""));
			Text(Tag, S.X, S.Y, It->IsDowned() ? Danger : It->GetHeroInfo().Color, 0.85f, true);
		}

		// Dropped cure countdown.
		if (GS->bCureDropped)
		{
			const int32 Left = FMath::Max(0, FMath::CeilToInt(GS->CureDropDeadline - SNow));
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f), CX - 260.f, H * 0.3f - 6.f, 520.f, 44.f);
			Text(FString::Printf(TEXT("THE CURE IS ON THE FLOOR  %ds"), Left), CX, H * 0.3f, Danger, 1.4f, true);
		}

		// Alert banner for 4 seconds.
		const float AlertAge = GS->GetServerWorldTimeSeconds() - GS->AlertTime;
		if (!GS->Alert.IsEmpty() && AlertAge < 4.f)
		{
			const float A = FMath::Clamp((4.f - AlertAge) * 2.f, 0.f, 1.f);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.5f * A), CX - 330.f, H * 0.24f - 6.f, 660.f, 40.f);
			Text(GS->Alert, CX, H * 0.24f, FLinearColor(Amber.R, Amber.G, Amber.B, A), 1.2f, true);
		}

		// Top right: kills and zombies alive.
		Text(FString::Printf(TEXT("KILLS  %d"), GS->Kills), W - 200.f, 24.f, OffWhite, 1.f, false);
		Text(FString::Printf(TEXT("INFECTED  %d"), GS->ZombiesAlive), W - 200.f, 48.f, FLinearColor(1, 1, 1, 0.6f), 0.9f, false);
	}

	if (!Me) { return; }

	const float SNow = GS ? GS->GetServerWorldTimeSeconds() : 0.f;
	const FHeroInfo& Info = Me->GetHeroInfo();

	// Bottom left, above health: hero, ability, shove charges.
	{
		const float X = 40.f, Y = H - 190.f;
		DrawRect(Dim, X - 10.f, Y - 6.f, 300.f, 84.f);
		Text(FString::Printf(TEXT("%s  /  %s"), Info.Name, Info.Weapon), X, Y, Info.Color, 1.1f, false);
		const float AbilityLeft = Me->GetAbilityReadyTime() - SNow;
		Text(AbilityLeft <= 0.f ? FString::Printf(TEXT("Q  %s  READY"), Info.Ability) : FString::Printf(TEXT("Q  %s  %ds"), Info.Ability, FMath::CeilToInt(AbilityLeft)),
			X, Y + 28.f, AbilityLeft <= 0.f ? OffWhite : FLinearColor(1, 1, 1, 0.45f), 0.95f, false);
		Text(TEXT("V  SHOVE"), X, Y + 52.f, OffWhite, 0.95f, false);
		for (int32 i = 0; i < 3; ++i)
		{
			const float Fill = FMath::Clamp(Me->GetShoveCharges() - i, 0.f, 1.f);
			DrawRect(FLinearColor(1, 1, 1, 0.15f), X + 100.f + i * 26.f, Y + 56.f, 20.f, 10.f);
			DrawRect(Fill >= 1.f ? OffWhite : FLinearColor(1, 1, 1, 0.4f), X + 100.f + i * 26.f, Y + 56.f, 20.f * Fill, 10.f);
		}
	}

	// Cure carrier panel.
	if (Me->HasCure())
	{
		const float PulseLeft = Me->GetCurePulseReadyTime() - SNow;
		const FLinearColor Ice(0.5f, 0.95f, 1.f);
		DrawRect(Dim, CX - 220.f, H - 110.f, 440.f, 64.f);
		Text(TEXT("YOU CARRY THE CURE"), CX, H - 104.f, Ice, 1.1f, true);
		Text(PulseLeft <= 0.f ? TEXT("G  CURE PULSE READY     T  PASS") : FString::Printf(TEXT("G  CURE PULSE  %ds     T  PASS"), FMath::CeilToInt(PulseLeft)),
			CX, H - 76.f, PulseLeft <= 0.f ? OffWhite : FLinearColor(1, 1, 1, 0.5f), 0.9f, true);
	}

	// Bottom left: health.
	const float HealthPct = Me->GetMaxHealth() > 0.f ? Me->GetHealth() / Me->GetMaxHealth() : 0.f;
	const float BX = 40.f, BY = H - 70.f;
	DrawRect(Dim, BX - 10.f, BY - 34.f, 300.f, 62.f);
	Text(FString::Printf(TEXT("HEALTH  %d"), FMath::RoundToInt(Me->GetHealth())), BX, BY - 28.f, OffWhite, 1.f, false);
	DrawRect(FLinearColor(1, 1, 1, 0.15f), BX, BY + 4.f, 240.f, 12.f);
	DrawRect(HealthPct <= 0.3f ? Danger : OffWhite, BX, BY + 4.f, 240.f * HealthPct, 12.f);

	// Bottom right: ammo.
	DrawRect(Dim, W - 250.f, BY - 34.f, 220.f, 62.f);
	const bool bLow = Me->GetAmmoInMag() <= 6;
	Text(FString::Printf(TEXT("%d"), Me->GetAmmoInMag()), W - 160.f, BY - 30.f, bLow ? Danger : OffWhite, 2.f, true);
	Text(FString::Printf(TEXT("/ %d"), Me->GetAmmoReserve()), W - 90.f, BY - 14.f, FLinearColor(1, 1, 1, 0.6f), 1.f, true);
	if (Me->IsReloading())
	{
		Text(TEXT("RELOADING"), CX, CY + 40.f, Amber, 1.f, true);
	}
	else if (Me->GetAmmoInMag() == 0 && Me->GetAmmoReserve() > 0)
	{
		Text(TEXT("PRESS R TO RELOAD"), CX, CY + 40.f, Danger, 1.f, true);
	}
	else if (Me->GetAmmoInMag() == 0)
	{
		Text(TEXT("OUT OF AMMO - FIND AN AMBER BOX"), CX, CY + 40.f, Danger, 1.f, true);
	}

	// Downed and revive prompts.
	if (Me->IsDead())
	{
		Text(FString::Printf(TEXT("YOU BLED OUT - BACK IN %ds"), FMath::Max(0, FMath::CeilToInt(Me->GetRespawnTime() - SNow))), CX, H * 0.68f, Danger, 1.4f, true);
	}
	else if (Me->IsDowned())
	{
		Text(TEXT("DOWNED - A TEAMMATE CAN REVIVE YOU"), CX, H * 0.68f, Danger, 1.4f, true);
		Text(FString::Printf(TEXT("BLEEDING OUT  %ds"), FMath::Max(0, FMath::CeilToInt(Me->GetBleedOutTime() - SNow))), CX, H * 0.68f + 36.f, OffWhite, 1.f, true);
	}
	else if (Me->GetReviveProgress() > 0.f)
	{
		Text(TEXT("REVIVING"), CX, H * 0.64f, OffWhite, 1.1f, true);
		DrawRect(FLinearColor(1, 1, 1, 0.15f), CX - 150.f, H * 0.64f + 30.f, 300.f, 10.f);
		DrawRect(Amber, CX - 150.f, H * 0.64f + 30.f, 300.f * Me->GetReviveProgress(), 10.f);
	}
	else if (Me->FindReviveTarget())
	{
		Text(TEXT("HOLD F TO REVIVE"), CX, H * 0.64f, Amber, 1.2f, true);
	}
}
