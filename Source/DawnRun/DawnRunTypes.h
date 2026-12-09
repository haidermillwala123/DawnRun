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
	Cure,
};

UENUM(BlueprintType)
enum class EHero : uint8
{
	Cinder,
	Sol,
	Anvil,
	Kite,
};

// Per-hero weapon and ability numbers (GAME_DESIGN section 6). Plain data, read on every machine.
struct FHeroInfo
{
	const TCHAR* Name;
	const TCHAR* Role;
	const TCHAR* Ability;
	FLinearColor Color;
	const TCHAR* Weapon;
	float Damage;
	float FireInterval;
	int32 Pellets;
	float SpreadDeg;
	float Range;
	int32 MagSize;
	int32 StartReserve;
	float Recoil;
	float AbilityCooldown;
};

inline const FHeroInfo& GetHeroInfo(EHero Hero)
{
	static const FHeroInfo Infos[] = {
		{ TEXT("CINDER"), TEXT("DEMOLITIONS"), TEXT("STICKY BOMB"), FLinearColor(1.f, 0.48f, 0.18f), TEXT("ASSAULT RIFLE"), 25.f, 0.12f, 1, 0.6f, 10000.f, 30, 120, 0.35f, 12.f },
		{ TEXT("SOL"), TEXT("MEDIC"), TEXT("HEAL AURA"), FLinearColor(0.24f, 0.86f, 0.52f), TEXT("SMG"), 16.f, 0.075f, 1, 1.6f, 6000.f, 40, 160, 0.22f, 12.f },
		{ TEXT("ANVIL"), TEXT("TANK"), TEXT("SHIELD WALL"), FLinearColor(0.9f, 0.93f, 0.96f), TEXT("SHOTGUN"), 14.f, 0.85f, 8, 6.f, 2500.f, 8, 32, 1.4f, 15.f },
		{ TEXT("KITE"), TEXT("SCOUT"), TEXT("SCAN PULSE"), FLinearColor(0.35f, 0.66f, 1.f), TEXT("MARKSMAN RIFLE"), 70.f, 0.4f, 1, 0.f, 15000.f, 10, 40, 1.1f, 15.f },
	};
	return Infos[FMath::Clamp(int32(Hero), 0, 3)];
}

UENUM(BlueprintType)
enum class ERunPhase : uint8
{
	FindKeycard,
	HoldLab,
	Extract,
	Won,
	Lost,
};
