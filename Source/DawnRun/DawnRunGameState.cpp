#include "DawnRunGameState.h"
#include "DawnRunAtmosphere.h"
#include "Engine/World.h"

#include "Net/UnrealNetwork.h"

void ADawnRunGameState::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) { return; }
	// World art belongs to the world, not to whether the HUD happened to draw this frame.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	GetWorld()->SpawnActor<ADawnRunAtmosphere>(ADawnRunAtmosphere::StaticClass(), FTransform::Identity, Params);
}

void ADawnRunGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunGameState, Phase);
	DOREPLIFETIME(ADawnRunGameState, MissionVersion);
	DOREPLIFETIME(ADawnRunGameState, bRoofRouteUsesLift);
	DOREPLIFETIME(ADawnRunGameState, bPowerOn);
	DOREPLIFETIME(ADawnRunGameState, Difficulty);
	DOREPLIFETIME(ADawnRunGameState, SecondsToSunrise);
	DOREPLIFETIME(ADawnRunGameState, HoldProgress);
	DOREPLIFETIME(ADawnRunGameState, ObjectiveLocation);
	DOREPLIFETIME(ADawnRunGameState, ObjectiveRadius);
	DOREPLIFETIME(ADawnRunGameState, InZoneCount);
	DOREPLIFETIME(ADawnRunGameState, StandingPlayers);
	DOREPLIFETIME(ADawnRunGameState, Kills);
	DOREPLIFETIME(ADawnRunGameState, ZombiesAlive);
	DOREPLIFETIME(ADawnRunGameState, Score);
	DOREPLIFETIME(ADawnRunGameState, Alert);
	DOREPLIFETIME(ADawnRunGameState, AlertTime);
	DOREPLIFETIME(ADawnRunGameState, ValeLine);
	DOREPLIFETIME(ADawnRunGameState, ValeLineTime);
	DOREPLIFETIME(ADawnRunGameState, ResultText);
	DOREPLIFETIME(ADawnRunGameState, NewsReport);
	DOREPLIFETIME(ADawnRunGameState, Awards);
	DOREPLIFETIME(ADawnRunGameState, bCureDropped);
	DOREPLIFETIME(ADawnRunGameState, CureDropDeadline);
	DOREPLIFETIME(ADawnRunGameState, CureLocation);
	DOREPLIFETIME(ADawnRunGameState, BossHealthPct);
	DOREPLIFETIME(ADawnRunGameState, BossPhase);
	DOREPLIFETIME(ADawnRunGameState, CutsceneId);
	DOREPLIFETIME(ADawnRunGameState, CutsceneEnd);
	DOREPLIFETIME(ADawnRunGameState, SkipVotes);
	DOREPLIFETIME(ADawnRunGameState, AskValeReadyTime);
	DOREPLIFETIME(ADawnRunGameState, bValeWaiting);
	DOREPLIFETIME(ADawnRunGameState, PingLocation);
	DOREPLIFETIME(ADawnRunGameState, PingTime);
}

int32 ADawnRunGameState::MissionNumber() const
{
	switch (Phase)
	{
	case ERunPhase::CrashSite: return 1;
	case ERunPhase::Keycard:
	case ERunPhase::SafeRoom1: return 2;
	case ERunPhase::Lab:       return 3;
	case ERunPhase::Roof:
	case ERunPhase::SafeRoom2: return 4;
	default:                   return 5;
	}
}

FString ADawnRunGameState::GetMissionTitle() const
{
	switch (Phase)
	{
	case ERunPhase::CrashSite: return MissionVersion == 0 ? TEXT("M1  HOLD THE CRASH SITE") : TEXT("M1  REACH THE HOSPITAL");
	case ERunPhase::Keycard:   return TEXT("M2  FIND THE KEYCARD");
	case ERunPhase::SafeRoom1: return TEXT("SAFE ROOM");
	case ERunPhase::Lab:       return TEXT("M3  SEAL THE CURE");
	case ERunPhase::Roof:      return TEXT("M4  CARRY THE CURE TO THE ROOF");
	case ERunPhase::SafeRoom2: return TEXT("SAFE ROOM");
	case ERunPhase::Boss:      return TEXT("M5  SUBJECT SEVEN");
	case ERunPhase::Escape:    return TEXT("M5  ESCAPE");
	default:                   return FString();
	}
}

FString ADawnRunGameState::GetObjectiveText() const
{
	if (bCureDropped) { return TEXT("THE CURE IS ON THE FLOOR - PICK IT UP"); }
	switch (Phase)
	{
	case ERunPhase::CrashSite: return MissionVersion == 0 ? TEXT("HOLD INSIDE THE WRECK RING UNTIL VALE MAKES CONTACT") : TEXT("BRING EVERY STANDING SQUAD MEMBER TO THE HOSPITAL ENTRANCE");
	case ERunPhase::Keycard:   return MissionVersion == 0 ? TEXT("FOLLOW THE SEARCH MARKER AND PICK UP DORSEY'S KEYCARD") : TEXT("FOLLOW DORSEY, THEN PICK UP THE KEYCARD HE DROPS");
	case ERunPhase::Lab:
		if (MissionVersion == 1 && !bPowerOn) { return TEXT("RESTORE POWER - HOLD F AT THE SWITCH"); }
		return TEXT("STAY INSIDE THE LAB B3 RING UNTIL THE COOLER SEALS");
	case ERunPhase::Roof:      return bRoofRouteUsesLift ? TEXT("TAKE THE SERVICE LIFT WITH THE CURE CARRIER") : TEXT("TAKE THE STAIRS WITH THE CURE CARRIER");
	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2: return TEXT("CATCH YOUR BREATH. RELOAD. HEAL. GRAB THE GUN.");
	case ERunPhase::Boss:      return TEXT("DEFEAT SUBJECT SEVEN SO THE PILOT CAN LAND");
	case ERunPhase::Escape:    return TEXT("BRING THE SQUAD AND THE CURE INTO THE HELIPAD RING");
	case ERunPhase::Won:       return TEXT("EXTRACTED");
	default:                   return TEXT("RUN LOST");
	}
}

FString ADawnRunGameState::GetObjectiveLabel() const
{
	if (bCureDropped) { return TEXT("CURE"); }
	switch (Phase)
	{
	case ERunPhase::CrashSite: return MissionVersion == 0 ? TEXT("WRECK") : TEXT("DOORS");
	case ERunPhase::Keycard:   return MissionVersion == 1 ? TEXT("DORSEY") : TEXT("SEARCH AREA");
	case ERunPhase::Lab:       return (MissionVersion == 1 && !bPowerOn) ? TEXT("POWER") : TEXT("LAB B3");
	case ERunPhase::Roof:      return TEXT("ROOF");
	case ERunPhase::Boss:      return TEXT("SUBJECT SEVEN");
	case ERunPhase::Escape:    return TEXT("HELICOPTER");
	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2: return TEXT("SUPPLIES");
	default:                   return FString();
	}
}
