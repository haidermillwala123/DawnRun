#pragma once

#include "CoreMinimal.h"
#include "DawnRunTypes.generated.h"

UENUM(BlueprintType)
enum class EMarkerKind : uint8
{
	ZombieSpawn,
	KeycardSpot,
	PickupSpot,
	HoldZone,
	Extraction,
};

UENUM(BlueprintType)
enum class EZombieType : uint8
{
	Walker,
	Runner,
	Screamer,
};

UENUM(BlueprintType)
enum class EPickupType : uint8
{
	Ammo,
	Medkit,
	Keycard,
};

UENUM(BlueprintType)
enum class ERunPhase : uint8
{
	FindKeycard,
	HoldLab,
	Extract,
	Won,
	Lost,
};
