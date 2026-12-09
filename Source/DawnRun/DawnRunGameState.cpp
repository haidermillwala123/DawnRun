#include "DawnRunGameState.h"

#include "Net/UnrealNetwork.h"

void ADawnRunGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunGameState, Phase);
	DOREPLIFETIME(ADawnRunGameState, SecondsToSunrise);
	DOREPLIFETIME(ADawnRunGameState, HoldProgress);
	DOREPLIFETIME(ADawnRunGameState, ObjectiveLocation);
	DOREPLIFETIME(ADawnRunGameState, Kills);
	DOREPLIFETIME(ADawnRunGameState, ZombiesAlive);
	DOREPLIFETIME(ADawnRunGameState, Alert);
	DOREPLIFETIME(ADawnRunGameState, AlertTime);
	DOREPLIFETIME(ADawnRunGameState, ResultText);
	DOREPLIFETIME(ADawnRunGameState, bCureDropped);
	DOREPLIFETIME(ADawnRunGameState, CureDropDeadline);
	DOREPLIFETIME(ADawnRunGameState, CureLocation);
}

FString ADawnRunGameState::GetObjectiveText() const
{
	switch (Phase)
	{
	case ERunPhase::FindKeycard: return TEXT("FIND DORSEY'S KEYCARD");
	case ERunPhase::HoldLab:     return TEXT("HOLD THE LAB WHILE THE CURE SYNTHESISES");
	case ERunPhase::Extract:     return bCureDropped ? TEXT("THE CURE IS ON THE FLOOR - PICK IT UP") : TEXT("GET EVERYONE TO THE ROOF EXIT");
	case ERunPhase::Won:         return TEXT("EXTRACTED");
	default:                     return TEXT("RUN LOST");
	}
}

FString ADawnRunGameState::GetObjectiveLabel() const
{
	switch (Phase)
	{
	case ERunPhase::FindKeycard: return FString(); // the keycard has to be searched for
	case ERunPhase::HoldLab:     return TEXT("LAB");
	case ERunPhase::Extract:     return bCureDropped ? TEXT("CURE") : TEXT("EXIT");
	default:                     return FString();
	}
}
