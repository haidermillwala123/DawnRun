#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DawnRunTypes.h"
#include "DawnRunGameMode.generated.h"

class ADawnRunCharacter;
class ADawnRunZombie;
class ADawnRunBoss;
class ADawnRunHeli;
class ADawnRunMarker;
class ADawnRunGameState;
class UDawnRunAI;

// Server-only rules for a run: the M1-M5 mission chain (two random versions each), safe rooms, the
// sunrise clock, difficulty, the zombie director, pickups, cutscene pauses and win/lose.
// Every random choice (versions, keycard spot, lab, blocked route, spawn points, zombie mix) is rolled per run.
UCLASS()
class DAWNRUN_API ADawnRunGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADawnRunGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal) override;
	virtual void StartPlay() override;
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;
	// The squad drops in together at one insertion point, picked at random per run (PlayerStart tags Insert_*).
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void Tick(float DeltaSeconds) override;

	void OnPlayerDownedChanged(ADawnRunCharacter* Character);
	void OnZombieKilled(ADawnRunZombie* Zombie, AController* Killer, bool bHeadshot);
	// A stuck or fallen zombie was removed (no kill). Dorsey brings his keycard back to the key spot.
	void OnZombieRecycled(ADawnRunZombie* Zombie);
	void OnKeycardTaken(ADawnRunCharacter* Player);
	void OnScream(ADawnRunZombie* Screamer);
	bool OnCurePicked(ADawnRunCharacter* Player);
	void OnCurePassed(ADawnRunCharacter* NewCarrier);
	void OnPlayerDied(ADawnRunCharacter* Player);
	void OnSkipVote(ADawnRunCharacter* Player);
	void OnAskVale(ADawnRunCharacter* Player, const FString& Question);

	// Subject Seven.
	void OnBossPhase(uint8 Phase);
	void OnBossArmorBroken();
	void SetBossHealth(float Pct, uint8 Phase);
	void BossSummon(const FVector& Where, int32 Count);
	// M4 elevator route: "The Last Elevator" burst.
	void OnLiftHalfway(const FVector& Hatch);

	float GetZombieDamageScale() const { return GetDifficultyInfo(Difficulty).ZombieDamage; }
	// How many times a player can be revived before the next down kills them (-1 = unlimited).
	int32 RevivesAllowed() const { return GetDifficultyInfo(Difficulty).RevivesBeforeDeath; }
	bool IsFriendlyFireOn() const { return bFriendlyFire; }

	void PushAlert(const FString& Text);
	// Dr. Vale's radio subtitle.
	void ValeSay(const FString& Text);

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Run")
	float CureDropSeconds = 25.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Run")
	float RestartDelaySeconds = 20.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Run")
	float SafeRoomSeconds = 25.f;

	// Hard cap from the Mac soak-test budget (GAME_DESIGN day-3 gate), scaled by difficulty.
	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Director")
	int32 MaxZombiesAlive = 30;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Director")
	float MinSpawnDistance = 1200.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Director")
	float MaxSpawnDistance = 4500.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun")
	bool bFriendlyFire = false;

	// M3 version B: how close to the power switch a player must stand while holding F.
	static constexpr float PowerSwitchRange = 300.f;

	// Most guns lying on the ground at once (dropped guns included).
	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Weapons")
	int32 MaxWeaponPickups = 8;

	ADawnRunGameState* RunState() const;
	void GetPlayers(TArray<ADawnRunCharacter*>& Out) const;

private:
	FName InsertionTag;
	TArray<ADawnRunMarker*> Markers(EMarkerKind Type) const;
	ADawnRunMarker* RollMarker(EMarkerKind Type) const;
	ADawnRunMarker* NearestMarker(EMarkerKind Type, const FVector& To) const;
	FVector SquadCentre() const;

	void SetPhase(ERunPhase NewPhase);
	void RefreshObjective();
	void TickMission(float DeltaSeconds, const TArray<ADawnRunCharacter*>& Players);
	void TickDev(float DeltaSeconds, const TArray<ADawnRunCharacter*>& Players);
	// bDeath: the squad went down, so the end plays a slow-motion beat before the end card.
	void EndRun(bool bWon, const FString& Why, bool bDeath = false);
	void FinishEndRun(bool bWon);
	void RestartRun();
	void PlayCutscene(FName Id, float Seconds);
	bool IsCutscenePlaying() const;
	int32 CountInZone(const ADawnRunMarker* Zone, const TArray<ADawnRunCharacter*>& Players) const;

	void TickDirector(float DeltaSeconds);
	float CurrentSpawnInterval() const;
	EZombieType RollZombieType() const;
	ADawnRunZombie* SpawnZombie(const FVector& Near, EZombieType Type);
	// Every zombie spawn goes through here: snapped onto the navmesh (clear of walls), type and size set
	// before the spawn collision check, so a big capsule is never born inside a wall and popped out the far side.
	ADawnRunZombie* SpawnZombieAt(TSubclassOf<ADawnRunZombie> Class, FVector Where, const FRotator& Rotation, EZombieType Type, bool bAlwaysSpawn);
	void RefillPickups();
	// Guns on the ground: a few at the start, more at refills, and one as a reward for each mission.
	void SpawnFoundWeapons(int32 Count);
	void DropMissionReward(const FVector& Where);
	int32 CountWeaponPickups() const;
	void TryRespawn(TWeakObjectPtr<ADawnRunCharacter> Player);
	ADawnRunCharacter* CureCarrier() const;
	int32 CountAlive(EZombieType* OnlyType = nullptr) const;

	EDifficulty Difficulty = EDifficulty::Normal;
	TMap<TWeakObjectPtr<AController>, EHero> WantedHeroes;

	// Rolled per run.
	uint8 Versions[5] = { 0, 0, 0, 0, 0 };
	bool bStairsBlocked = false;
	TWeakObjectPtr<ADawnRunMarker> Wreck, Doors, KeySpot, Lab, PowerSwitch, Roof, Helipad, BossSpot;

	TWeakObjectPtr<ADawnRunZombie> Dorsey;
	TWeakObjectPtr<ADawnRunBoss> Boss;
	TWeakObjectPtr<ADawnRunHeli> Heli;
	TArray<TWeakObjectPtr<AActor>> Vents;
	TSet<TWeakObjectPtr<ADawnRunCharacter>> SkipVoters;

	UPROPERTY(Transient)
	TObjectPtr<UDawnRunAI> AI;

	float PhaseTime = 0.f;
	float PowerProgress = 0.f;
	float SpawnAccumulator = 0.f;
	float PickupAccumulator = 0.f;
	float RunTime = 0.f;
	float LogTimer = 0.f;
	int32 LogFrames = 0;
	bool bDevGrabberSpawned = false;
	bool bDevUltFired = false;
	bool bDevSetupDone = false;
	bool bIntroPlayed = false;
	bool bLiftBurstDone = false;
	bool bRunStarted = false;
	int32 Downs = 0;
	int32 Revives = 0;
	int32 KillsByHero[4] = { 0, 0, 0, 0 };
	int32 DownsByHero[4] = { 0, 0, 0, 0 };
	// Horde plan (AI2 or the rules fallback): weights for Walker, Runner, Screamer, Brute, and a spawn-rate scale.
	float Mix[4] = { 1.f, 0.35f, 0.12f, 0.03f };
	float Intensity = 1.f;
	FTimerHandle RestartTimer;
	FTimerHandle SlowMoTimer;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// Dev auto-run state (members, so ServerTravel resets them).
	bool bDevDropped = false;
	float DevExerciseTimer = 0.f;

	friend class UDawnRunAI;
};
