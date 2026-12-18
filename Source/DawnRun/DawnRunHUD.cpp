#include "DawnRunHUD.h"

#include "DawnRunCharacter.h"
#include "DawnRunBeacon.h"
#include "DawnRunAtmosphere.h"
#include "DawnRunVisuals.h"
#include "DawnRunBoss.h"
#include "DawnRunPickup.h"
#include "DawnRunGameState.h"
#include "DawnRunMissionMap.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "DawnRunUI.h"
#include "DawnRunFX.h"
#include "Engine/Texture2D.h"
#include "DawnRunZombie.h"
#include "EngineUtils.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"

namespace
{
	const FLinearColor OffWhite(0.95f, 0.93f, 0.90f);
	const FLinearColor Amber(0.91f, 0.63f, 0.35f);
	const FLinearColor Danger(0.85f, 0.15f, 0.12f);
	const FLinearColor Ice(0.5f, 0.95f, 1.f);
	const FLinearColor Good(0.35f, 1.f, 0.45f);
	// Below the clock, its progress bar and the top-left objective: screen markers never cover them.
	constexpr float MarkerTop = 150.f;

#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarGuidanceCapture(TEXT("dawnrun.DevGuidanceCapture"), 0,
		TEXT("Development QA: 1 captures the opening briefing; 2 captures the map once the run begins; 3 captures the roof approach map."));
#endif

	// Roof geometry is fixed in L_Greybox. While below deck, direct the player through the
	// central spine and the known open access, not diagonally through a wall to the roof ring.
	FVector RoofWaypoint(const FVector& PlayerPos, bool bLift)
	{
		const double ExitY = bLift ? 1500. : -1500.;
		if (PlayerPos.X >= 3960.) { return FVector(bLift ? 4400. : 5050., ExitY, 0.); }
		if (PlayerPos.X >= 2000. && PlayerPos.Y * ExitY > 0. && FMath::Abs(PlayerPos.Y) > 345.)
		{
			return FVector(4015., ExitY, 0.);
		}
		if (FMath::Abs(PlayerPos.Y) > 340.)
		{
			const int32 RoomDoor = FMath::Clamp(FMath::RoundToInt((PlayerPos.X + 3000.) / 2000.), 0, 3);
			return FVector(-3000. + 2000. * RoomDoor, (PlayerPos.Y > 0.) ? 140. : -140., 0.);
		}
		return FVector(3000., FMath::Sign(ExitY) * 405., 0.);
	}

	int32 MissionOfPhase(uint8 Phase)
	{
		switch (ERunPhase(Phase))
		{
		case ERunPhase::CrashSite: return 1;
		case ERunPhase::Keycard:   return 2;
		case ERunPhase::Lab:       return 3;
		case ERunPhase::Roof:      return 4;
		case ERunPhase::Boss:      return 5;
		default:                   return 0;
		}
	}

	FLinearColor WithAlpha(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, C.A * A); }
}

void ADawnRunHUD::Text(const FString& S, float X, float Y, const FLinearColor& Color, float Scale, bool bCenter)
{
	UFont* Font = GEngine->GetLargeFont();
	float W = 0.f, H = 0.f;
	GetTextSize(S, W, H, Font, Scale);
	const float LX = bCenter ? X - W * 0.5f : X;
	// Soft drop shadow: the HUD has no backing boxes, so text must read over a bright street lamp too.
	DrawText(S, FLinearColor(0.f, 0.f, 0.f, 0.65f * Color.A), LX + 1.5f, Y + 1.5f, Font, Scale);
	DrawText(S, Color, LX, Y, Font, Scale);
}

namespace
{
	TArray<FString> Wrap(const FString& S, int32 MaxChars)
	{
		TArray<FString> Out, Words;
		S.ParseIntoArray(Words, TEXT(" "));
		FString Line;
		for (const FString& Word : Words)
		{
			if (!Line.IsEmpty() && Line.Len() + 1 + Word.Len() > MaxChars) { Out.Add(Line); Line.Reset(); }
			Line += (Line.IsEmpty() ? TEXT("") : TEXT(" ")) + Word;
		}
		if (!Line.IsEmpty()) { Out.Add(Line); }
		return Out;
	}
}

void ADawnRunHUD::Bar(float CX, float Y, float Width, float Pct, const FLinearColor& Color, const FString& Label)
{
	DrawRect(FLinearColor(0, 0, 0, 0.35f), CX - Width * 0.5f - 1.f, Y - 1.f, Width + 2.f, 6.f);
	DrawRect(FLinearColor(1, 1, 1, 0.12f), CX - Width * 0.5f, Y, Width, 4.f);
	DrawRect(Color, CX - Width * 0.5f, Y, Width * FMath::Clamp(Pct, 0.f, 1.f), 4.f);
	Text(FString::Printf(TEXT("%s  %d%%"), *Label, FMath::RoundToInt(Pct * 100.f)), CX, Y + 8.f, WithAlpha(Color, 0.85f), 0.75f, true);
}

void ADawnRunHUD::Diamond(const FVector& World, const FString& Label, const FLinearColor& Color, float W, float H)
{
	const APawn* Me = GetOwningPawn();
	if (!Me) { return; }
	const FVector ToTarget = World - Me->GetActorLocation();
	const FVector Screen = Project(World);
	const bool bBehind = FVector::DotProduct(ToTarget, Me->GetControlRotation().Vector()) < 0.f;
	float SX = Screen.X, SY = Screen.Y;
	if (bBehind) { SX = W - SX; SY = H - 60.f; }
	SX = FMath::Clamp(SX, 40.f, W - 40.f);
	SY = FMath::Clamp(SY, MarkerTop, H - 60.f);
	const float D = 9.f;
	DrawLine(SX, SY - D, SX + D, SY, Color, 2.f);
	DrawLine(SX + D, SY, SX, SY + D, Color, 2.f);
	DrawLine(SX, SY + D, SX - D, SY, Color, 2.f);
	DrawLine(SX - D, SY, SX, SY - D, Color, 2.f);
	Text(FString::Printf(TEXT("%s  %dm"), *Label, FMath::RoundToInt(ToTarget.Size() / 100.f)), SX, SY + 14.f, Color, 0.85f, true);
}

bool ADawnRunHUD::DrawCards(ADawnRunGameState* GS, float W, float H)
{
	const float CX = W * 0.5f;
	const float SNow = GS->GetServerWorldTimeSeconds();

	// Staged in-engine checkpoint camera: story context and the next action remain readable together.
	if (!GS->CutsceneId.IsNone() && SNow < GS->CutsceneEnd && IsStoryCutscene(GS->CutsceneId) && CineCam.IsValid())
	{
		const float Scale = FMath::Clamp(H / 900.f, 0.72f, 1.32f);
		const float Top = 72.f * Scale;
		const float Bottom = FMath::Max(H * 0.225f, 155.f * Scale);
		const float Age = FMath::Max(0.f, SNow - CineStartS);
		const float Fade = FMath::Clamp(Age / 0.38f, 0.f, 1.f);
		const float Left = 36.f * Scale;
		const float Base = H - Bottom;
		DrawRect(FLinearColor(0.012f, 0.019f, 0.024f, 0.98f), 0, 0, W, Top);
		DrawRect(FLinearColor(0.012f, 0.019f, 0.024f, 0.98f), 0, Base, W, Bottom);
		DrawRect(WithAlpha(Amber, 0.85f), Left, Top - 12.f * Scale, 38.f * Scale, 2.f * Scale);
		FString Title, Body;
		DawnRunUI::CutsceneText(GS->CutsceneId, Title, Body);
		Text(Title, Left, 13.f * Scale, WithAlpha(Amber, Fade), 2.1f * Scale, false);
		float SkipW = 0.f, SkipH = 0.f;
		const FString Skip = TEXT("DAWN CLOCK PAUSED   |   ENTER TO SKIP");
		GetTextSize(Skip, SkipW, SkipH, GEngine->GetLargeFont(), 1.08f * Scale);
		Text(Skip, W - Left - SkipW, 21.f * Scale, WithAlpha(OffWhite, 0.84f), 1.08f * Scale, false);

		TArray<FString> Lines, Context;
		FString Instruction;
		Body.ParseIntoArrayLines(Lines, true);
		for (const FString& Line : Lines)
		{
			if (Line.StartsWith(TEXT("NEXT:"))) { Instruction = Line.Mid(5).TrimStartAndEnd(); }
			else { Context.Add(Line); }
		}
		const float Span = FMath::Max(1.f, GS->CutsceneEnd - CineStartS);
		const auto DrawWrapped = [&](const FString& S, float Y, float Scl, const FLinearColor& Ink)
		{
			TArray<FString> Words;
			S.ParseIntoArray(Words, TEXT(" "), true);
			FString Line;
			for (const FString& Word : Words)
			{
				const FString Trial = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
				float TW = 0.f, TH = 0.f;
				GetTextSize(Trial, TW, TH, GEngine->GetLargeFont(), Scl);
				if (!Line.IsEmpty() && TW > W - 2.f * Left - 32.f * Scale)
				{
					Text(Line, CX, Y, WithAlpha(Ink, Fade), Scl, true);
					Y += 26.f * Scale;
					Line = Word;
				}
				else { Line = Trial; }
			}
			if (!Line.IsEmpty())
			{
				Text(Line, CX, Y, WithAlpha(Ink, Fade), Scl, true);
				Y += 26.f * Scale;
			}
			return Y;
		};
		float BottomLine = Base + 17.f * Scale;
		if (Context.Num() > 0)
		{
			const int32 Index = FMath::Clamp(int32(Age / Span * Context.Num()), 0, Context.Num() - 1);
			BottomLine = DrawWrapped(Context[Index], BottomLine, 1.65f * Scale, OffWhite);
		}
		if (!Instruction.IsEmpty())
		{
			DrawWrapped(FString(TEXT("NEXT  /  ")) + Instruction, BottomLine + 8.f * Scale, 1.72f * Scale, Amber);
		}
		DrawRect(WithAlpha(Amber, 0.85f * Fade), Left, H - 13.f * Scale,
			(W - 2.f * Left) * FMath::Clamp((GS->CutsceneEnd - SNow) / Span, 0.f, 1.f), 2.f * Scale);
		return true;
	}

	// End cards (and a story cutscene with no camera yet): a text card over the key art, with the skip vote.
	if (!GS->CutsceneId.IsNone() && SNow < GS->CutsceneEnd)
	{
		if (UTexture2D* Art = DawnRunUI::KeyArt())
		{
			// Fill the screen, keeping 16:9.
			const float S = FMath::Max(W / 1920.f, H / 1080.f);
			DrawTextureSimple(Art, (W - 1920.f * S) * 0.5f, (H - 1080.f * S) * 0.5f, S);
		}
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.62f), 0, 0, W, H);
		FString Title, Body;
		DawnRunUI::CutsceneText(GS->CutsceneId, Title, Body);
		Text(Title, CX, H * 0.3f, Amber, 2.6f, true);
		TArray<FString> Lines;
		Body.ParseIntoArrayLines(Lines);
		for (int32 i = 0; i < Lines.Num(); ++i) { Text(Lines[i], CX, H * 0.3f + 90.f + i * 34.f, OffWhite, 1.3f, true); }
		if (!GS->IsRunOver())
		{
			Text(TEXT("ENTER  SKIP     THE DAWN CLOCK IS PAUSED"), CX, H - 70.f, FLinearColor(1, 1, 1, 0.55f), 0.9f, true);
		}
		return true;
	}

	// Death slow motion (server slows time when the squad goes down): the fall plays out on screen,
	// darkening to red, before the end card. Nothing else draws, so the moment reads clearly.
	if (GS->Phase == ERunPhase::Lost && GS->CutsceneId.IsNone() && GetWorldSettings()->TimeDilation < 0.95f)
	{
		if (DeathSlowAt < 0.f) { DeathSlowAt = FPlatformTime::Seconds(); }
		const float T = FMath::Clamp(float(FPlatformTime::Seconds() - DeathSlowAt) / 2.5f, 0.f, 1.f);
		const float E = W * (0.18f + 0.1f * T);
		for (int32 i = 0; i < 6; ++i)
		{
			const float A = (0.10f + 0.12f * T) * (1.f - i / 6.f);
			const float D = E * i / 6.f;
			DrawRect(FLinearColor(0.35f, 0.f, 0.f, A), D, 0, E / 6.f, H);
			DrawRect(FLinearColor(0.35f, 0.f, 0.f, A), W - D - E / 6.f, 0, E / 6.f, H);
			DrawRect(FLinearColor(0.35f, 0.f, 0.f, A), 0, D * 0.6f, W, E / 10.f);
			DrawRect(FLinearColor(0.35f, 0.f, 0.f, A), 0, H - D * 0.6f - E / 10.f, W, E / 10.f);
		}
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * T), 0, 0, W, H);
		Text(TEXT("THE SQUAD IS DOWN"), CX, H * 0.42f, WithAlpha(Danger, FMath::Clamp(T * 2.f - 0.4f, 0.f, 1.f)), 2.2f, true);
		return true;
	}
	DeathSlowAt = -1.f;

	// End of run: result, score, the news report and awards.
	if (GS->IsRunOver())
	{
		const bool bWon = GS->Phase == ERunPhase::Won;
		const float CY = H * 0.22f;
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.8f), 0, 0, W, H);
		Text(bWon ? TEXT("EXTRACTED") : TEXT("RUN LOST"), CX, CY, bWon ? Amber : Danger, 3.f, true);
		Text(GS->ResultText, CX, CY + 80.f, OffWhite, 1.3f, true);
		Text(bWon ? FString::Printf(TEXT("SCORE  %d     ZOMBIES KILLED  %d"), GS->Score, GS->Kills) : FString::Printf(TEXT("ZOMBIES KILLED  %d"), GS->Kills), CX, CY + 120.f, OffWhite, 1.1f, true);
		float Y = CY + 180.f;
		Text(TEXT("BREAKING NEWS"), CX, Y, Danger, 1.2f, true);
		Y += 36.f;
		for (const FString& L : Wrap(GS->NewsReport, 90)) { Text(L, CX, Y, OffWhite, 1.f, true); Y += 26.f; }
		Y += 20.f;
		if (GS->Awards.Num() > 0) { Text(TEXT("AWARDS"), CX, Y, Amber, 1.1f, true); Y += 32.f; }
		for (const FString& A : GS->Awards) { Text(A, CX, Y, OffWhite, 1.f, true); Y += 26.f; }
		Text(TEXT("NEW RUN STARTING SOON..."), CX, H - 60.f, FLinearColor(1, 1, 1, 0.5f), 1.f, true);
		return true;
	}
	return false;
}

void ADawnRunHUD::ToggleMissionMap()
{
	const ADawnRunGameState* GS = GetWorld()->GetGameState<ADawnRunGameState>();
	if (GS && !GS->IsRunOver() && GS->CutsceneId.IsNone() && GetOwningPawn())
	{
		bMissionMapOpen = !bMissionMapOpen;
	}
}

void ADawnRunHUD::EnsureLocalScene(ADawnRunCharacter* Me)
{
	if (!Atmosphere.IsValid() && Me)
	{
		for (TActorIterator<ADawnRunAtmosphere> It(GetWorld()); It; ++It) { Atmosphere = *It; }
	}
	if (!Atmosphere.IsValid() && Me)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		Atmosphere = GetWorld()->SpawnActor<ADawnRunAtmosphere>(ADawnRunAtmosphere::StaticClass(), FTransform::Identity, Params);
	}
	if (!Props.IsValid() && Me)
	{
		for (TActorIterator<ADawnRunProps> It(GetWorld()); It; ++It) { Props = *It; }
		if (!Props.IsValid())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.ObjectFlags |= RF_Transient;
			Props = GetWorld()->SpawnActor<ADawnRunProps>(ADawnRunProps::StaticClass(), FTransform::Identity, Params);
		}
	}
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

	if (GS)
	{
		EnsureLocalScene(Me);
		UpdateCinematic(GS, Me);
		UpdateBeacon(GS, Me);
		if (!GS->CutsceneId.IsNone() || GS->IsRunOver()) { bMissionMapOpen = false; }
		if (DrawCards(GS, W, H))
		{
#if !UE_BUILD_SHIPPING
			if (!bDevGuidanceCaptured && CVarGuidanceCapture.GetValueOnGameThread() == 1 && CineCam.IsValid()
				&& GS->GetServerWorldTimeSeconds() - CineStartS > 2.f)
			{
				bDevGuidanceCaptured = true;
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("DawnRun-Checkpoint-QA.png"), true, false);
			}
#endif
			return;
		}
#if !UE_BUILD_SHIPPING
		const int32 CaptureView = CVarGuidanceCapture.GetValueOnGameThread();
		if (!bDevGuidanceCaptured && Me && ((CaptureView == 2 && Now > 12.f) || (CaptureView == 3 && GS->Phase == ERunPhase::Roof)))
		{
			bMissionMapOpen = true;
			bDevGuidanceCaptured = true;
			const TCHAR* File = CaptureView == 3 ? TEXT("DawnRun-Roof-Map-QA.png") : TEXT("DawnRun-Mission-Map-QA.png");
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / File, true, false);
		}
#endif
		if (Me && bMissionMapOpen)
		{
			DawnRunMissionMap::Draw(*this, *Canvas, *GS, *Me);
			return;
		}
	}
	if (Me) { DrawDamagePops(Me); DrawHurtMarkers(Me, CX, CY); }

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
		// Top centre: sunrise clock, M1-M5 tracker, mission, objective, live status.
		const float PanelBottom = DrawObjectivePanel(GS, Me, W);
		const float BarY = PanelBottom + 10.f;

		// Progress bar for timed beats.
		const bool bB = GS->MissionVersion == 1;
		FString BarLabel;
		switch (GS->Phase)
		{
		case ERunPhase::CrashSite: if (!bB) { BarLabel = TEXT("RADIO LINK"); } break;
		case ERunPhase::Lab:       BarLabel = (bB && !GS->bPowerOn) ? TEXT("POWER") : TEXT("COOLER SEAL"); break;
		case ERunPhase::SafeRoom1:
		case ERunPhase::SafeRoom2: BarLabel = TEXT("REST"); break;
		default: break;
		}
		if (!BarLabel.IsEmpty())
		{
			// A hold-out bar that is not filling (nobody in the ring) shows dim.
			const bool bStalled = (GS->Phase == ERunPhase::CrashSite || (GS->Phase == ERunPhase::Lab && (!bB || GS->bPowerOn))) && GS->InZoneCount == 0;
			Bar(CX, BarY, 460.f, GS->HoldProgress, bStalled ? FLinearColor(0.6f, 0.45f, 0.3f) : Amber, bStalled ? BarLabel + TEXT("  (PAUSED)") : BarLabel);
		}

		// Subject Seven's health.
		if (GS->Phase == ERunPhase::Boss)
		{
			Bar(CX, BarY, 620.f, GS->BossHealthPct, Danger, FString::Printf(TEXT("SUBJECT SEVEN  -  PHASE %d"), GS->BossPhase));
		}

		// Objective marker: a pulsing diamond on screen, or an arrow on the screen edge when it is off-screen.
		FString Label = GS->GetObjectiveLabel();
		if (!Label.IsEmpty() && Me && !FVector(GS->ObjectiveLocation).IsZero())
		{
			const FVector PlayerPos = Me->GetActorLocation();
			const bool bGroundApproach = GS->Phase == ERunPhase::Roof && !GS->bCureDropped && PlayerPos.Z < 490.f;
			FVector Obj = GS->ObjectiveLocation;
			if (bGroundApproach)
			{
				Obj = RoofWaypoint(PlayerPos, GS->bRoofRouteUsesLift);
				Label = GS->bRoofRouteUsesLift ? TEXT("VIA SERVICE LIFT") : TEXT("VIA EXTERIOR STAIRS");
			}
			const bool bInZone = !bGroundApproach && GS->ObjectiveRadius > 0.f && FVector::Dist2D(PlayerPos, Obj) <= GS->ObjectiveRadius
				&& FMath::Abs(PlayerPos.Z - Obj.Z) < 400.f;
			const float Lift = GS->Phase == ERunPhase::Boss ? 320.f : 120.f;
			ObjectiveMarker(Obj + FVector(0, 0, Lift), Label, GS->bCureDropped ? Ice : Amber, W, H, bInZone);
		}

		DrawObjectiveChange(GS, W, H);
		if (Me) { DrawPickupTags(Me, W, H); }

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

		// M4: everyone else gets a marker on the cure carrier.
		if (Me && GS->Phase == ERunPhase::Roof && !Me->HasCure())
		{
			for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
			{
				if (*It != Me && It->HasCure() && !It->IsOut()) { Diamond(It->GetActorLocation() + FVector(0, 0, 140.f), TEXT("ESCORT THE CURE"), Ice, W, H); }
			}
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

		// Ask Vale map ping for 12 seconds.
		if (Me && SNow - GS->PingTime < 12.f) { Diamond(FVector(GS->PingLocation) + FVector(0, 0, 80.f), TEXT("VALE"), FLinearColor(0.5f, 0.95f, 1.f), W, H); }

		// Radio crackle when Vale starts a new line.
		if (!GS->ValeLine.IsEmpty() && GS->ValeLineTime > HeardValeTime)
		{
			if (HeardValeTime >= 0.f) { DawnRunFX::Sound2D(GetWorld(), TEXT("S_Radio"), 0.7f); }
			HeardValeTime = GS->ValeLineTime;
		}

		// Player pings for 8 seconds, and a marker over any teammate a Grabber holds.
		for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It && Me; ++It)
		{
			if (It->GetPingTime() > HeardPingTime && SNow - It->GetPingTime() < 1.f)
			{
				HeardPingTime = It->GetPingTime();
				DawnRunFX::Sound2D(GetWorld(), TEXT("S_Ping"), 0.8f);
			}
			const FHeroInfo& PInfo = It->GetHeroInfo();
			if (SNow - It->GetPingTime() < 8.f)
			{
				const FString PingLabel = It->IsPingOnZombie() ? FString::Printf(TEXT("%s: ZOMBIE"), PInfo.Name) : FString(PInfo.Name);
				Diamond(It->GetPingSpot() + FVector(0, 0, 60.f), PingLabel, PInfo.Color, W, H);
			}
			if (It->IsPinned() && *It != Me) { Diamond(It->GetActorLocation() + FVector(0, 0, 110.f), FString::Printf(TEXT("%s IS PINNED"), PInfo.Name), Danger, W, H); }
		}
		if (Me && Me->IsPinned())
		{
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), CX - 300.f, H * 0.62f - 6.f, 600.f, 40.f);
			Text(TEXT("PINNED!  A teammate must shoot or shove it off"), CX, H * 0.62f, Danger, 1.2f, true);
		}

		// Dr. Vale's radio subtitles.
		const float ValeAge = SNow - GS->ValeLineTime;
		const float SubY = H - 190.f;
		if (GS->bValeWaiting)
		{
			const int32 Dots = int32(Now * 3.f) % 4;
			Text(FString(TEXT("Vale is on the radio")) + FString::ChrN(Dots, '.'), CX, SubY, FLinearColor(0.5f, 0.95f, 1.f, 0.8f), 1.f, true);
		}
		else if (!GS->ValeLine.IsEmpty() && ValeAge < 8.f)
		{
			TArray<FString> Lines = Wrap(TEXT("VALE:  ") + GS->ValeLine, 80);
			const float Y0 = SubY - (Lines.Num() - 1) * 24.f;
			DrawRect(FLinearColor(0, 0, 0, 0.5f), CX - 440.f, Y0 - 6.f, 880.f, Lines.Num() * 24.f + 10.f);
			for (int32 i = 0; i < Lines.Num(); ++i) { Text(Lines[i], CX, Y0 + i * 24.f, FLinearColor(0.5f, 0.95f, 1.f), 1.f, true); }
		}

		// Top right: kills, and the Ask Vale hint only while it is available. Zombie count and difficulty
		// are secondary (the end-of-run card has them), so they are off the play screen.
		Text(FString::Printf(TEXT("%d KILLS"), GS->Kills), W - 40.f - 120.f, 22.f, WithAlpha(OffWhite, 0.8f), 0.85f, false);
		if (GS->AskValeReadyTime - SNow <= 0.f) { Text(TEXT("H  ASK VALE"), W - 160.f, 44.f, WithAlpha(Ice, 0.55f), 0.7f, false); }
	}

	if (!Me) { return; }

	const float SNow = GS ? GS->GetServerWorldTimeSeconds() : 0.f;
	const FHeroInfo& Info = Me->GetHeroInfo();

	// ---- Bottom left: health (cross icon + thin bar), with abilities as one quiet line above it.
	const float BX = 44.f, BY = H - 58.f;
	{
		const float HealthPct = Me->GetMaxHealth() > 0.f ? Me->GetHealth() / Me->GetMaxHealth() : 0.f;
		const bool bLowHp = HealthPct <= 0.3f;
		const float Pulse = bLowHp ? 0.6f + 0.4f * FMath::Sin(Now * 7.f) : 1.f;
		const FLinearColor HpC = WithAlpha(bLowHp ? Danger : FLinearColor(0.62f, 0.78f, 0.62f), Pulse);
		// Medical cross in a thin ring.
		const float IC = BX + 14.f, IY = BY + 3.f, R = 15.f;
		for (int32 i = 0; i < 20; ++i)
		{
			const float A0 = i * 2.f * PI / 20.f, A1 = (i + 1) * 2.f * PI / 20.f;
			DrawLine(IC + R * FMath::Cos(A0), IY + R * FMath::Sin(A0), IC + R * FMath::Cos(A1), IY + R * FMath::Sin(A1), FLinearColor(1, 1, 1, 0.45f), 1.5f);
		}
		DrawRect(OffWhite, IC - 2.f, IY - 7.f, 4.f, 14.f);
		DrawRect(OffWhite, IC - 7.f, IY - 2.f, 14.f, 4.f);
		const float BarX = BX + 40.f, BarW = 190.f;
		DrawRect(FLinearColor(0, 0, 0, 0.4f), BarX - 1.f, IY - 4.f, BarW + 2.f, 8.f);
		DrawRect(FLinearColor(1, 1, 1, 0.12f), BarX, IY - 3.f, BarW, 6.f);
		DrawRect(HpC, BarX, IY - 3.f, BarW * HealthPct, 6.f);
		Text(FString::Printf(TEXT("%d"), FMath::RoundToInt(Me->GetHealth())), BarX + BarW + 10.f, IY - 9.f, WithAlpha(OffWhite, 0.75f), 0.8f, false);

		// Abilities: Q, X and the shove pips, all dim until ready.
		const float AY = BY - 34.f;
		const float AbilityLeft = Me->GetAbilityReadyTime() - SNow;
		const float Ult = Me->GetUltCharge();
		const FString Q = AbilityLeft <= 0.f ? FString::Printf(TEXT("Q %s"), Info.Ability) : FString::Printf(TEXT("Q %ds"), FMath::CeilToInt(AbilityLeft));
		Text(Q, BX, AY, AbilityLeft <= 0.f ? WithAlpha(Info.Color, 0.9f) : FLinearColor(1, 1, 1, 0.35f), 0.7f, false);
		const FString X = Ult >= 1.f ? FString::Printf(TEXT("X %s"), GetUltName(Me->GetHero())) : FString::Printf(TEXT("X %d%%"), FMath::FloorToInt(Ult * 100.f));
		Text(X, BX + 150.f, AY, Ult >= 1.f ? WithAlpha(Info.Color, 0.9f) : FLinearColor(1, 1, 1, 0.35f), 0.7f, false);
		Text(TEXT("V"), BX + 240.f, AY, FLinearColor(1, 1, 1, 0.45f), 0.7f, false);
		for (int32 i = 0; i < 3; ++i)
		{
			const float Fill = FMath::Clamp(Me->GetShoveCharges() - i, 0.f, 1.f);
			DrawRect(FLinearColor(1, 1, 1, 0.12f), BX + 256.f + i * 12.f, AY + 5.f, 8.f, 6.f);
			DrawRect(FLinearColor(1, 1, 1, Fill >= 1.f ? 0.75f : 0.3f), BX + 256.f + i * 12.f, AY + 5.f, 8.f * Fill, 6.f);
		}
	}

	// Cure carrier: one line, bottom centre.
	if (Me->HasCure())
	{
		const float PulseLeft = Me->GetCurePulseReadyTime() - SNow;
		Text(PulseLeft <= 0.f ? TEXT("CURE   G PULSE   T PASS") : FString::Printf(TEXT("CURE   G PULSE %ds   T PASS"), FMath::CeilToInt(PulseLeft)),
			CX, H - 60.f, PulseLeft <= 0.f ? Ice : WithAlpha(Ice, 0.6f), 0.9f, true);
	}

	// ---- Bottom right: what is in your hands (big), its ammo as a pip strip, and the three slots.
	{
		const float RX = W - 44.f;   // right edge
		const bool bKnife = Me->IsKnifeOut();
		const EWeapon InHands = Me->GetWeapon();
		const EWeapon Other = Me->GetOtherWeapon();
		if (bKnife)
		{
			const bool bReady = Now >= Me->GetKnifeReadyTime();
			Text(TEXT("KNIFE"), RX - 200.f, BY - 30.f, OffWhite, 1.6f, false);
			Text(bReady ? TEXT("MELEE") : TEXT("..."), RX - 200.f, BY + 6.f, FLinearColor(1, 1, 1, bReady ? 0.5f : 0.3f), 0.75f, false);
		}
		else
		{
			const int32 Mag = Me->GetAmmoInMag();
			const int32 Size = FMath::Max(1, Me->GetWeaponInfo().MagSize);
			const bool bLow = Mag <= FMath::Max(2, Size / 5);
			Text(FString::Printf(TEXT("%d"), Mag), RX - 200.f, BY - 34.f, bLow ? Danger : OffWhite, 2.f, false);
			Text(FString::Printf(TEXT("/ %d"), Me->GetAmmoReserve()), RX - 140.f, BY - 18.f, FLinearColor(1, 1, 1, 0.55f), 0.9f, false);
			// One tick per round left in the mag (grouped for big mags).
			const int32 Per = Size > 40 ? 4 : (Size > 20 ? 2 : 1);
			const int32 Ticks = (Size + Per - 1) / Per, Lit = (Mag + Per - 1) / Per;
			const float TW = FMath::Min(6.f, 170.f / Ticks);
			for (int32 i = 0; i < Ticks; ++i)
			{
				DrawRect(i < Lit ? WithAlpha(bLow ? Danger : OffWhite, 0.8f) : FLinearColor(1, 1, 1, 0.12f), RX - 200.f + i * TW, BY + 10.f, FMath::Max(1.5f, TW - 2.f), 9.f);
			}
		}

		// Slots: 1 and 2 guns, 3 knife. The one in hand is bright and underlined in its colour.
		const float SY = BY - 60.f;
		float SX = RX - 200.f;
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			const bool bActive = Slot == 2 ? bKnife : (!bKnife && Slot == Me->GetActiveSlot());
			const EWeapon InSlot = Slot == 2 ? EWeapon::None : (Slot == Me->GetActiveSlot() ? InHands : Other);
			FString Name = Slot == 2 ? FString(TEXT("KNIFE")) : (InSlot == EWeapon::None ? FString(TEXT("--")) : FString(GetWeaponInfo(InSlot).Name));
			if (Name.Len() > 9) { Name = Name.Left(8) + TEXT("."); }
			const FString Label = FString::Printf(TEXT("%d %s"), Slot + 1, *Name);
			UFont* Font = GEngine->GetLargeFont();
			float LW = 0.f, LH = 0.f;
			GetTextSize(Label, LW, LH, Font, 0.65f);
			const bool bEmpty = Slot < 2 && InSlot == EWeapon::None;
			Text(Label, SX, SY, bActive ? OffWhite : FLinearColor(1, 1, 1, bEmpty ? 0.2f : 0.4f), 0.65f, false);
			if (bActive) { DrawRect(Slot == 2 ? FLinearColor(0.7f, 0.72f, 0.75f) : GetWeaponInfo(InSlot).Color, SX, SY + LH + 1.f, LW, 2.f); }
			SX += LW + 14.f;
		}
	}

	// Centre prompts: short, under the crosshair.
	if (!Me->IsKnifeOut())
	{
		if (Me->IsReloading())
		{
			Text(TEXT("RELOADING"), CX, CY + 40.f, WithAlpha(Amber, 0.85f), 0.8f, true);
		}
		else if (Me->GetAmmoInMag() == 0 && Me->GetAmmoReserve() > 0)
		{
			Text(TEXT("R  RELOAD"), CX, CY + 40.f, Danger, 0.9f, true);
		}
		else if (Me->GetAmmoInMag() == 0)
		{
			Text(TEXT("OUT OF AMMO   3  KNIFE"), CX, CY + 40.f, Danger, 0.9f, true);
		}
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

// ---------- Objectives ----------

float ADawnRunHUD::DrawObjectivePanel(ADawnRunGameState* GS, ADawnRunCharacter* Me, float W)
{
	const float CX = W * 0.5f;

	// Top centre: just the sunrise clock. Bars for timed beats hang under it.
	const int32 Secs = FMath::CeilToInt(GS->SecondsToSunrise);
	Text(FString::Printf(TEXT("%d:%02d"), Secs / 60, Secs % 60), CX, 16.f, Secs <= 60 ? Danger : WithAlpha(Amber, 0.9f), 1.1f, true);
	Text(TEXT("TO SUNRISE"), CX, 42.f, FLinearColor(1, 1, 1, 0.35f), 0.6f, true);
	Text(TEXT("M  MAP"), W - 93.f, 27.f, WithAlpha(OffWhite, 0.76f), 0.66f, false);

	// Top left: mission, objective, and the live status only when it says something.
	FLinearColor StatusColor = OffWhite;
	const FString Objective = GS->GetObjectiveText();
	const FString Status = StatusLine(GS, Me, StatusColor);
	const float X = 44.f, Y = 22.f;
	const int32 Mission = GS->MissionNumber();
	DrawRect(WithAlpha(Amber, 0.8f), X - 12.f, Y + 2.f, 3.f, Status.IsEmpty() ? 42.f : 64.f);
	const FString Title = Mission > 0 && !GS->IsRest() ? FString::Printf(TEXT("M%d / 5   %s"), Mission, *GS->GetMissionTitle()) : GS->GetMissionTitle();
	Text(Title, X, Y, WithAlpha(Amber, 0.85f), 0.7f, false);
	Text(Objective, X, Y + 20.f, OffWhite, 0.9f, false);
	if (!Status.IsEmpty()) { Text(Status, X, Y + 44.f, StatusColor, 0.7f, false); }
	return 62.f;
}

FString ADawnRunHUD::StatusLine(ADawnRunGameState* GS, ADawnRunCharacter* Me, FLinearColor& OutColor) const
{
	OutColor = OffWhite;
	if (GS->bCureDropped || GS->IsRunOver()) { return FString(); }
	const bool bB = GS->MissionVersion == 1;
	const float Blink = 0.55f + 0.45f * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.f);
	const int32 In = GS->InZoneCount;
	const int32 All = FMath::Max(1, GS->StandingPlayers);

	auto HoldStatus = [&](const TCHAR* What) -> FString
	{
		if (In == 0) { OutColor = WithAlpha(Danger, Blink); return TEXT("PAUSED - NOBODY IN THE RING. GET IN IT!"); }
		OutColor = Good;
		return FString::Printf(TEXT("IN THE RING  %d/%d   -   %s"), In, All, What);
	};

	switch (GS->Phase)
	{
	case ERunPhase::CrashSite:
		if (!bB) { return HoldStatus(TEXT("MORE PLAYERS, FASTER LINK")); }
		OutColor = In >= All ? Good : Amber;
		return FString::Printf(TEXT("AT THE DOORS  %d/%d   -   THE WHOLE SQUAD MUST GET THERE"), In, All);

	case ERunPhase::Keycard:
		return bB ? TEXT("DORSEY IS THE ARMORED BRUTE - SHOOT HIS BACK, THEN GRAB THE BLUE KEYCARD")
			: TEXT("FOLLOW THE MARKER - THE KEYCARD GLOWS BLUE");

	case ERunPhase::Lab:
		if (bB && !GS->bPowerOn)
		{
			const bool bNear = Me && FVector::Dist(Me->GetActorLocation(), FVector(GS->ObjectiveLocation)) <= FMath::Max(GS->ObjectiveRadius, 300.f);
			OutColor = bNear ? Good : Amber;
			return bNear ? FString::Printf(TEXT("HOLD F AT THE SWITCH  %d%%"), FMath::RoundToInt(GS->HoldProgress * 100.f))
				: FString(TEXT("FIND THE POWER SWITCH - FOLLOW THE MARKER"));
		}
		return HoldStatus(TEXT("MORE PLAYERS, FASTER SEAL"));

	case ERunPhase::Roof:
		if (Me && Me->HasCure())
		{
			OutColor = Ice;
			return Me->GetActorLocation().Z < 490.f
				? (GS->bRoofRouteUsesLift ? TEXT("YOU HAVE THE CURE  /  STEP ONTO THE SERVICE LIFT") : TEXT("YOU HAVE THE CURE  /  TAKE THE EXTERIOR RAMP"))
				: TEXT("YOU HAVE THE CURE  /  ENTER THE MARKED ROOFTOP RING");
		}
		for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
		{
			if (It->HasCure()) { OutColor = Ice; return FString::Printf(TEXT("ESCORT %s TO THE ROOF - ONLY THE CARRIER COUNTS"), It->GetHeroInfo().Name); }
		}
		return FString();

	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2:
		OutColor = Good;
		return FString::Printf(TEXT("NEXT MISSION IN %ds   -   SUPPLIES AND A GUN AT THE MARKER"), FMath::Max(0, FMath::CeilToInt((1.f - GS->HoldProgress) * 25.f)));

	case ERunPhase::Boss:
	{
		const ADawnRunBoss* Boss = nullptr;
		for (TActorIterator<ADawnRunBoss> It(GetWorld()); It; ++It) { if (!It->IsDead()) { Boss = *It; break; } }
		if (Boss && Boss->IsWeakPointOpen()) { OutColor = WithAlpha(Good, Blink); return TEXT("WEAK POINT OPEN - SHOOT THE GLOWING BACK!"); }
		if (GS->BossPhase <= 1) { OutColor = Amber; return TEXT("BREAK ITS ARMOR - STICKY BOMBS AND SHOTGUNS"); }
		if (GS->BossPhase == 2) { OutColor = Amber; return TEXT("THIN THE SWARM, STAY OFF THE STEAM VENTS, HIT ITS BACK"); }
		OutColor = Amber;
		return TEXT("GET BEHIND IT - THE BACK OPENS EVERY FEW SECONDS");
	}

	case ERunPhase::Escape:
		OutColor = In >= All ? Good : Amber;
		return FString::Printf(TEXT("ON THE PAD  %d/%d   -   EVERYONE STANDING, WITH THE CURE"), In, All);

	default:
		return FString();
	}
}

void ADawnRunHUD::ObjectiveMarker(const FVector& World, const FString& Label, const FLinearColor& Color, float W, float H, bool bInZone)
{
	const APawn* Me = GetOwningPawn();
	if (!Me) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Eye = Me->GetPawnViewLocation();
	const FVector To = World - Eye;
	const int32 Meters = FMath::RoundToInt(To.Size() / 100.f);
	const FString Caption = bInZone ? FString::Printf(TEXT("%s  -  YOU ARE IN THE ZONE"), *Label) : FString::Printf(TEXT("%s  %dm"), *Label, Meters);
	const FLinearColor C = bInZone ? Good : Color;

	const FRotator View = Me->GetControlRotation();
	const bool bBehind = FVector::DotProduct(To, View.Vector()) <= 0.f;
	const FVector Screen = Project(World);
	const float Margin = 70.f;
	const bool bOffScreen = bBehind || Screen.X < Margin || Screen.X > W - Margin || Screen.Y < MarkerTop || Screen.Y > H - Margin;

	if (!bOffScreen)
	{
		// Pulsing double diamond.
		const float D = 12.f + 3.f * FMath::Sin(Now * 5.f);
		for (const float S : { D, D + 6.f })
		{
			const float T = S == D ? 3.f : 1.5f;
			DrawLine(Screen.X, Screen.Y - S, Screen.X + S, Screen.Y, C, T);
			DrawLine(Screen.X + S, Screen.Y, Screen.X, Screen.Y + S, C, T);
			DrawLine(Screen.X, Screen.Y + S, Screen.X - S, Screen.Y, C, T);
			DrawLine(Screen.X - S, Screen.Y, Screen.X, Screen.Y - S, C, T);
		}
		Text(Caption, Screen.X, Screen.Y + D + 12.f, C, 1.f, true);
		return;
	}

	// Off-screen: an arrow on the screen edge, pointing the way to turn.
	const FVector Local = View.UnrotateVector(To);   // X forward, Y right, Z up
	FVector2D Dir = FVector2D(Local.Y, -Local.Z).GetSafeNormal();
	if ((bBehind && FMath::Abs(Local.Y) < 1.f) || Dir.IsNearlyZero()) { Dir = FVector2D(0.f, 1.f); }
	const FVector2D Centre(W * 0.5f, (H + MarkerTop) * 0.5f);
	const float HalfW = W * 0.5f - Margin, HalfH = (H - MarkerTop) * 0.5f - Margin;
	const float T = FMath::Min(Dir.X != 0.f ? HalfW / FMath::Abs(Dir.X) : 1e6f, Dir.Y != 0.f ? HalfH / FMath::Abs(Dir.Y) : 1e6f);
	const FVector2D Pos = Centre + Dir * T;
	const FVector2D Perp(-Dir.Y, Dir.X);
	const float Bob = 4.f * FMath::Sin(Now * 6.f);
	const FVector2D Tip = Pos + Dir * (18.f + Bob);
	const FVector2D L = Pos - Dir * 6.f + Perp * 14.f;
	const FVector2D R = Pos - Dir * 6.f - Perp * 14.f;
	DrawLine(Tip.X, Tip.Y, L.X, L.Y, C, 3.f);
	DrawLine(L.X, L.Y, R.X, R.Y, C, 3.f);
	DrawLine(R.X, R.Y, Tip.X, Tip.Y, C, 3.f);
	const FVector2D TextAt = Pos - Dir * 40.f;
	Text(Caption, FMath::Clamp(TextAt.X, 160.f, W - 160.f), FMath::Clamp(TextAt.Y - 10.f, MarkerTop, H - 40.f), C, 0.9f, true);
}

void ADawnRunHUD::DrawObjectiveChange(ADawnRunGameState* GS, float W, float H)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FString Objective = GS->GetObjectiveText();
	if (Objective != SeenObjective)
	{
		// The first objective of the run is the start, not a change.
		if (!SeenObjective.IsEmpty() && !GS->IsRunOver())
		{
			ObjectiveChangedAt = Now;
			CompletedMission = uint8(GS->Phase) != SeenPhase ? MissionOfPhase(SeenPhase) : 0;
			DawnRunFX::Sound2D(GetWorld(), CompletedMission > 0 ? TEXT("S_UI_Kill") : TEXT("S_Ping"), 0.9f, CompletedMission > 0 ? 0.8f : 1.f);
		}
		SeenObjective = Objective;
		SeenPhase = uint8(GS->Phase);
	}

	const float Age = Now - ObjectiveChangedAt;
	const float Length = 4.5f;
	// The dropped-cure countdown has its own banner in the same place.
	if (Age >= Length || GS->IsRunOver() || GS->bCureDropped) { return; }
	const float A = FMath::Clamp(Age / 0.25f, 0.f, 1.f) * FMath::Clamp((Length - Age) / 1.f, 0.f, 1.f);
	const float CX = W * 0.5f;
	float Y = H * 0.33f;
	const float BoxH = CompletedMission > 0 ? 150.f : 96.f;
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.6f * A), CX - 420.f, Y - 10.f, 840.f, BoxH);
	if (CompletedMission > 0)
	{
		Text(FString::Printf(TEXT("M%d COMPLETE"), CompletedMission), CX, Y, WithAlpha(Amber, A), 1.8f, true);
		Y += 50.f;
	}
	Text(TEXT("NEW OBJECTIVE"), CX, Y, FLinearColor(1, 1, 1, 0.6f * A), 0.9f, true);
	Text(Objective, CX, Y + 24.f, WithAlpha(OffWhite, A), 1.3f, true);
	if (CompletedMission > 0 && CompletedMission < 5)
	{
		Text(TEXT("A GUN AND AMMO WERE LEFT WHERE YOU FINISHED"), CX, Y + 62.f, WithAlpha(Good, A), 0.9f, true);
	}
}

void ADawnRunHUD::DrawPickupTags(ADawnRunCharacter* Me, float W, float H)
{
	const FVector Eye = Me->GetPawnViewLocation();
	const FVector Fwd = Me->GetControlRotation().Vector();
	auto Tag = [&](const FVector& At, const FString& S, const FLinearColor& C, float MaxDist, float Scale)
	{
		const FVector To = At - Eye;
		const float Dist = To.Size();
		if (Dist > MaxDist || FVector::DotProduct(To, Fwd) <= 0.f) { return; }
		const FVector P = Project(At);
		if (P.X < 0.f || P.X > W || P.Y < 0.f || P.Y > H) { return; }
		const float Fade = FMath::Clamp((MaxDist - Dist) / (MaxDist * 0.3f), 0.f, 1.f);
		Text(FString::Printf(TEXT("%s  %dm"), *S, FMath::RoundToInt(Dist / 100.f)), P.X, P.Y, WithAlpha(C, Fade), Scale, true);
	};

	for (TActorIterator<ADawnRunPickup> It(GetWorld()); It; ++It)
	{
		Tag(It->GetActorLocation() + FVector(0, 0, 45.f), It->GetLabel(), It->GetGlowColor(), 1400.f, 0.75f);
	}
	for (TActorIterator<ADawnRunWeaponPickup> It(GetWorld()); It; ++It)
	{
		const FWeaponInfo& Info = GetWeaponInfo(It->GetWeapon());
		Tag(It->GetActorLocation() + FVector(0, 0, 50.f), Info.Name, Info.Color, 2500.f, 0.85f);
	}

	// Within reach of a gun: the E prompt, and what it costs.
	if (Me->IsOut()) { return; }
	if (const ADawnRunWeaponPickup* Gun = Me->FindWeaponPickup())
	{
		const EWeapon Found = Gun->GetWeapon();
		const FWeaponInfo& Info = GetWeaponInfo(Found);
		const float CX = W * 0.5f, Y = H * 0.5f + 70.f;
		FString Sub;
		if (Found == Me->GetWeapon() || Found == Me->GetOtherWeapon()) { Sub = TEXT("(TAKES ITS AMMO)"); }
		else if (Me->GetOtherWeapon() == EWeapon::None) { Sub = TEXT("(GOES IN YOUR FREE SLOT)"); }
		else { Sub = FString::Printf(TEXT("(DROPS YOUR %s)"), Me->GetWeaponInfo().Name); }
		DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), CX - 220.f, Y - 6.f, 440.f, 56.f);
		Text(FString::Printf(TEXT("E  PICK UP %s"), Info.Name), CX, Y, Info.Color, 1.15f, true);
		Text(Sub, CX, Y + 28.f, FLinearColor(1, 1, 1, 0.6f), 0.8f, true);
	}
}

void ADawnRunHUD::UpdateBeacon(ADawnRunGameState* GS, ADawnRunCharacter* Me)
{
	const bool bGroundApproach = GS && Me && GS->Phase == ERunPhase::Roof && !GS->bCureDropped
		&& Me->GetActorLocation().Z < 490.f;
	const bool bWanted = GS && Me && !bGroundApproach && !GS->IsRunOver() && GS->CutsceneId.IsNone()
		&& !GS->GetObjectiveLabel().IsEmpty() && !FVector(GS->ObjectiveLocation).IsZero();
	if (!bWanted)
	{
		if (Beacon.IsValid()) { Beacon->Hide(); }
		return;
	}
	if (!Beacon.IsValid())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		Beacon = GetWorld()->SpawnActor<ADawnRunBeacon>(ADawnRunBeacon::StaticClass(), FTransform::Identity, Params);
		if (!Beacon.IsValid()) { return; }
	}
	const FVector Where = GS->ObjectiveLocation;
	const float R = GS->ObjectiveRadius;
	const FVector MeLoc = Me->GetActorLocation();
	const bool bInside = R > 0.f && FVector::Dist2D(MeLoc, Where) <= R && FMath::Abs(MeLoc.Z - Where.Z) < 400.f;
	Beacon->Show(Where, R, GS->bCureDropped ? Ice : Amber, GS->Phase != ERunPhase::Boss, bInside);
}

void ADawnRunHUD::DrawDamagePops(ADawnRunCharacter* Me)
{
	const float Now = GetWorld()->GetTimeSeconds();
	for (const FDawnRunDamagePop& P : Me->GetDamagePops())
	{
		const float Age = Now - P.Time;
		if (Age > 0.9f || Age < 0.f) { continue; }
		// Rises and drifts, pops big then settles, fades out at the end.
		const FVector World = P.Where + FVector(0.f, 0.f, 25.f + Age * 70.f);
		const FVector S = Project(World);
		if (S.Z <= 0.f) { continue; }
		const float Pop = Age < 0.08f ? FMath::Lerp(2.1f, 1.f, Age / 0.08f) : 1.f;
		const float Alpha = Age > 0.6f ? 1.f - (Age - 0.6f) / 0.3f : 1.f;
		const float Scale = (P.bKill ? 1.25f : (P.bHead ? 1.15f : 0.95f)) * Pop;
		const FLinearColor Col = P.bKill ? FLinearColor(1.f, 0.25f, 0.2f, Alpha) : (P.bHead ? FLinearColor(1.f, 0.85f, 0.2f, Alpha) : FLinearColor(1.f, 1.f, 1.f, Alpha));
		const FString Label = FString::FromInt(P.Amount);
		Text(Label, S.X + 2.f, S.Y + 2.f, FLinearColor(0.f, 0.f, 0.f, 0.7f * Alpha), Scale, true);   // drop shadow
		Text(Label, S.X, S.Y, Col, Scale, true);
	}
}

void ADawnRunHUD::DrawHurtMarkers(ADawnRunCharacter* Me, float CX, float CY)
{
	const float Now = GetWorld()->GetTimeSeconds();
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) { return; }
	const float ViewYaw = PC->GetControlRotation().Yaw;
	for (const FDawnRunHurt& Hurt : Me->GetHurts())
	{
		const float Age = Now - Hurt.Time;
		if (Age > 1.2f || Age < 0.f) { continue; }
		const FVector To = Hurt.From - Me->GetActorLocation();
		// Angle of the attacker relative to where you face: 0 = ahead (top of the circle), 90 = right.
		const float Rel = FMath::DegreesToRadians(FRotator::NormalizeAxis(To.Rotation().Yaw - ViewYaw));
		const float A = 0.85f * (1.f - Age / 1.2f);
		const FLinearColor Red(1.f, 0.1f, 0.06f, A);
		const float R = 110.f;
		const FVector2D Dir(FMath::Sin(Rel), -FMath::Cos(Rel));
		const FVector2D Side(-Dir.Y, Dir.X);
		const FVector2D Tip = FVector2D(CX, CY) + Dir * (R + 22.f);
		const FVector2D BaseL = FVector2D(CX, CY) + Dir * R + Side * 26.f;
		const FVector2D BaseR = FVector2D(CX, CY) + Dir * R - Side * 26.f;
		// A thick chevron pointing outward toward the attacker.
		for (float T = 0.f; T <= 6.f; T += 2.f)
		{
			DrawLine(BaseL.X - Dir.X * T, BaseL.Y - Dir.Y * T, Tip.X - Dir.X * T, Tip.Y - Dir.Y * T, Red, 3.f);
			DrawLine(BaseR.X - Dir.X * T, BaseR.Y - Dir.Y * T, Tip.X - Dir.X * T, Tip.Y - Dir.Y * T, Red, 3.f);
		}
	}
}

// ---------- Cinematic camera ----------

void ADawnRunHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	EndCinematic();
	Super::EndPlay(Reason);
}

void ADawnRunHUD::EndCinematic()
{
	if (APlayerController* PC = PlayerOwner)
	{
		if (bCineInputLocked) { PC->SetIgnoreMoveInput(false); PC->SetIgnoreLookInput(false); bCineInputLocked = false; }
		if (CineCam.IsValid() && PC->GetViewTarget() == CineCam.Get() && PC->GetPawn()) { PC->SetViewTargetWithBlend(PC->GetPawn(), 0.4f); }
	}
	for (const TWeakObjectPtr<UPrimitiveComponent>& C : CineHidden) { if (C.IsValid()) { C->SetVisibility(true); } }
	CineHidden.Reset();
	if (CineCam.IsValid()) { CineCam->SetLifeSpan(0.5f); }
	CineCam.Reset();
	CineId = NAME_None;
}

void ADawnRunHUD::UpdateCinematic(ADawnRunGameState* GS, ADawnRunCharacter* Me)
{
	const float SNow = GS->GetServerWorldTimeSeconds();
	const bool bOn = !GS->CutsceneId.IsNone() && SNow < GS->CutsceneEnd && IsStoryCutscene(GS->CutsceneId) && Me && PlayerOwner;
	if (!bOn) { if (CineCam.IsValid() || bCineInputLocked) { EndCinematic(); } return; }

	UWorld* World = GetWorld();
	if (GS->CutsceneId != CineId || !CineCam.IsValid())
	{
		EndCinematic();
		CineId = GS->CutsceneId;
		CineStartS = SNow;
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.ObjectFlags |= RF_Transient;
		ACameraActor* Cam = World->SpawnActor<ACameraActor>(Me->GetActorLocation(), FRotator::ZeroRotator, P);
		if (!Cam) { return; }
		Cam->GetCameraComponent()->SetFieldOfView(62.f);
		Cam->GetCameraComponent()->bConstrainAspectRatio = false;
		CineCam = Cam;

		// Each location gets a short cut rather than a long camera orbit through hospital walls.
		const FVector Pl = Me->GetActorLocation();
		const FVector Fwd = FRotator(0.f, PlayerOwner->GetControlRotation().Yaw, 0.f).Vector();
		const FVector Eye = Me->GetPawnViewLocation();
		const FString Id = CineId.ToString();
		FVector Obj = GS->ObjectiveLocation;
		if (Obj.IsNearlyZero()) { Obj = Pl + Fwd * 550.f; }
		FVector Ahead = (Obj - Pl).GetSafeNormal2D();
		if (Ahead.IsNearlyZero()) { Ahead = Fwd; }
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Ahead);
		if (Id.StartsWith(TEXT("CSSIntro")) || Id == TEXT("CS01") || Id == TEXT("CS02"))
		{
			CineLook = Obj + FVector(0, 0, 105.f);
			CineAnchor = Eye;
			CineFrom = Eye - Ahead * 300.f + Right * 78.f + FVector(0, 0, 238.f);
			CineTo = Eye - Ahead * 50.f + FVector(0, 0, 38.f);
		}
		else if (Id.StartsWith(TEXT("CSSRoof")))
		{
			const float DoorY = GS->bRoofRouteUsesLift ? 1500.f : -1500.f;
			CineLook = FVector(4015.f, DoorY, 182.f);
			CineAnchor = FVector(3740.f, DoorY, 159.f);
			CineFrom = FVector(3525.f, DoorY - 112.f, 182.f);
			CineTo = FVector(3700.f, DoorY - 35.f, 163.f);
		}
		else if (Id == TEXT("CSSBoss") || Id == TEXT("CSSEscape"))
		{
			CineLook = Obj + FVector(0, 0, 90.f);
			CineAnchor = CineLook;
			CineFrom = CineLook - Ahead * 680.f + Right * 170.f + FVector(0, 0, 165.f);
			CineTo = CineLook - Ahead * 490.f + Right * 110.f + FVector(0, 0, 85.f);
		}
		else
		{
			// Indoors, face into the objective room from its corridor side. Constrain shot height
			// and distance; the visibility sweep below prevents filming from the wrong side of a wall.
			const FVector IntoRoom = FMath::Abs(Obj.Y) > 400.f ? FVector(0, FMath::Sign(Obj.Y), 0) : Ahead;
			const FVector Across = FVector::CrossProduct(FVector::UpVector, IntoRoom);
			CineLook = Obj + FVector(0, 0, 115.f);
			CineAnchor = CineLook - IntoRoom * 75.f;
			CineFrom = CineLook - IntoRoom * 415.f - Across * 95.f + FVector(0, 0, 54.f);
			CineTo = CineLook - IntoRoom * 260.f + Across * 45.f + FVector(0, 0, 23.f);
		}

		TArray<UPrimitiveComponent*> Parts;
		Me->GetComponents<UPrimitiveComponent>(Parts);
		for (UPrimitiveComponent* C : Parts) { if (C->IsVisible()) { C->SetVisibility(false); CineHidden.Add(C); } }
		PlayerOwner->SetViewTarget(Cam);
		if (!bCineInputLocked) { PlayerOwner->SetIgnoreMoveInput(true); PlayerOwner->SetIgnoreLookInput(true); bCineInputLocked = true; }
	}

	ACameraActor* Cam = CineCam.Get();
	const float Dur = FMath::Max(1.f, GS->CutsceneEnd - CineStartS);
	const float T = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((SNow - CineStartS) / Dur, 0.f, 1.f), 2.f);
	FVector Want = FMath::Lerp(CineFrom, CineTo, T);
	// Never film through a wall: pull the camera in toward its anchor like a spring arm.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunCine), false, Me);
	if (GetWorld()->SweepSingleByChannel(Hit, CineAnchor, Want, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(12.f), Q))
	{
		Want = Hit.Location + (CineAnchor - Want).GetSafeNormal() * 10.f;
	}
	Cam->SetActorLocationAndRotation(Want, (CineLook - Want).Rotation());
}
