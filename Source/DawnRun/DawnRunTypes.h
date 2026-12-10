#pragma once

#include "CoreMinimal.h"
#include "DawnRunTypes.generated.h"

UENUM(BlueprintType)
enum class EMarkerKind : uint8
{
	ZombieSpawn,
	KeycardSpot,
	PickupSpot,
	HoldZone,        // M3: Lab B3 (one rolled per run)
	Extraction,      // unused since v6 missions; kept so old maps load
	CrashSite,       // M1 version A: defend the wreck
	HospitalDoors,   // M1 version B: fight to the doors
	PowerSwitch,     // M3 version B: restore power first
	RoofGoal,        // M4: the carrier reaches the roof here
	Helipad,         // M5: escape zone once Subject Seven is dead
	BlockStairs,     // M4: blocker spot when the stairwell route is closed
	BlockElevator,   // M4: blocker spot when the elevator route is closed
	BossSpawn,       // M5
	SafeDrop,        // safe rooms: one ammo + one medkit
};

UENUM(BlueprintType)
enum class EZombieType : uint8
{
	Walker,
	Runner,
	Screamer,
	Brute,
	Boss,        // Subject Seven (ADawnRunBoss)
	Grabber,     // pins one player in place until a teammate shoots or shoves it off (stretch goal 2)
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

// Ultimates (GAME_DESIGN Part B stretch goal 4), charged by kills and revives, fired with X.
inline const TCHAR* GetUltName(EHero Hero)
{
	static const TCHAR* Names[] = { TEXT("AIRSTRIKE"), TEXT("LAST LIGHT"), TEXT("IRON LINE"), TEXT("DEADEYE") };
	return Names[FMath::Clamp(int32(Hero), 0, 3)];
}

UENUM(BlueprintType)
enum class ERunPhase : uint8
{
	CrashSite,   // M1
	Keycard,     // M2
	SafeRoom1,
	Lab,         // M3
	Roof,        // M4
	SafeRoom2,
	Boss,        // M5
	Escape,      // M5: boss dead, get to the helicopter
	Won,
	Lost,
};

UENUM(BlueprintType)
enum class EDifficulty : uint8
{
	Easy,
	Normal,
	Hard,
};

// GAME_DESIGN section 12.
struct FDifficultyInfo
{
	const TCHAR* Name;
	float ClockSeconds;
	float CapScale;
	float ZombieDamage;
	float BossHealth;
	int32 RevivesBeforeDeath;   // -1 = unlimited
};

inline const FDifficultyInfo& GetDifficultyInfo(EDifficulty D)
{
	static const FDifficultyInfo Infos[] = {
		{ TEXT("EASY"),   1200.f, 0.7f, 0.7f, 0.7f, -1 },
		{ TEXT("NORMAL"),  900.f, 1.0f, 1.0f, 1.0f,  2 },
		{ TEXT("HARD"),    720.f, 1.0f, 1.4f, 1.5f,  1 },
	};
	return Infos[FMath::Clamp(int32(D), 0, 2)];
}
