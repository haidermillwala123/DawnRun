#include "DawnRunGameMode.h"

#include "DawnRunAI.h"
#include "DawnRunBoss.h"
#include "DawnRunCharacter.h"
#include "DawnRunGameState.h"
#include "DawnRunHUD.h"
#include "DawnRunMarker.h"
#include "DawnRunMissionActors.h"
#include "DawnRunPickup.h"
#include "DawnRunZombie.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "NavigationSystem.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogDawnRun, Log, All);

// Dev only: walks the squad through every mission so the win path can be tested without input.
static TAutoConsoleVariable<int32> CVarDevAutoRun(TEXT("dawnrun.DevAutoRun"), 0, TEXT("1 = teleport players through each mission, 2 = auto-shoot, 3 = no autoplay, only DevWeapon/DevView (testing)."));
// Dev runs only (any DevAutoRun mode): repeatable screenshots without input.
static TAutoConsoleVariable<int32> CVarDevWeapon(TEXT("dawnrun.DevWeapon"), -1, TEXT("EWeapon index handed to player 1 at run start (-1 = off)"));
static TAutoConsoleVariable<FString> CVarDevView(TEXT("dawnrun.DevView"), TEXT(""), TEXT("\"x y z pitch yaw\": player 1 is moved there at run start"));

namespace
{
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarDevHoldBriefings(TEXT("dawnrun.DevHoldBriefings"), 0,
		TEXT("QA: exercise the natural checkpoint pause while the scripted player advances the run."));
#endif
	bool DevMode() { return CVarDevAutoRun.GetValueOnGameThread() == 1; }

	EHero ParseHero(const FString& S)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			if (S.Equals(GetHeroInfo(EHero(i)).Name, ESearchCase::IgnoreCase)) { return EHero(i); }
		}
		return EHero(255);
	}

	// A random walkable point within 3 m of a pickup spot (same room: reachable from the spot), so loot does
	// not land on the exact same point every run. Falls back to the spot when there is no navmesh yet.
	FVector Scatter(UWorld* World, const FVector& Spot)
	{
		FNavLocation Out;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		return Nav && Nav->GetRandomReachablePointInRadius(Spot, 300.f, Out) ? Out.Location : Spot;
	}
}

ADawnRunGameMode::ADawnRunGameMode()
{
	DefaultPawnClass = ADawnRunCharacter::StaticClass();
	HUDClass = ADawnRunHUD::StaticClass();
	GameStateClass = ADawnRunGameState::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	// shortcut: no TransitionMap yet, so hard travel on restart; turn seamless on when one exists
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

ADawnRunMarker* ADawnRunGameMode::RollMarker(EMarkerKind Type) const
{
	TArray<ADawnRunMarker*> All = Markers(Type);
	return All.Num() > 0 ? All[FMath::RandRange(0, All.Num() - 1)] : nullptr;
}

ADawnRunMarker* ADawnRunGameMode::NearestMarker(EMarkerKind Type, const FVector& To) const
{
	ADawnRunMarker* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (ADawnRunMarker* M : Markers(Type))
	{
		const float D = FVector::DistSquared(M->GetActorLocation(), To);
		if (D < BestD) { BestD = D; Best = M; }
	}
	return Best;
}

void ADawnRunGameMode::GetPlayers(TArray<ADawnRunCharacter*>& Out) const
{
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetController()) { Out.Add(*It); }
	}
}

FVector ADawnRunGameMode::SquadCentre() const
{
	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	FVector Sum = FVector::ZeroVector;
	for (ADawnRunCharacter* P : Players) { Sum += P->GetActorLocation(); }
	return Players.Num() > 0 ? Sum / Players.Num() : FVector::ZeroVector;
}

// ---------- Joining: difficulty, hero and the join lock ride the travel URL ----------

void ADawnRunGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// A fresh run always starts at normal speed, whatever the last one ended on.
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	const FString D = UGameplayStatics::ParseOption(Options, TEXT("difficulty"));
	if (D.Equals(TEXT("Easy"), ESearchCase::IgnoreCase)) { Difficulty = EDifficulty::Easy; }
	else if (D.Equals(TEXT("Hard"), ESearchCase::IgnoreCase)) { Difficulty = EDifficulty::Hard; }
	else { Difficulty = EDifficulty::Normal; }
}

void ADawnRunGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty()) { return; }
	// No joining a run in progress, and four is a full squad.
	if (bRunStarted) { ErrorMessage = TEXT("That run has already started."); }
	else if (GameState && GameState->PlayerArray.Num() >= 4) { ErrorMessage = TEXT("The squad is full."); }
}

FString ADawnRunGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Result = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	const EHero Wanted = ParseHero(UGameplayStatics::ParseOption(Options, TEXT("hero")));
	if (uint8(Wanted) < 4) { WantedHeroes.Add(NewPlayerController, Wanted); }
	return Result;
}

APawn* ADawnRunGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	APawn* Pawn = Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
	ADawnRunCharacter* C = Cast<ADawnRunCharacter>(Pawn);
	if (!C) { return Pawn; }

	// The hero from the menu, or the next free one if a teammate already took it.
	TSet<EHero> Taken;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != C && It->GetController()) { Taken.Add(It->GetHero()); }
	}
	const EHero* Wanted = WantedHeroes.Find(NewPlayer);
	int32 Start = Wanted ? int32(*Wanted) : 0;
	if (!Wanted && GameState && NewPlayer->PlayerState) { Start = FMath::Max(0, GameState->PlayerArray.IndexOfByKey(NewPlayer->PlayerState)); }
	EHero Pick = EHero(Start % 4);
	for (int32 i = 0; i < 4; ++i)
	{
		const EHero H = EHero((Start + i) % 4);
		if (!Taken.Contains(H)) { Pick = H; break; }
	}
	C->SetHero(Pick);
	return Pawn;
}

// ---------- Run setup ----------

AActor* ADawnRunGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	TArray<APlayerStart*> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It) { Starts.Add(*It); }
	if (InsertionTag.IsNone() && Starts.Num() > 0)
	{
		InsertionTag = Starts[FMath::RandRange(0, Starts.Num() - 1)]->PlayerStartTag;
		UE_LOG(LogDawnRun, Log, TEXT("Insertion point: %s"), *InsertionTag.ToString());
	}
	// First start in the run's group that no pawn is standing on; any start of the group if all are taken.
	APlayerStart* Fallback = nullptr;
	for (APlayerStart* S : Starts)
	{
		if (S->PlayerStartTag != InsertionTag) { continue; }
		Fallback = Fallback ? Fallback : S;
		bool bTaken = false;
		for (TActorIterator<APawn> P(GetWorld()); P; ++P)
		{
			if (FVector::Dist2D(P->GetActorLocation(), S->GetActorLocation()) < 80.f) { bTaken = true; break; }
		}
		if (!bTaken) { return S; }
	}
	return Fallback ? Fallback : Super::ChoosePlayerStart_Implementation(Player);
}

void ADawnRunGameMode::StartPlay()
{
	Super::StartPlay();

	// The navmesh is generated at runtime; make sure it is complete before the first zombie paths.
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		Nav->Build();
	}

	const FDifficultyInfo& DI = GetDifficultyInfo(Difficulty);
	ADawnRunGameState* GS = RunState();
	GS->Difficulty = Difficulty;
	GS->SecondsToSunrise = DI.ClockSeconds;
	MaxZombiesAlive = FMath::RoundToInt(30 * DI.CapScale);

	// Roll this run: two versions per mission, the keycard room, the lab, the blocked roof route.
	for (uint8& V : Versions) { V = FMath::RandBool() ? 1 : 0; }
	// Test hook: -DawnRunVersions=01010 forces each mission's version.
	FString Forced;
	if (FParse::Value(FCommandLine::Get(), TEXT("DawnRunVersions="), Forced))
	{
		for (int32 i = 0; i < 5 && i < Forced.Len(); ++i) { Versions[i] = Forced[i] == TEXT('1') ? 1 : 0; }
	}
	Wreck = RollMarker(EMarkerKind::CrashSite);
	Doors = RollMarker(EMarkerKind::HospitalDoors);
	KeySpot = RollMarker(EMarkerKind::KeycardSpot);
	Lab = RollMarker(EMarkerKind::HoldZone);
	Roof = RollMarker(EMarkerKind::RoofGoal);
	Helipad = RollMarker(EMarkerKind::Helipad);
	BossSpot = RollMarker(EMarkerKind::BossSpawn);
	if (Lab.IsValid()) { PowerSwitch = NearestMarker(EMarkerKind::PowerSwitch, Lab->GetActorLocation()); }

	bStairsBlocked = FMath::RandBool();
	GS->bRoofRouteUsesLift = bStairsBlocked;
	if (ADawnRunMarker* Block = RollMarker(bStairsBlocked ? EMarkerKind::BlockStairs : EMarkerKind::BlockElevator))
	{
		GetWorld()->SpawnActor<ADawnRunBlocker>(Block->GetActorLocation(), Block->GetActorRotation());
	}

	if (!Wreck.IsValid() || !Doors.IsValid() || !KeySpot.IsValid() || !Lab.IsValid() || !Roof.IsValid() || !Helipad.IsValid() || !BossSpot.IsValid())
	{
		UE_LOG(LogDawnRun, Error, TEXT("Map is missing mission markers (wreck %d doors %d key %d lab %d roof %d pad %d boss %d)"),
			Wreck.IsValid(), Doors.IsValid(), KeySpot.IsValid(), Lab.IsValid(), Roof.IsValid(), Helipad.IsValid(), BossSpot.IsValid());
	}
	UE_LOG(LogDawnRun, Log, TEXT("Run start: difficulty %s clock %.0fs cap %d revives %d versions %d%d%d%d%d route %s"),
		DI.Name, DI.ClockSeconds, MaxZombiesAlive, DI.RevivesBeforeDeath, Versions[0], Versions[1], Versions[2], Versions[3], Versions[4],
		bStairsBlocked ? TEXT("elevator") : TEXT("stairs"));

	AI = NewObject<UDawnRunAI>(this);
	AI->Init(this);

	SetPhase(ERunPhase::CrashSite);
	RefillPickups();
	SpawnFoundWeapons(3);
}

// ---------- Missions ----------

void ADawnRunGameMode::SetPhase(ERunPhase NewPhase)
{
	ADawnRunGameState* GS = RunState();
	GS->Phase = NewPhase;
	GS->HoldProgress = 0.f;
	PhaseTime = 0.f;
	const int32 Mission = GS->MissionNumber();
	GS->MissionVersion = Versions[FMath::Clamp(Mission - 1, 0, 4)];
	const bool bB = GS->MissionVersion == 1;

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);

	switch (NewPhase)
	{
	case ERunPhase::CrashSite:
		PushAlert(bB ? TEXT("M1  FIGHT TO THE HOSPITAL DOORS") : TEXT("M1  HOLD THE CRASH SITE FOR 60 SECONDS"));
		break;

	case ERunPhase::Keycard:
		if (KeySpot.IsValid())
		{
			if (bB)
			{
				// Dorsey turned: a Brute that carries the keycard.
				Dorsey = SpawnZombieAt(ADawnRunZombie::StaticClass(), KeySpot->GetActorLocation(), FRotator::ZeroRotator, EZombieType::Brute, true);
				if (Dorsey.IsValid()) { Dorsey->bDropsKeycard = true; }
				else { ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Keycard, KeySpot->GetActorLocation() + FVector(0, 0, 60)); }
			}
			else
			{
				ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Keycard, KeySpot->GetActorLocation() + FVector(0, 0, 60));
			}
			UE_LOG(LogDawnRun, Log, TEXT("M2 version %d at %s"), GS->MissionVersion, *KeySpot->GetName());
		}
		PushAlert(bB ? TEXT("M2  DORSEY TURNED. HE HAS THE KEYCARD.") : TEXT("M2  FIND DORSEY'S KEYCARD"));
		PlayCutscene(bB ? TEXT("CSSKeyDorsey") : TEXT("CSSKeySearch"), 8.f);
		break;

	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2:
		if (ADawnRunMarker* Drop = NearestMarker(EMarkerKind::SafeDrop, SquadCentre()))
		{
			ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Ammo, Drop->GetActorLocation() + FVector(0, -60, 60));
			ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Medkit, Drop->GetActorLocation() + FVector(0, 60, 60));
			ADawnRunWeaponPickup::SpawnWeapon(GetWorld(), ADawnRunWeaponPickup::RandomFoundWeapon(), Drop->GetActorLocation() + FVector(90, 0, 60));
		}
		PushAlert(TEXT("SAFE ROOM. NO SPAWNS FOR 25 SECONDS. GRAB THE GUN AND SUPPLIES."));
		break;

	case ERunPhase::Lab:
		PowerProgress = 0.f;
		GS->bPowerOn = false;
		PushAlert(bB ? TEXT("M3  THE LAB HAS NO POWER. FIND THE SWITCH.") : TEXT("M3  DEFEND LAB B3 FOR 90 SECONDS"));
		PlayCutscene(bB ? TEXT("CSSLabPower") : TEXT("CSSLabSeal"), 8.f);
		break;

	case ERunPhase::Roof:
	{
		// Hand the cooler to whoever is closest to the lab.
		ADawnRunCharacter* Carrier = nullptr;
		float Best = TNumericLimits<float>::Max();
		for (ADawnRunCharacter* P : Players)
		{
			const float D = FVector::Dist(P->GetActorLocation(), Lab.IsValid() ? Lab->GetActorLocation() : FVector::ZeroVector) + (P->IsOut() ? 1e9f : 0.f);
			if (D < Best) { Best = D; Carrier = P; }
		}
		if (Carrier) { Carrier->SetHasCure(true); }
		PushAlert(bStairsBlocked ? TEXT("M4  STAIRWELL COLLAPSED. TAKE THE SERVICE LIFT.") : TEXT("M4  THE LIFT IS DEAD. TAKE THE STAIRS."));
		PlayCutscene(bStairsBlocked ? TEXT("CSSRoofLift") : TEXT("CSSRoofStairs"), 8.f);
		// The horde hears the lab doors open.
		for (int32 i = 0; i < 6 && Players.Num() > 0; ++i) { SpawnZombie(Players[0]->GetActorLocation(), EZombieType::Walker); }
		break;
	}

	case ERunPhase::Boss:
		if (BossSpot.IsValid())
		{
			Boss = Cast<ADawnRunBoss>(SpawnZombieAt(ADawnRunBoss::StaticClass(), BossSpot->GetActorLocation(), FRotator(0.f, 180.f, 0.f), EZombieType::Boss, true));
			if (Boss.IsValid())
			{
				// 30x a Walker, scaled by difficulty (GAME_DESIGN section 7).
				Boss->SetMaxHealth(30.f * 75.f * GetDifficultyInfo(Difficulty).BossHealth);
				GS->BossHealthPct = 1.f;
				GS->BossPhase = 1;
			}
		}
		if (Helipad.IsValid())
		{
			Heli = GetWorld()->SpawnActor<ADawnRunHeli>(Helipad->GetActorLocation() + FVector(2500, 0, 2200), FRotator::ZeroRotator);
			if (Heli.IsValid()) { Heli->Setup(Helipad->GetActorLocation()); }
		}
		// Let the squad see why the pilot is circling before combat resumes.
		PlayCutscene(TEXT("CSSBoss"), 7.f);
		PushAlert(TEXT("M5  SUBJECT SEVEN. BREAK THE ARMOR, HIT THE BACK."));
		break;

	case ERunPhase::Escape:
		if (Heli.IsValid()) { Heli->Land(); }
		for (TWeakObjectPtr<AActor>& V : Vents) { if (V.IsValid()) { V->Destroy(); } }
		Vents.Reset();
		GS->BossHealthPct = 0.f;
		PushAlert(TEXT("SUBJECT SEVEN IS DOWN. BRING THE SQUAD AND CURE TO THE HELIPAD."));
		PlayCutscene(TEXT("CSSEscape"), 7.f);
		break;

	default:
		break;
	}

	RefreshObjective();
	if (AI && NewPhase != ERunPhase::Won && NewPhase != ERunPhase::Lost) { AI->OnPhase(NewPhase); }
	UE_LOG(LogDawnRun, Log, TEXT("Phase -> %d (version %d)"), int32(NewPhase), GS->MissionVersion);
}

void ADawnRunGameMode::RefreshObjective()
{
	ADawnRunGameState* GS = RunState();
	GS->ObjectiveRadius = 0.f;
	if (GS->bCureDropped) { GS->ObjectiveLocation = GS->CureLocation; return; }
	const bool bB = GS->MissionVersion == 1;
	const ADawnRunMarker* Where = nullptr;
	bool bZone = false;   // players must stand inside Where->Radius
	switch (GS->Phase)
	{
	case ERunPhase::CrashSite: Where = bB ? Doors.Get() : Wreck.Get(); bZone = true; break;
	case ERunPhase::Keycard:   Where = KeySpot.Get(); break;
	case ERunPhase::Lab:
		if (bB && !GS->bPowerOn) { Where = PowerSwitch.Get(); GS->ObjectiveRadius = PowerSwitchRange; }
		else { Where = Lab.Get(); bZone = true; }
		break;
	case ERunPhase::Roof:      Where = Roof.Get(); bZone = true; break;
	case ERunPhase::Boss:      Where = BossSpot.Get(); break;
	case ERunPhase::Escape:    Where = Helipad.Get(); bZone = true; break;
	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2: Where = NearestMarker(EMarkerKind::SafeDrop, SquadCentre()); break;
	default: break;
	}
	if (Where)
	{
		GS->ObjectiveLocation = Where->GetActorLocation();
		if (bZone) { GS->ObjectiveRadius = Where->Radius; }
	}
}

int32 ADawnRunGameMode::CountInZone(const ADawnRunMarker* Zone, const TArray<ADawnRunCharacter*>& Players) const
{
	if (!Zone) { return 0; }
	int32 Inside = 0;
	for (ADawnRunCharacter* P : Players)
	{
		const FVector D = P->GetActorLocation() - Zone->GetActorLocation();
		if (!P->IsOut() && D.Size2D() <= Zone->Radius && FMath::Abs(D.Z) < 400.f) { ++Inside; }
	}
	return Inside;
}

void ADawnRunGameMode::TickMission(float DeltaSeconds, const TArray<ADawnRunCharacter*>& Players)
{
	ADawnRunGameState* GS = RunState();
	const bool bB = GS->MissionVersion == 1;
	int32 Standing = 0;
	for (ADawnRunCharacter* P : Players) { Standing += P->IsOut() ? 0 : 1; }

	// For the HUD: how many of the standing squad are inside the current objective zone.
	GS->StandingPlayers = Standing;
	{
		const ADawnRunMarker* Zone = nullptr;
		switch (GS->Phase)
		{
		case ERunPhase::CrashSite: Zone = bB ? Doors.Get() : Wreck.Get(); break;
		case ERunPhase::Lab:       Zone = (bB && !GS->bPowerOn) ? nullptr : Lab.Get(); break;
		case ERunPhase::Roof:      Zone = Roof.Get(); break;
		case ERunPhase::Escape:    Zone = Helipad.Get(); break;
		default: break;
		}
		GS->InZoneCount = Zone ? CountInZone(Zone, Players) : 0;
	}

	// A hold-out fills faster with more hands, but one player can do it.
	auto Hold = [&](const ADawnRunMarker* Zone, float Seconds) -> bool
	{
		const int32 Inside = CountInZone(Zone, Players);
		if (Inside > 0) { GS->HoldProgress = FMath::Min(1.f, GS->HoldProgress + DeltaSeconds * (1.f + 0.25f * (Inside - 1)) / Seconds); }
		return GS->HoldProgress >= 1.f;
	};

	switch (GS->Phase)
	{
	case ERunPhase::CrashSite:
		if (bB ? (Standing > 0 && CountInZone(Doors.Get(), Players) >= Standing) : Hold(Wreck.Get(), 60.f))
		{
			if (const ADawnRunMarker* Done = bB ? Doors.Get() : Wreck.Get()) { DropMissionReward(Done->GetActorLocation()); }
			ValeSay(TEXT("This is Dr. Vale. I hear you. The lab keycard was on Dorsey, my security chief."));
			SetPhase(ERunPhase::Keycard);
		}
		break;

	case ERunPhase::Keycard:
		if (Dorsey.IsValid() && !Dorsey->IsDead()) { GS->ObjectiveLocation = Dorsey->GetActorLocation(); }
		else
		{
			// Follow the keycard itself (it can be dropped anywhere Dorsey died).
			for (TActorIterator<ADawnRunPickup> It(GetWorld()); It; ++It)
			{
				if (It->GetPickupType() == EPickupType::Keycard) { GS->ObjectiveLocation = It->GetActorLocation(); break; }
			}
		}
		break;

	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2:
		GS->HoldProgress = FMath::Min(1.f, PhaseTime / SafeRoomSeconds);
		if (PhaseTime >= SafeRoomSeconds) { SetPhase(GS->Phase == ERunPhase::SafeRoom1 ? ERunPhase::Lab : ERunPhase::Boss); }
		break;

	case ERunPhase::Lab:
		if (bB && !GS->bPowerOn)
		{
			// Hold F at the switch for 3 seconds.
			bool bWorking = false;
			for (ADawnRunCharacter* P : Players)
			{
				bWorking |= PowerSwitch.IsValid() && !P->IsOut() && (P->IsInteracting() || DevMode())
					&& FVector::Dist(P->GetActorLocation(), PowerSwitch->GetActorLocation()) < PowerSwitchRange;
			}
			PowerProgress = bWorking ? PowerProgress + DeltaSeconds / 3.f : FMath::Max(0.f, PowerProgress - DeltaSeconds);
			GS->HoldProgress = FMath::Min(1.f, PowerProgress);
			if (PowerProgress >= 1.f)
			{
				GS->bPowerOn = true;
				GS->HoldProgress = 0.f;
				PushAlert(TEXT("POWER RESTORED. DEFEND LAB B3 FOR 60 SECONDS."));
				RefreshObjective();
			}
		}
		else if (Hold(Lab.Get(), bB ? 60.f : 90.f))
		{
			if (Lab.IsValid()) { DropMissionReward(Lab->GetActorLocation()); }
			SetPhase(ERunPhase::Roof);
		}
		break;

	case ERunPhase::Roof:
		if (ADawnRunCharacter* C = CureCarrier())
		{
			if (Roof.IsValid() && CountInZone(Roof.Get(), { C }) > 0)
			{
				DropMissionReward(Roof->GetActorLocation());
				SetPhase(ERunPhase::SafeRoom2);
			}
		}
		break;

	case ERunPhase::Boss:
		// The marker rides on Subject Seven.
		if (Boss.IsValid() && !Boss->IsDead()) { GS->ObjectiveLocation = Boss->GetActorLocation(); }
		break;

	case ERunPhase::Escape:
	{
		bool bAllIn = CureCarrier() != nullptr && Heli.IsValid() && Heli->HasLanded();
		for (ADawnRunCharacter* P : Players)
		{
			if (P->IsDead()) { continue; }
			if (P->IsDowned() || CountInZone(Helipad.Get(), { P }) == 0) { bAllIn = false; break; }
		}
		if (bAllIn)
		{
			const int32 Left = int32(GS->SecondsToSunrise);
			GS->Score = Left;
			EndRun(true, FString::Printf(TEXT("Wheels up with %d:%02d of dark to spare."), Left / 60, Left % 60));
		}
		break;
	}

	default:
		break;
	}
}

// ---------- Tick ----------

void ADawnRunGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ADawnRunGameState* GS = RunState();
	if (!GS || GS->IsRunOver()) { return; }

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	if (Players.Num() == 0) { return; }

	if (!bIntroPlayed)
	{
		bIntroPlayed = true;
		PlayCutscene(GS->MissionVersion == 1 ? TEXT("CSSIntroDoors") : TEXT("CSSIntroHold"), 9.f);
	}

	// Cutscenes pause the clock and freeze the horde; any player can skip them.
	if (IsCutscenePlaying())
	{
		bool bAutoSkip = DevMode();
#if !UE_BUILD_SHIPPING
		bAutoSkip &= CVarDevHoldBriefings.GetValueOnGameThread() == 0;
#endif
		const bool bSkip = !SkipVoters.IsEmpty() || bAutoSkip;
		if (bSkip || GS->GetServerWorldTimeSeconds() >= GS->CutsceneEnd)
		{
			UE_LOG(LogDawnRun, Log, TEXT("Cinematic %s %s; dawn clock %.2f"), *GS->CutsceneId.ToString(),
				bSkip ? TEXT("skipped") : TEXT("completed"), GS->SecondsToSunrise);
			GS->CutsceneId = NAME_None;
			SkipVoters.Reset();
			GS->SkipVotes = 0;
			GS->ForceNetUpdate();
		}
		else
		{
			for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It) { It->Stun(0.5f); }
			return;
		}
	}

	RunTime += DeltaSeconds;
	PhaseTime += DeltaSeconds;
	// After 45 s of play (cutscenes not counted) the squad is locked in.
	bRunStarted |= RunTime > 45.f;
	GS->SecondsToSunrise = FMath::Max(0.f, GS->SecondsToSunrise - DeltaSeconds);
	if (GS->SecondsToSunrise <= 0.f) { EndRun(false, TEXT("The sun came up. Nobody walks out of here now.")); return; }
	if (GS->bCureDropped && GS->GetServerWorldTimeSeconds() >= GS->CureDropDeadline)
	{
		EndRun(false, TEXT("The cure cooler cracked open on the floor. Clean slate."));
		return;
	}

	TickMission(DeltaSeconds, Players);
	if (GS->IsRunOver() || IsCutscenePlaying()) { return; }
	TickDirector(DeltaSeconds);

	// Dev runs: hand player 1 a chosen gun and/or move them to a fixed view, once.
	if (CVarDevAutoRun.GetValueOnGameThread() != 0 && !bDevSetupDone && RunTime > 1.f && Players.Num() > 0)
	{
		bDevSetupDone = true;
		const int32 W = CVarDevWeapon.GetValueOnGameThread();
		if (W >= 0 && W < int32(EWeapon::None)) { Players[0]->GiveWeapon(EWeapon(W), -1, -1); }
		TArray<FString> V;
		CVarDevView.GetValueOnGameThread().ParseIntoArrayWS(V);
		if (V.Num() == 5)
		{
			Players[0]->SetActorLocation(FVector(FCString::Atof(*V[0]), FCString::Atof(*V[1]), FCString::Atof(*V[2])), false, nullptr, ETeleportType::TeleportPhysics);
			if (AController* C = Players[0]->GetController()) { C->SetControlRotation(FRotator(FCString::Atof(*V[3]), FCString::Atof(*V[4]), 0.f)); }
		}
	}

	// Dev runs exercise the Grabber once, early, so they cover pin and release.
	if (CVarDevAutoRun.GetValueOnGameThread() != 0 && !bDevGrabberSpawned && RunTime > 20.f)
	{
		bDevGrabberSpawned = true;
		SpawnZombie(Players[0]->GetActorLocation(), EZombieType::Grabber);
	}
	if (CVarDevAutoRun.GetValueOnGameThread() != 0 && !bDevUltFired && RunTime > 30.f && !Players[0]->IsOut() && !Players[0]->IsPinned())
	{
		bDevUltFired = true;
		Players[0]->DevFireUlt();
	}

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
				// Ignore a Grabber until it holds someone: solo then shows the 8 s release, co-op the teammate rescue.
				const bool bSkip = It->GetZombieType() == EZombieType::Grabber && !It->IsPinning();
				if (!It->IsDead() && !bSkip && D < Best) { Best = D; Nearest = *It; }
			}
			if (Nearest) { P->DevShootAt(Nearest->GetActorLocation() + FVector(0, 0, 40.f)); }
		}
	}
	else if (DevMode())
	{
		TickDev(DeltaSeconds, Players);
	}

	PickupAccumulator += DeltaSeconds;
	if (PickupAccumulator >= 45.f) { PickupAccumulator = 0.f; RefillPickups(); }
}

void ADawnRunGameMode::TickDev(float DeltaSeconds, const TArray<ADawnRunCharacter*>& Players)
{
	ADawnRunGameState* GS = RunState();
	const bool bB = GS->MissionVersion == 1;
	FVector Goal = FVector::ZeroVector;
	const auto At = [](const TWeakObjectPtr<ADawnRunMarker>& M) { return M.IsValid() ? M->GetActorLocation() : FVector::ZeroVector; };

	switch (GS->Phase)
	{
	case ERunPhase::CrashSite:
		Goal = At(bB ? Doors : Wreck);
		if (!bB) { GS->HoldProgress = FMath::Min(1.f, GS->HoldProgress + DeltaSeconds * 6.f / 60.f); }
		break;
	case ERunPhase::Keycard:
		if (Dorsey.IsValid() && !Dorsey->IsDead())
		{
			// Shoot Dorsey in the back through the real damage path, plus a dev push so the test stays short.
			Goal = Dorsey->GetActorLocation() - Dorsey->GetActorForwardVector() * 500.f;
			Players[0]->DevShootAt(Dorsey->GetActorLocation() + FVector(0, 0, 40.f));
			FDamageEvent E;
			Dorsey->TakeDamage(400.f * DeltaSeconds, E, Players[0]->GetController(), Players[0]);
		}
		else
		{
			for (TActorIterator<ADawnRunPickup> It(GetWorld()); It; ++It)
			{
				if (It->GetPickupType() == EPickupType::Keycard) { Goal = It->GetActorLocation(); }
			}
		}
		break;
	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2:
		PhaseTime += DeltaSeconds * 3.f;
		// Exercise Ask Vale once per safe room (cooldown permitting).
		if (Players.Num() > 0) { OnAskVale(Players[0], TEXT("Any supplies near us?")); }
		break;
	case ERunPhase::Lab:
		Goal = (bB && !GS->bPowerOn) ? At(PowerSwitch) : At(Lab);
		if (GS->bPowerOn || !bB) { GS->HoldProgress = FMath::Min(1.f, GS->HoldProgress + DeltaSeconds * 9.f / 90.f); }
		break;
	case ERunPhase::Roof:
		// Exercise the cure drop once: down the carrier, then everyone runs to the cooler.
		if (!bDevDropped && Players.Num() > 1)
		{
			if (ADawnRunCharacter* C = CureCarrier())
			{
				bDevDropped = true;
				UE_LOG(LogDawnRun, Log, TEXT("Dev: downing carrier %s"), C->GetHeroInfo().Name);
				FDamageEvent E;
				C->TakeDamage(1000.f, E, nullptr, this);
				return;
			}
		}
		Goal = GS->bCureDropped ? FVector(GS->CureLocation) : At(Roof);
		break;
	case ERunPhase::Boss:
		if (Boss.IsValid() && !Boss->IsDead())
		{
			Goal = At(Roof);
			for (ADawnRunCharacter* P : Players) { P->DevShootAt(Boss->GetActorLocation() + FVector(0, 0, 60.f)); }
			FDamageEvent E;
			Boss->TakeDamage(1600.f * DeltaSeconds, E, Players[0]->GetController(), Players[0]);
		}
		break;
	case ERunPhase::Escape:
		Goal = At(Helipad);
		break;
	default:
		break;
	}

	DevExerciseTimer += DeltaSeconds;
	if (DevExerciseTimer > 2.f)
	{
		DevExerciseTimer = 0.f;
		for (ADawnRunCharacter* P : Players) { if (!P->IsOut()) { P->DevExercise(); } }
	}
	for (int32 i = 0; i < Players.Num(); ++i)
	{
		Players[i]->SetHealthForDev();
		if (!Goal.IsZero()) { Players[i]->TeleportTo(Goal + FVector(i * 60.f, 0.f, 100.f), Players[i]->GetActorRotation()); }
	}
}

// ---------- Cutscenes ----------

void ADawnRunGameMode::PlayCutscene(FName Id, float Seconds)
{
	ADawnRunGameState* GS = RunState();
	if (Id.ToString().StartsWith(TEXT("CSS")))
	{
		// Don't take control away during a rescue or while the dropped cure can still expire.
		if (GS->bCureDropped) { return; }
		TArray<ADawnRunCharacter*> Players;
		GetPlayers(Players);
		for (const ADawnRunCharacter* P : Players)
		{
			if (P->IsDowned() || P->IsPinned()) { return; }
		}
	}
	GS->CutsceneId = Id;
	GS->CutsceneEnd = GS->GetServerWorldTimeSeconds() + Seconds;
	GS->SkipVotes = 0;
	SkipVoters.Reset();
	GS->ForceNetUpdate();
	UE_LOG(LogDawnRun, Log, TEXT("Cinematic %s started (%.1fs); dawn clock %.2f"), *Id.ToString(), Seconds, GS->SecondsToSunrise);
}

bool ADawnRunGameMode::IsCutscenePlaying() const
{
	return !RunState()->CutsceneId.IsNone();
}

void ADawnRunGameMode::OnAskVale(ADawnRunCharacter* Player, const FString& Question)
{
	ADawnRunGameState* GS = RunState();
	const float Now = GS->GetServerWorldTimeSeconds();
	if (!Player || !AI || GS->IsRunOver() || Now < GS->AskValeReadyTime) { return; }
	// 45 s team cooldown (GAME_DESIGN section 10).
	GS->AskValeReadyTime = Now + 45.f;
	AI->Ask(Player, Question);
}

void ADawnRunGameMode::OnSkipVote(ADawnRunCharacter* Player)
{
	if (!IsCutscenePlaying() || !Player) { return; }
	SkipVoters.Add(Player);
	RunState()->SkipVotes = SkipVoters.Num();
}

// ---------- Messages ----------

void ADawnRunGameMode::PushAlert(const FString& Text)
{
	ADawnRunGameState* GS = RunState();
	GS->Alert = Text;
	GS->AlertTime = GS->GetServerWorldTimeSeconds();
}

void ADawnRunGameMode::ValeSay(const FString& Text)
{
	ADawnRunGameState* GS = RunState();
	GS->ValeLine = Text;
	GS->ValeLineTime = GS->GetServerWorldTimeSeconds();
	UE_LOG(LogDawnRun, Log, TEXT("Vale: %s"), *Text);
}

void ADawnRunGameMode::EndRun(bool bWon, const FString& Why, bool bDeath)
{
	ADawnRunGameState* GS = RunState();
	GS->Phase = bWon ? ERunPhase::Won : ERunPhase::Lost;
	GS->ResultText = Why;
	UE_LOG(LogDawnRun, Warning, TEXT("Run %s: %s (kills %d, score %d)"), bWon ? TEXT("WON") : TEXT("LOST"), *Why, GS->Kills, GS->Score);
	if (AI) { AI->OnRunEnd(bWon, Why); }
	if (!bDeath) { FinishEndRun(bWon); return; }

	// Death: everything runs at a fifth of normal speed for 2.5 real seconds (world timers run on
	// dilated time, hence the scaled delay), then speed is restored before the end card and restart.
	constexpr float Slow = 0.2f, RealSeconds = 2.5f;
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), Slow);
	GetWorldTimerManager().SetTimer(SlowMoTimer, FTimerDelegate::CreateWeakLambda(this, [this, bWon]() { FinishEndRun(bWon); }), RealSeconds * Slow, false);
}

void ADawnRunGameMode::FinishEndRun(bool bWon)
{
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
	UE_LOG(LogDawnRun, Log, TEXT("End card: time dilation %.2f"), GetWorld()->GetWorldSettings()->TimeDilation);
	PlayCutscene(bWon ? TEXT("E1") : TEXT("E3"), 12.f);
	GetWorldTimerManager().SetTimer(RestartTimer, this, &ADawnRunGameMode::RestartRun, RestartDelaySeconds, false);
}

void ADawnRunGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	// Never leave the world slowed if the map changes mid-slow-motion.
	if (UWorld* World = GetWorld()) { if (World->GetWorldSettings()) { World->GetWorldSettings()->SetTimeDilation(1.f); } }
	Super::EndPlay(Reason);
}

void ADawnRunGameMode::RestartRun()
{
	GetWorld()->ServerTravel(TEXT("?Restart"), false);
}

// ---------- Players ----------

void ADawnRunGameMode::OnPlayerDownedChanged(ADawnRunCharacter* Character)
{
	ADawnRunGameState* GS = RunState();
	if (!GS || GS->IsRunOver()) { return; }

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	int32 Out = 0;
	for (ADawnRunCharacter* P : Players) { Out += P->IsOut() ? 1 : 0; }

	if (Character && Character->IsDowned() && !Character->IsDead())
	{
		++Downs;
		++DownsByHero[int32(Character->GetHero())];
	}
	else if (Character && !Character->IsOut())
	{
		++Revives;
	}

	// A downed carrier drops the cure; the squad has 25 s to grab it.
	if (Character && Character->IsOut() && Character->HasCure())
	{
		Character->SetHasCure(false);
		ADawnRunPickup* Cure = ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Cure, Character->GetActorLocation() + FVector(0, 0, -40.f));
		UE_LOG(LogDawnRun, Log, TEXT("Cure dropped: pickup %s"), *GetNameSafe(Cure));
		GS->bCureDropped = true;
		GS->CureDropDeadline = GS->GetServerWorldTimeSeconds() + CureDropSeconds;
		GS->CureLocation = Character->GetActorLocation();
		RefreshObjective();
		PushAlert(TEXT("THE CURE IS DOWN. 25 SECONDS TO PICK IT UP."));
	}

	if (Character && Character->IsDowned() && Out < Players.Num() && !GS->bCureDropped)
	{
		PushAlert(TEXT("TEAMMATE DOWN. HOLD F NEXT TO THEM TO REVIVE."));
	}
	if (Players.Num() > 0 && Out == Players.Num() && !GS->IsRunOver())
	{
		EndRun(false, TEXT("The whole squad went down."), true);
	}
}

bool ADawnRunGameMode::OnCurePicked(ADawnRunCharacter* Player)
{
	ADawnRunGameState* GS = RunState();
	if (!GS->bCureDropped || !Player) { return false; }
	GS->bCureDropped = false;
	Player->SetHasCure(true);
	RefreshObjective();
	PushAlert(TEXT("CURE RECOVERED."));
	return true;
}

void ADawnRunGameMode::OnCurePassed(ADawnRunCharacter*)
{
	PushAlert(TEXT("CURE PASSED"));
}

void ADawnRunGameMode::OnPlayerDied(ADawnRunCharacter* Player)
{
	PushAlert(TEXT("A TEAMMATE BLED OUT. BACK IN 45 SECONDS."));
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateUObject(this, &ADawnRunGameMode::TryRespawn, TWeakObjectPtr<ADawnRunCharacter>(Player)), 45.f, false);
	OnPlayerDownedChanged(Player);
}

void ADawnRunGameMode::TryRespawn(TWeakObjectPtr<ADawnRunCharacter> Player)
{
	ADawnRunGameState* GS = RunState();
	if (!Player.IsValid() || !Player->IsDead() || GS->IsRunOver()) { return; }
	// Come back next to a standing teammate.
	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	for (ADawnRunCharacter* P : Players)
	{
		if (!P->IsOut())
		{
			Player->Respawn(P->GetActorLocation() - P->GetActorForwardVector() * 150.f + FVector(0, 0, 50.f));
			PushAlert(TEXT("TEAMMATE BACK IN THE FIGHT"));
			return;
		}
	}
}

void ADawnRunGameMode::OnZombieKilled(ADawnRunZombie* Zombie, AController* Killer, bool)
{
	ADawnRunGameState* GS = RunState();
	GS->Kills++;
	if (ADawnRunCharacter* K = Killer ? Cast<ADawnRunCharacter>(Killer->GetPawn()) : nullptr)
	{
		++KillsByHero[int32(K->GetHero())];
		K->AddUltCharge(0.04f);
	}

	// Brutes (not Dorsey, he has the keycard) sometimes leave a gun behind.
	if (Zombie && !Zombie->bDropsKeycard && Zombie->GetZombieType() == EZombieType::Brute && FMath::FRand() < 0.5f)
	{
		ADawnRunWeaponPickup::SpawnWeapon(GetWorld(), ADawnRunWeaponPickup::RandomFoundWeapon(), Zombie->GetActorLocation());
		PushAlert(TEXT("THE BRUTE DROPPED A GUN"));
	}

	if (Zombie && Zombie->bDropsKeycard)
	{
		ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Keycard, Zombie->GetActorLocation() + FVector(0, 0, -20.f));
		GS->ObjectiveLocation = Zombie->GetActorLocation();
		PushAlert(TEXT("DORSEY IS DOWN. GRAB THE KEYCARD."));
	}
	if (Zombie && Zombie->GetZombieType() == EZombieType::Boss && GS->Phase == ERunPhase::Boss)
	{
		SetPhase(ERunPhase::Escape);
	}
}

void ADawnRunGameMode::OnZombieRecycled(ADawnRunZombie* Zombie)
{
	if (Zombie && Zombie->bDropsKeycard && RunState()->Phase == ERunPhase::Keycard && KeySpot.IsValid())
	{
		ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Keycard, KeySpot->GetActorLocation() + FVector(0, 0, 60));
		PushAlert(TEXT("DORSEY IS GONE. HIS KEYCARD IS BACK AT THE MARKER."));
	}
}

void ADawnRunGameMode::OnKeycardTaken(ADawnRunCharacter* Player)
{
	if (RunState()->Phase == ERunPhase::Keycard)
	{
		if (Player) { DropMissionReward(Player->GetActorLocation()); }
		SetPhase(ERunPhase::SafeRoom1);
	}
}

void ADawnRunGameMode::OnScream(ADawnRunZombie* Screamer)
{
	PushAlert(TEXT("A SCREAMER CALLED THE HORDE"));
	for (int32 i = 0; i < 5; ++i) { SpawnZombie(Screamer->GetActorLocation(), EZombieType::Walker); }
}

// ---------- Subject Seven ----------

void ADawnRunGameMode::OnBossPhase(uint8 Phase)
{
	if (Phase == 2)
	{
		ValeSay(TEXT("It's calling the others! Watch the vents, the roof pipes are venting steam."));
		PushAlert(TEXT("SUBJECT SEVEN CALLS THE SWARM"));
		// Three steam vents around the arena.
		const FVector C = BossSpot.IsValid() ? BossSpot->GetActorLocation() : SquadCentre();
		for (int32 i = 0; i < 3; ++i)
		{
			const float A = i * 2.1f + FMath::FRand();
			Vents.Add(GetWorld()->SpawnActor<ADawnRunVent>(C + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * 700.f, FRotator::ZeroRotator));
		}
	}
	else if (Phase == 3)
	{
		ValeSay(TEXT("Its back is open! Every gun on that glowing spot, now!"));
		PushAlert(TEXT("SUBJECT SEVEN IS EXPOSED. HIT THE GLOWING BACK."));
	}
}

void ADawnRunGameMode::OnBossArmorBroken()
{
	PushAlert(TEXT("ARMOR BROKEN. THE BACK IS OPEN."));
}

void ADawnRunGameMode::SetBossHealth(float Pct, uint8 Phase)
{
	RunState()->BossHealthPct = Pct;
	RunState()->BossPhase = Phase;
}

void ADawnRunGameMode::BossSummon(const FVector& Where, int32 Count)
{
	PushAlert(TEXT("SUBJECT SEVEN SCREAMS. WALKERS INCOMING."));
	for (int32 i = 0; i < Count; ++i) { SpawnZombie(Where, EZombieType::Walker); }
}

void ADawnRunGameMode::OnLiftHalfway(const FVector& Hatch)
{
	if (bLiftBurstDone || RunState()->Phase != ERunPhase::Roof) { return; }
	bLiftBurstDone = true;
	ValeSay(TEXT("The power's flick-- ...ssshh... hatch! They're coming through the hatch!"));
	PushAlert(TEXT("THE LIGHTS DIE. PULSE THE CAGE!"));
	// Zombies drop in through the roof hatch, straight onto the cage.
	for (int32 i = 0; i < 4; ++i)
	{
		// Dropped from the hatch on purpose: no navmesh snap (they fall onto the cage), just the right size from the start.
		const FTransform Xf(Hatch + FVector(FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-120.f, 120.f), i * 120.f));
		if (ADawnRunZombie* Z = GetWorld()->SpawnActorDeferred<ADawnRunZombie>(ADawnRunZombie::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn))
		{
			Z->InitType(i == 0 ? EZombieType::Runner : EZombieType::Walker);
			Z->FinishSpawning(Xf);
		}
	}
}

// ---------- Director ----------

int32 ADawnRunGameMode::CountAlive(EZombieType* OnlyType) const
{
	int32 Alive = 0;
	for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
	{
		Alive += (!It->IsDead() && (!OnlyType || It->GetZombieType() == *OnlyType)) ? 1 : 0;
	}
	return Alive;
}

float ADawnRunGameMode::CurrentSpawnInterval() const
{
	const ADawnRunGameState* GS = RunState();
	// Quiet start, then slowly tighten; hold-outs and the roof are the peaks.
	float Interval = FMath::GetMappedRangeValueClamped(FVector2D(0.f, 240.f), FVector2D(4.f, 2.4f), RunTime);
	switch (GS->Phase)
	{
	case ERunPhase::CrashSite: Interval = 2.6f; break;
	case ERunPhase::Lab:       Interval = GS->bPowerOn || GS->MissionVersion == 0 ? 1.1f : 2.2f; break;
	case ERunPhase::Roof:      Interval = 1.6f; break;
	case ERunPhase::Boss:      Interval = 5.f; break;
	case ERunPhase::Escape:    Interval = 1.4f; break;
	default: break;
	}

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

	// Bigger squads, bigger hordes; the horde plan scales it.
	return Interval / (1.f + 0.3f * (Players.Num() - 1)) / FMath::Clamp(Intensity, 0.5f, 1.5f);
}

EZombieType ADawnRunGameMode::RollZombieType() const
{
	// Brutes are rare and capped: 1 at once (2 on Hard), never in the first 2 minutes.
	// Grabbers: after 90 s, a 7% roll, 1 at once (2 on Hard).
	EZombieType GrabberType = EZombieType::Grabber;
	if (RunTime > 90.f && CountAlive(&GrabberType) < (Difficulty == EDifficulty::Hard ? 2 : 1) && FMath::FRand() < 0.07f)
	{
		return EZombieType::Grabber;
	}

	EZombieType BruteType = EZombieType::Brute;
	const int32 MaxBrutes = Difficulty == EDifficulty::Hard ? 2 : 1;
	const bool bBruteOk = RunTime > 120.f && CountAlive(&BruteType) < MaxBrutes;
	const float W[4] = { Mix[0], RunTime > 30.f ? Mix[1] : 0.f, RunTime > 45.f ? Mix[2] : 0.f, bBruteOk ? Mix[3] : 0.f };
	const float Total = W[0] + W[1] + W[2] + W[3];
	float R = FMath::FRand() * Total;
	for (int32 i = 0; i < 4; ++i)
	{
		if (R < W[i]) { return EZombieType(i); }
		R -= W[i];
	}
	return EZombieType::Walker;
}

void ADawnRunGameMode::TickDirector(float DeltaSeconds)
{
	const int32 Alive = CountAlive();
	RunState()->ZombiesAlive = Alive;

	// Dev telemetry every 10 s: are zombies moving and closing in?
	LogTimer += DeltaSeconds;
	++LogFrames;
	if (LogTimer >= 10.f)
	{
		const float HostFps = LogFrames / LogTimer;
		LogTimer = 0.f;
		LogFrames = 0;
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
		UE_LOG(LogDawnRun, Log, TEXT("Director: phase %d alive %d moving %d nearest %.0fcm failedMoves %d clock %.0f fps %.0f"),
			int32(RunState()->Phase), Alive, Moving, Nearest, GDawnRunFailedMoves, RunState()->SecondsToSunrise, HostFps);
	}
	if (Alive >= MaxZombiesAlive || RunTime < 8.f || RunState()->IsRest()) { return; }

	SpawnAccumulator += DeltaSeconds;
	if (SpawnAccumulator < CurrentSpawnInterval()) { return; }
	SpawnAccumulator = 0.f;

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	if (Players.Num() > 0)
	{
		SpawnZombie(Players[FMath::RandRange(0, Players.Num() - 1)]->GetActorLocation(), RollZombieType());
	}
}

ADawnRunZombie* ADawnRunGameMode::SpawnZombie(const FVector& Near, EZombieType Type)
{
	TArray<ADawnRunMarker*> Spots = Markers(EMarkerKind::ZombieSpawn);
	if (Spots.Num() == 0) { return nullptr; }

	// Every spawn source (director, screamer, boss, surges) respects the cap.
	if (CountAlive() >= MaxZombiesAlive) { return nullptr; }

	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);

	// A good spot is out of every player's sight range, near the one we target, and on the same level (roof vs floor).
	TArray<ADawnRunMarker*> Good, SameLevel;
	for (ADawnRunMarker* S : Spots)
	{
		if (FMath::Abs(S->GetActorLocation().Z - Near.Z) > 350.f) { continue; }
		SameLevel.Add(S);
		bool bTooClose = false;
		for (ADawnRunCharacter* P : Players)
		{
			if (FVector::Dist(P->GetActorLocation(), S->GetActorLocation()) < MinSpawnDistance) { bTooClose = true; break; }
		}
		if (!bTooClose && FVector::Dist(Near, S->GetActorLocation()) <= MaxSpawnDistance) { Good.Add(S); }
	}
	if (Good.Num() == 0) { Good = SameLevel.Num() > 0 ? SameLevel : Spots; }

	ADawnRunMarker* Spot = Good[FMath::RandRange(0, Good.Num() - 1)];
	FVector Where = Spot->GetActorLocation() + FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), 0.f);

	// The jitter must not carry the spawn through a wall into the next room.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunSpawnJitter), false);
	const FVector Up(0, 0, 60.f);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Spot->GetActorLocation() + Up, Where + Up, ECC_WorldStatic, Params))
	{
		Where = Spot->GetActorLocation();
	}
	return SpawnZombieAt(ADawnRunZombie::StaticClass(), Where, FRotator::ZeroRotator, Type, false);
}

ADawnRunZombie* ADawnRunGameMode::SpawnZombieAt(TSubclassOf<ADawnRunZombie> Class, FVector Where, const FRotator& Rotation, EZombieType Type, bool bAlwaysSpawn)
{
	if (!*Class) { return nullptr; }

	// Snap onto the navmesh. Navmesh points sit at least an agent radius away from walls, so the capsule
	// does not start inside one (depenetration out of a 30 cm wall can pop it out on the far side).
	const float HalfHeight = 90.f * ADawnRunZombie::ScaleFor(Type);
	FVector Feet = Where;
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation OnNav;
		if (Nav->ProjectPointToNavigation(Where, OnNav, FVector(250.f, 250.f, 400.f))) { Feet = OnNav.Location; }
	}
	const FTransform Xf(Rotation, Feet + FVector(0, 0, HalfHeight + 10.f));

	// Deferred, so the type (and its body scale) is set before the spawn collision check runs.
	const ESpawnActorCollisionHandlingMethod Handling = bAlwaysSpawn
		? ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn
		: ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	ADawnRunZombie* Z = GetWorld()->SpawnActorDeferred<ADawnRunZombie>(Class, Xf, nullptr, nullptr, Handling);
	if (!Z) { return nullptr; }
	Z->InitType(Type);
	// Same transform as the deferred spawn, so FinishSpawning keeps the scale InitType just set.
	Z->FinishSpawning(Xf);
	return IsValid(Z) && !Z->IsActorBeingDestroyed() ? Z : nullptr;
}

void ADawnRunGameMode::RefillPickups()
{
	TArray<AActor*> Existing;
	for (TActorIterator<ADawnRunPickup> It(GetWorld()); It; ++It) { Existing.Add(*It); }
	for (TActorIterator<ADawnRunWeaponPickup> It(GetWorld()); It; ++It) { Existing.Add(*It); }

	for (ADawnRunMarker* Spot : Markers(EMarkerKind::PickupSpot))
	{
		bool bTaken = false;
		for (AActor* P : Existing)
		{
			if (FVector::Dist(P->GetActorLocation(), Spot->GetActorLocation()) < 150.f) { bTaken = true; break; }
		}
		if (bTaken || FMath::FRand() > 0.6f) { continue; }

		ADawnRunPickup::SpawnTyped(GetWorld(), FMath::FRand() < 0.6f ? EPickupType::Ammo : EPickupType::Medkit, Scatter(GetWorld(), Spot->GetActorLocation()) + FVector(0, 0, 60));
	}

	// Keep a couple of guns somewhere on the map to find.
	if (CountWeaponPickups() < 2) { SpawnFoundWeapons(1); }
}

int32 ADawnRunGameMode::CountWeaponPickups() const
{
	int32 N = 0;
	for (TActorIterator<ADawnRunWeaponPickup> It(GetWorld()); It; ++It) { N += It->IsActorBeingDestroyed() ? 0 : 1; }
	return N;
}

void ADawnRunGameMode::SpawnFoundWeapons(int32 Count)
{
	// Free pickup spots (nothing lying within 1.5 m), shuffled.
	TArray<FVector> Lying;
	for (TActorIterator<ADawnRunPickup> It(GetWorld()); It; ++It) { Lying.Add(It->GetActorLocation()); }
	for (TActorIterator<ADawnRunWeaponPickup> It(GetWorld()); It; ++It) { Lying.Add(It->GetActorLocation()); }
	TArray<ADawnRunMarker*> Free;
	for (ADawnRunMarker* Spot : Markers(EMarkerKind::PickupSpot))
	{
		bool bTaken = false;
		for (const FVector& L : Lying) { if (FVector::Dist(L, Spot->GetActorLocation()) < 150.f) { bTaken = true; break; } }
		if (!bTaken) { Free.Add(Spot); }
	}
	for (int32 i = Free.Num() - 1; i > 0; --i) { Free.Swap(i, FMath::RandRange(0, i)); }

	for (int32 i = 0; i < Count && i < Free.Num() && CountWeaponPickups() < MaxWeaponPickups; ++i)
	{
		const EWeapon W = ADawnRunWeaponPickup::RandomFoundWeapon();
		const FVector At = Scatter(GetWorld(), Free[i]->GetActorLocation());
		ADawnRunWeaponPickup::SpawnWeapon(GetWorld(), W, At + FVector(0, 0, 60));
		UE_LOG(LogDawnRun, Log, TEXT("Gun on the ground: %s near %s at (%.0f, %.0f)"), GetWeaponInfo(W).Name, *Free[i]->GetName(), At.X, At.Y);
	}
}

void ADawnRunGameMode::DropMissionReward(const FVector& Where)
{
	// Each finished mission leaves a gun and an ammo box at the objective (the HUD calls it out).
	if (CountWeaponPickups() < MaxWeaponPickups)
	{
		ADawnRunWeaponPickup::SpawnWeapon(GetWorld(), ADawnRunWeaponPickup::RandomFoundWeapon(), Where + FVector(80.f, 0.f, 60.f));
	}
	ADawnRunPickup::SpawnTyped(GetWorld(), EPickupType::Ammo, Where + FVector(-80.f, 0.f, 60.f));
}

ADawnRunCharacter* ADawnRunGameMode::CureCarrier() const
{
	TArray<ADawnRunCharacter*> Players;
	GetPlayers(Players);
	for (ADawnRunCharacter* P : Players) { if (P->HasCure()) { return P; } }
	return nullptr;
}
