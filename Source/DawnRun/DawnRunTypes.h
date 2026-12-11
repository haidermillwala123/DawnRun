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
		{ TEXT("CINDER"), TEXT("DEMOLITIONS"), TEXT("STICKY BOMB"), FLinearColor(1.f, 0.48f, 0.18f), TEXT("ASSAULT RIFLE"), 32.f, 0.12f, 1, 0.6f, 10000.f, 30, 180, 0.35f, 12.f },
		{ TEXT("SOL"), TEXT("MEDIC"), TEXT("HEAL AURA"), FLinearColor(0.24f, 0.86f, 0.52f), TEXT("SMG"), 21.f, 0.075f, 1, 1.6f, 6000.f, 40, 240, 0.22f, 12.f },
		{ TEXT("ANVIL"), TEXT("TANK"), TEXT("SHIELD WALL"), FLinearColor(0.9f, 0.93f, 0.96f), TEXT("SHOTGUN"), 17.f, 0.85f, 8, 6.f, 2500.f, 8, 48, 1.4f, 15.f },
		{ TEXT("KITE"), TEXT("SCOUT"), TEXT("SCAN PULSE"), FLinearColor(0.35f, 0.66f, 1.f), TEXT("MARKSMAN RIFLE"), 80.f, 0.4f, 1, 0.f, 15000.f, 10, 60, 1.1f, 15.f },
	};
	return Infos[FMath::Clamp(int32(Hero), 0, 3)];
}

// Every gun in the game. The first four are the heroes' starting weapons (same order as EHero);
// the rest are only found on the ground. Append new guns before None.
UENUM(BlueprintType)
enum class EWeapon : uint8
{
	AssaultRifle,
	SMG,
	Shotgun,
	MarksmanRifle,
	LMG,
	Magnum,
	AutoShotgun,
	Sniper,
	MachinePistol,
	None,
};

constexpr int32 NumWeapons = int32(EWeapon::None);
constexpr int32 FirstFoundWeapon = int32(EWeapon::LMG);

// Per-gun numbers. Plain data, read on every machine.
// Balance (Dec 2026): a Walker (60 hp) takes 2 rifle body shots or 1 headshot (3x); slow guns hit hard,
// fast guns spend more bullets per kill. Reserves are ~1.5x the old ones; max reserve is twice StartReserve.
struct FWeaponInfo
{
	const TCHAR* Name;
	float Damage;
	float FireInterval;
	int32 Pellets;
	float SpreadDeg;
	float Range;
	int32 MagSize;
	int32 StartReserve;    // max reserve is twice this
	float Recoil;
	float ReloadSeconds;
	int32 Penetration;     // how many zombies one bullet can pass through (1 = stops at the first)
	const TCHAR* FireSound;
	float FirePitch;
	const TCHAR* ReloadSound;
	FLinearColor Color;    // pickup glow and first-person tint
	FVector GunScale;      // stand-in gun mesh (basic cube) proportions
};

inline const FWeaponInfo& GetWeaponInfo(EWeapon Weapon)
{
	static const FWeaponInfo Infos[] = {
		{ TEXT("ASSAULT RIFLE"),   32.f, 0.12f,  1, 0.6f, 10000.f, 30, 180, 0.35f, 1.6f, 1, TEXT("S_Fire_Rifle"),    1.0f,  TEXT("S_Reload_Rifle"),    FLinearColor(1.f, 0.48f, 0.18f),  FVector(0.5f, 0.06f, 0.08f) },
		{ TEXT("SMG"),             21.f, 0.075f, 1, 1.6f,  6000.f, 40, 240, 0.22f, 1.4f, 1, TEXT("S_Fire_SMG"),      1.0f,  TEXT("S_Reload_Rifle"),    FLinearColor(0.24f, 0.86f, 0.52f), FVector(0.35f, 0.06f, 0.09f) },
		{ TEXT("SHOTGUN"),         17.f, 0.85f,  8, 6.0f,  2500.f,  8,  48, 1.4f,  2.2f, 1, TEXT("S_Fire_Shotgun"),  1.0f,  TEXT("S_Reload_Shotgun"),  FLinearColor(0.9f, 0.93f, 0.96f),  FVector(0.45f, 0.09f, 0.1f) },
		{ TEXT("MARKSMAN RIFLE"),  80.f, 0.4f,   1, 0.0f, 15000.f, 10,  60, 1.1f,  1.8f, 2, TEXT("S_Fire_Marksman"), 1.0f,  TEXT("S_Reload_Marksman"), FLinearColor(0.35f, 0.66f, 1.f),   FVector(0.75f, 0.05f, 0.07f) },
		// Found on the ground.
		{ TEXT("LMG"),             27.f, 0.09f,  1, 1.4f,  9000.f, 80, 240, 0.3f,  3.2f, 1, TEXT("S_Fire_Rifle"),    0.85f, TEXT("S_Reload_Rifle"),    FLinearColor(1.f, 0.3f, 0.2f),    FVector(0.65f, 0.1f, 0.12f) },
		{ TEXT("MAGNUM"),         110.f, 0.5f,   1, 0.2f,  8000.f,  6,  42, 1.6f,  2.0f, 2, TEXT("S_Fire_Marksman"), 1.25f, TEXT("S_Reload_Marksman"), FLinearColor(1.f, 0.85f, 0.3f),   FVector(0.25f, 0.05f, 0.1f) },
		{ TEXT("AUTO SHOTGUN"),    14.f, 0.3f,   7, 7.0f,  2200.f, 12,  60, 0.9f,  2.4f, 1, TEXT("S_Fire_Shotgun"),  1.15f, TEXT("S_Reload_Shotgun"),  FLinearColor(0.95f, 0.45f, 0.9f), FVector(0.5f, 0.11f, 0.11f) },
		{ TEXT("SNIPER"),         220.f, 1.2f,   1, 0.0f, 20000.f,  5,  30, 2.2f,  2.6f, 4, TEXT("S_Fire_Marksman"), 0.8f,  TEXT("S_Reload_Marksman"), FLinearColor(0.6f, 0.4f, 1.f),    FVector(0.9f, 0.05f, 0.07f) },
		{ TEXT("MACHINE PISTOL"),  16.f, 0.055f, 1, 2.6f,  4000.f, 32, 256, 0.15f, 1.2f, 1, TEXT("S_Fire_SMG"),      1.25f, TEXT("S_Reload_Rifle"),    FLinearColor(0.3f, 1.f, 0.9f),    FVector(0.22f, 0.05f, 0.09f) },
	};
	static_assert(UE_ARRAY_COUNT(Infos) == NumWeapons, "One FWeaponInfo per EWeapon");
	return Infos[FMath::Clamp(int32(Weapon), 0, NumWeapons - 1)];
}

// A shotgun-class gun breaks Subject Seven's armor plates.
inline bool IsShotgun(EWeapon Weapon) { return Weapon != EWeapon::None && GetWeaponInfo(Weapon).Pellets > 1; }

inline EWeapon GetHeroWeapon(EHero Hero) { return EWeapon(FMath::Clamp(int32(Hero), 0, 3)); }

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
