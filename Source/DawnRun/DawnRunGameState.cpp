#include "DawnRunGameState.h"

#include "Net/UnrealNetwork.h"

void ADawnRunGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunGameState, Phase);
	DOREPLIFETIME(ADawnRunGameState, MissionVersion);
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
	case ERunPhase::CrashSite: return TEXT("M1  HOLD THE CRASH SITE");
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
	case ERunPhase::CrashSite: return MissionVersion == 0 ? TEXT("STAND IN THE RING AT THE WRECK UNTIL VALE GETS THROUGH") : TEXT("FIGHT YOUR WAY TO THE HOSPITAL DOORS - EVERYONE");
	case ERunPhase::Keycard:   return MissionVersion == 0 ? TEXT("SEARCH FOR DORSEY'S BODY AND HIS KEYCARD") : TEXT("DORSEY TURNED. KILL HIM AND TAKE THE KEYCARD");
	case ERunPhase::Lab:
		if (MissionVersion == 1 && !bPowerOn) { return TEXT("RESTORE POWER - HOLD F AT THE SWITCH"); }
		return TEXT("STAND IN THE RING IN LAB B3 WHILE THE COOLER SEALS");
	case ERunPhase::Roof:      return TEXT("GET THE CURE CARRIER INTO THE ROOF ZONE");
	case ERunPhase::SafeRoom1:
	case ERunPhase::SafeRoom2: return TEXT("CATCH YOUR BREATH. RELOAD. HEAL. GRAB THE GUN.");
	case ERunPhase::Boss:      return TEXT("KILL SUBJECT SEVEN - HIT THE GLOWING BACK");
	case ERunPhase::Escape:    return TEXT("EVERYONE ONTO THE HELIPAD");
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
