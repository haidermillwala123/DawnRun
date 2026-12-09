#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DawnRunTypes.h"
#include "DawnRunGameMode.generated.h"

class ADawnRunCharacter;
class ADawnRunZombie;
class ADawnRunMarker;
class ADawnRunGameState;

// Server-only rules for a run: the objective chain, the sunrise clock, the zombie director, pickups,
// and win/lose. Every random choice (keycard spot, spawn points, zombie mix) is rolled per run.
UCLASS()
class DAWNRUN_API ADawnRunGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADawnRunGameMode();

	virtual void StartPlay() override;
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;
	virtual void Tick(float DeltaSeconds) override;

	void OnPlayerDownedChanged(ADawnRunCharacter* Character);
	void OnZombieKilled(ADawnRunZombie* Zombie, AController* Killer, bool bHeadshot);
	void OnKeycardTaken(ADawnRunCharacter* Player);
	void OnScream(ADawnRunZombie* Screamer);
	bool OnCurePicked(ADawnRunCharacter* Player);
	void OnCurePassed(ADawnRunCharacter* NewCarrier);
	void OnPlayerDied(ADawnRunCharacter* Player);

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Run")
	float CureDropSeconds = 25.f;

	bool IsFriendlyFireOn() const { return bFriendlyFire; }

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Run")
	float RunSeconds = 600.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Run")
	float HoldSeconds = 75.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Run")
	float RestartDelaySeconds = 8.f;

	// Hard cap from the Mac soak-test budget (GAME_DESIGN day-3 gate).
	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Director")
	int32 MaxZombiesAlive = 30;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Director")
	float MinSpawnDistance = 1200.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Director")
	float MaxSpawnDistance = 4500.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun")
	bool bFriendlyFire = false;

private:
	ADawnRunGameState* RunState() const;
	TArray<ADawnRunMarker*> Markers(EMarkerKind Type) const;
	void GetPlayers(TArray<ADawnRunCharacter*>& Out) const;

	void SetPhase(ERunPhase NewPhase);
	void PushAlert(const FString& Text);
	void EndRun(bool bWon, const FString& Why);
	void RestartRun();

	void TickDirector(float DeltaSeconds);
	float CurrentSpawnInterval() const;
	EZombieType RollZombieType() const;
	bool SpawnZombie(const FVector& Near, bool bAnySpot);
	void RefillPickups();
	void TryRespawn(TWeakObjectPtr<ADawnRunCharacter> Player);
	ADawnRunCharacter* CureCarrier() const;

	TWeakObjectPtr<ADawnRunMarker> HoldZone;
	TWeakObjectPtr<ADawnRunMarker> ExitZone;
	float SpawnAccumulator = 0.f;
	float PickupAccumulator = 0.f;
	float RunTime = 0.f;
	FTimerHandle RestartTimer;
};
