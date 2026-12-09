#include "DawnRunGameMode.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameState.h"
#include "DawnRunHUD.h"
#include "DawnRunMarker.h"
#include "DawnRunPickup.h"
#include "DawnRunZombie.h"
#include "EngineUtils.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogDawnRun, Log, All);

// Dev only: walks the squad through every objective so the win path can be tested without input.
static TAutoConsoleVariable<int32> CVarDevAutoRun(TEXT("dawnrun.DevAutoRun"), 0, TEXT("1 = teleport players through each objective (testing)."));

ADawnRunGameMode::ADawnRunGameMode()
{
	DefaultPawnClass = ADawnRunCharacter::StaticClass();
	HUDClass = ADawnRunHUD::StaticClass();
	GameStateClass = ADawnRunGameState::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	// shortcut: no TransitionMap yet, so hard travel on restart; turn seamless on when the lobby map exists
	bUseSeamlessTravel = false;
}

ADawnRunGameState* ADawnRunGameMode::RunState() const { return GetGameState<ADawnRunGameState>(); }

TArray<ADawnRunMarker*> ADawnRunGameMode::Markers(EMarkerKind Type) const
{
	TArray<ADawnRunMarker*> Out;
	for (TActorIterator<ADawnRunMarker> It(GetWorld()); It; ++It)
	{
		if (It->MarkerType == Type) { Out.Add(*It); }
	}
	return Out;
}

void ADawnRunGameMode::GetPlayers(TArray<ADawnRunCharacter*>& Out) const
{
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetController()) { Out.Add(*It); }
	}
}

void ADawnRunGameMode::StartPlay()
{
	Super::StartPlay();

	ADawnRunGameState* GS = RunState();
	GS->SecondsToSunrise = RunSeconds;

	// Roll this run: one keycard spot, one lab zone, one exit.
	TArray<ADawnRunMarker*> KeySpots = Markers(EMarkerKind::KeycardSpot);
	if (KeySpots.Num() > 0)
	{
		ADawnRunMarker* Spot = KeySpots[FMath::RandRange(0, KeySpots.Num() - 1)];
		if (ADawnRunPickup* Key = GetWorld()->SpawnActor<ADawnRunPickup>(Spot->GetActorLocation() + FVector(0, 0, 60), FRotator::ZeroRotator))
		{
			Key->InitType(EPickupType::Keycard);
		}
		UE_LOG(LogDawnRun, Log, TEXT("Keycard rolled at %s"), *Spot->GetName());
	}
	TArray<ADawnRunMarker*> Holds = Markers(EMarkerKind::HoldZone);
	TArray<ADawnRunMarker*> Exits = Markers(EMarkerKind::Extraction);
	if (Holds.Num() > 0) { HoldZone = Holds[FMath::RandRange(0, Holds.Num() - 1)]; }
	if (Exits.Num() > 0) { ExitZone = Exits[FMath::RandRange(0, Exits.Num() - 1)]; }
	if (!HoldZone.IsValid() || !ExitZone.IsValid() || KeySpots.Num() == 0)
	{
		UE_LOG(LogDawnRun, Error, TEXT("Map is missing DawnRunMarkers (keycard %d, hold %d, exit %d)"), KeySpots.Num(), Holds.Num(), Exits.Num());
	}

	RefillPickups();
	PushAlert(TEXT("SUNRISE IN 10 MINUTES. FIND THE KEYCARD."));
}

void ADawnRunGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ADawnRunGameState* GS = RunState();
	if (!GS || GS->Phase == ERunPhase::Won || GS->Phase == ERunPhase::Lost) { return; }

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	if (Players.Num() == 0) { return; }

	RunTime += DeltaSeconds;
	GS->SecondsToSunrise = FMath::Max(0.f, GS->SecondsToSunrise - DeltaSeconds);
	if (GS->SecondsToSunrise <= 0.f) { EndRun(false, TEXT("The sun came up. Nobody walks out of here now.")); return; }

	if (GS->Phase == ERunPhase::HoldLab && HoldZone.IsValid())
	{
		int32 Inside = 0;
		for (ADawnRunCharacter* P : Players)
		{
			if (!P->IsDowned() && FVector::Dist2D(P->GetActorLocation(), HoldZone->GetActorLocation()) <= HoldZone->Radius) { ++Inside; }
		}
		if (Inside > 0)
		{
			// More hands, faster synthesis, but even one player can do it.
			GS->HoldProgress = FMath::Min(1.f, GS->HoldProgress + DeltaSeconds * (1.f + 0.25f * (Inside - 1)) / HoldSeconds);
		}
		if (GS->HoldProgress >= 1.f) { SetPhase(ERunPhase::Extract); }
	}
	else if (GS->Phase == ERunPhase::Extract && ExitZone.IsValid())
	{
		bool bAllIn = true;
		for (ADawnRunCharacter* P : Players)
		{
			if (P->IsDowned() || FVector::Dist2D(P->GetActorLocation(), ExitZone->GetActorLocation()) > ExitZone->Radius) { bAllIn = false; break; }
		}
		if (bAllIn) { EndRun(true, FString::Printf(TEXT("Out with %d:%02d of dark to spare."), int32(GS->SecondsToSunrise) / 60, int32(GS->SecondsToSunrise) % 60)); return; }
	}

	TickDirector(DeltaSeconds);

	if (CVarDevAutoRun.GetValueOnGameThread() == 2)
	{
		// Dev: every standing player fires at the nearest live zombie through the real server path.
		for (ADawnRunCharacter* P : Players)
		{
			ADawnRunZombie* Nearest = nullptr;
			float Best = FMath::Square(3000.f);
			for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
			{
				const float D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation());
				if (!It->IsDead() && D < Best) { Best = D; Nearest = *It; }
			}
			if (Nearest) { P->DevShootAt(Nearest->GetActorLocation() + FVector(0, 0, 40.f)); }
		}
	}
	else if (CVarDevAutoRun.GetValueOnGameThread() == 1)
	{
		FVector Goal = FVector::ZeroVector;
		if (GS->Phase == ERunPhase::FindKeycard)
		{
			for (TActorIterator<ADawnRunPickup> It(GetWorld()); It; ++It)
			{
				if (It->GetPickupType() == EPickupType::Keycard) { Goal = It->GetActorLocation(); }
			}
		}
		else if (GS->Phase == ERunPhase::HoldLab && HoldZone.IsValid())
		{
			Goal = HoldZone->GetActorLocation();
			GS->HoldProgress = FMath::Min(1.f, GS->HoldProgress + DeltaSeconds * 9.f / HoldSeconds);
		}
		else if (ExitZone.IsValid()) { Goal = ExitZone->GetActorLocation(); }
		for (int32 i = 0; i < Players.Num() && !Goal.IsZero(); ++i)
		{
			Players[i]->SetHealthForDev();
			Players[i]->TeleportTo(Goal + FVector(i * 60.f, 0.f, 100.f), Players[i]->GetActorRotation());
		}
	}

	PickupAccumulator += DeltaSeconds;
	if (PickupAccumulator >= 45.f) { PickupAccumulator = 0.f; RefillPickups(); }
}

void ADawnRunGameMode::SetPhase(ERunPhase NewPhase)
{
	ADawnRunGameState* GS = RunState();
	GS->Phase = NewPhase;
	if (NewPhase == ERunPhase::HoldLab && HoldZone.IsValid())
	{
		GS->ObjectiveLocation = HoldZone->GetActorLocation();
		PushAlert(TEXT("KEYCARD FOUND. GET TO THE LAB AND HOLD IT."));
	}
	else if (NewPhase == ERunPhase::Extract && ExitZone.IsValid())
	{
		GS->ObjectiveLocation = ExitZone->GetActorLocation();
		PushAlert(TEXT("CURE READY. EVERYONE TO THE ROOF EXIT."));
		// The horde hears the lab doors open.
		TArray<ADawnRunCharacter*> Players;
		GetPlayers(Players);
		for (int32 i = 0; i < 6 && Players.Num() > 0; ++i) { SpawnZombie(Players[0]->GetActorLocation(), false); }
	}
	UE_LOG(LogDawnRun, Log, TEXT("Phase -> %d"), int32(NewPhase));
}

void ADawnRunGameMode::PushAlert(const FString& Text)
{
	ADawnRunGameState* GS = RunState();
	GS->Alert = Text;
	GS->AlertTime = GS->GetServerWorldTimeSeconds();
}

void ADawnRunGameMode::EndRun(bool bWon, const FString& Why)
{
	ADawnRunGameState* GS = RunState();
	GS->Phase = bWon ? ERunPhase::Won : ERunPhase::Lost;
	GS->ResultText = Why;
	UE_LOG(LogDawnRun, Warning, TEXT("Run %s: %s (kills %d)"), bWon ? TEXT("WON") : TEXT("LOST"), *Why, GS->Kills);
	GetWorldTimerManager().SetTimer(RestartTimer, this, &ADawnRunGameMode::RestartRun, RestartDelaySeconds, false);
}

void ADawnRunGameMode::RestartRun()
{
	GetWorld()->ServerTravel(TEXT("?Restart"), false);
}

void ADawnRunGameMode::OnPlayerDownedChanged(ADawnRunCharacter* Character)
{
	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	int32 Downed = 0;
	for (ADawnRunCharacter* P : Players) { Downed += P->IsDowned() ? 1 : 0; }

	if (Character && Character->IsDowned() && Downed < Players.Num())
	{
		PushAlert(TEXT("TEAMMATE DOWN. HOLD F NEXT TO THEM TO REVIVE."));
	}
	if (Players.Num() > 0 && Downed == Players.Num())
	{
		EndRun(false, TEXT("The whole squad went down."));
	}
}

void ADawnRunGameMode::OnZombieKilled(ADawnRunZombie*, AController*, bool)
{
	RunState()->Kills++;
}

void ADawnRunGameMode::OnKeycardTaken(ADawnRunCharacter*)
{
	if (RunState()->Phase == ERunPhase::FindKeycard) { SetPhase(ERunPhase::HoldLab); }
}

void ADawnRunGameMode::OnScream(ADawnRunZombie* Screamer)
{
	PushAlert(TEXT("A SCREAMER CALLED THE HORDE"));
	for (int32 i = 0; i < 5; ++i) { SpawnZombie(Screamer->GetActorLocation(), false); }
}

// ---------- Director ----------

float ADawnRunGameMode::CurrentSpawnInterval() const
{
	const ADawnRunGameState* GS = RunState();
	// Quiet start, then slowly tighten while searching; the lab hold is the peak.
	float Interval = FMath::GetMappedRangeValueClamped(FVector2D(0.f, 240.f), FVector2D(4.5f, 2.5f), RunTime);
	if (GS->Phase == ERunPhase::HoldLab) { Interval = 1.1f; }
	if (GS->Phase == ERunPhase::Extract) { Interval = 1.6f; }

	// Rules director: squeeze a squad that is cruising, ease off one that is bleeding.
	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	float HealthPct = 0.f;
	int32 Downed = 0;
	for (ADawnRunCharacter* P : Players)
	{
		HealthPct += P->GetHealth() / P->GetMaxHealth();
		Downed += P->IsDowned() ? 1 : 0;
	}
	HealthPct /= FMath::Max(1, Players.Num());
	if (Downed > 0) { Interval *= 1.6f; }
	else if (HealthPct > 0.75f) { Interval *= 0.7f; }

	// Bigger squads, bigger hordes.
	return Interval / (1.f + 0.3f * (Players.Num() - 1));
}

EZombieType ADawnRunGameMode::RollZombieType() const
{
	const float R = FMath::FRand();
	if (RunTime > 45.f && R < 0.12f) { return EZombieType::Screamer; }
	if (RunTime > 30.f && R < 0.40f) { return EZombieType::Runner; }
	return EZombieType::Walker;
}

void ADawnRunGameMode::TickDirector(float DeltaSeconds)
{
	int32 Alive = 0;
	for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It) { Alive += It->IsDead() ? 0 : 1; }
	RunState()->ZombiesAlive = Alive;

	// Dev telemetry every 10 s: are zombies moving and closing in?
	static float LogTimer = 0.f;
	LogTimer += DeltaSeconds;
	if (LogTimer >= 10.f)
	{
		LogTimer = 0.f;
		TArray<ADawnRunCharacter*> Ps;
		GetPlayers(Ps);
		int32 Moving = 0;
		float Nearest = 1e9f;
		for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
		{
			if (It->IsDead()) { continue; }
			Moving += It->GetVelocity().Size2D() > 20.f ? 1 : 0;
			for (ADawnRunCharacter* P : Ps) { Nearest = FMath::Min(Nearest, float(FVector::Dist(P->GetActorLocation(), It->GetActorLocation()))); }
		}
		extern int32 GDawnRunFailedMoves;
		UE_LOG(LogDawnRun, Log, TEXT("Director: alive %d moving %d nearest %.0fcm failedMoves %d"), Alive, Moving, Nearest, GDawnRunFailedMoves);
	}
	if (Alive >= MaxZombiesAlive || RunTime < 8.f) { return; }

	SpawnAccumulator += DeltaSeconds;
	const float Interval = CurrentSpawnInterval();
	if (SpawnAccumulator < Interval) { return; }
	SpawnAccumulator = 0.f;

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	if (Players.Num() > 0)
	{
		SpawnZombie(Players[FMath::RandRange(0, Players.Num() - 1)]->GetActorLocation(), true);
	}
}

bool ADawnRunGameMode::SpawnZombie(const FVector& Near, bool bAnySpot)
{
	TArray<ADawnRunMarker*> Spots = Markers(EMarkerKind::ZombieSpawn);
	if (Spots.Num() == 0) { return false; }

	// Every spawn source (director, screamer, extract surge) respects the cap.
	int32 Alive = 0;
	for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It) { Alive += It->IsDead() ? 0 : 1; }
	if (Alive >= MaxZombiesAlive) { return false; }

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);

	// A good spot is out of reach of every player but not across the map from the one we target.
	TArray<ADawnRunMarker*> Good;
	for (ADawnRunMarker* S : Spots)
	{
		bool bTooClose = false;
		for (ADawnRunCharacter* P : Players)
		{
			if (FVector::Dist(P->GetActorLocation(), S->GetActorLocation()) < MinSpawnDistance) { bTooClose = true; break; }
		}
		const float DistToTarget = FVector::Dist(Near, S->GetActorLocation());
		if (!bTooClose && (bAnySpot || DistToTarget <= MaxSpawnDistance)) { Good.Add(S); }
	}
	if (Good.Num() == 0) { Good = Spots; }

	ADawnRunMarker* Spot = Good[FMath::RandRange(0, Good.Num() - 1)];
	const FVector Jitter(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), 0.f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	ADawnRunZombie* Z = GetWorld()->SpawnActor<ADawnRunZombie>(Spot->GetActorLocation() + Jitter + FVector(0, 0, 100), FRotator::ZeroRotator, Params);
	if (!Z) { return false; }
	Z->InitType(RollZombieType());
	return true;
}

void ADawnRunGameMode::RefillPickups()
{
	TArray<ADawnRunPickup*> Existing;
	for (TActorIterator<ADawnRunPickup> It(GetWorld()); It; ++It) { Existing.Add(*It); }

	for (ADawnRunMarker* Spot : Markers(EMarkerKind::PickupSpot))
	{
		bool bTaken = false;
		for (ADawnRunPickup* P : Existing)
		{
			if (FVector::Dist(P->GetActorLocation(), Spot->GetActorLocation()) < 150.f) { bTaken = true; break; }
		}
		if (bTaken || FMath::FRand() > 0.6f) { continue; }

		if (ADawnRunPickup* P = GetWorld()->SpawnActor<ADawnRunPickup>(Spot->GetActorLocation() + FVector(0, 0, 60), FRotator::ZeroRotator))
		{
			P->InitType(FMath::FRand() < 0.6f ? EPickupType::Ammo : EPickupType::Medkit);
		}
	}
}
