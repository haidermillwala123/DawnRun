#pragma once

#include "CoreMinimal.h"
#include "DawnRunZombie.h"
#include "DawnRunBoss.generated.h"

// Subject Seven, the M5 roof boss (GAME_DESIGN section 7a). A zombie with three phases:
// P1 armored (bombs and the shotgun break the plates; charge and ground slam), P2 swarm (summons Walkers,
// steam vents), P3 exposed (weak point opens in 8 s windows, faster). Steers straight at its target
// with AddMovementInput instead of the navmesh, because the roof is one open arena.
UCLASS()
class DAWNRUN_API ADawnRunBoss : public ADawnRunZombie
{
	GENERATED_BODY()

public:
	ADawnRunBoss();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	// Cure Pulse staggers the boss briefly instead of stunning it.
	virtual void Stun(float Seconds) override;

	uint8 GetPhase() const { return Phase; }
	bool IsWeakPointOpen() const { return bWeakOpen; }

protected:
	virtual void Think() override;
	virtual float DamageScale(bool bRadial, bool bHeadshot, bool bBack, AController* Instigator) override;

	// The glowing weak point on its back: dark while armored or closed, amber when open.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> WeakPoint;

	UPROPERTY(ReplicatedUsing = OnRep_WeakOpen)
	bool bWeakOpen = false;

	UFUNCTION()
	void OnRep_WeakOpen();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastTelegraph(FVector_NetQuantize Where, float Radius, FColor Color);

private:
	void Slam();
	void HitPlayer(ADawnRunCharacter* P, float Damage, float Push);
	ADawnRunCharacter* BossTarget() const;

	TWeakObjectPtr<ADawnRunCharacter> Target;
	uint8 Phase = 1;
	float ArmorHealth = 300.f;
	float PhaseStart = 0.f;
	float NextSlam = 8.f;
	float NextCharge = 4.f;
	float ChargeUntil = -1.f;
	float NextSummon = 0.f;
	float LastMelee = -100.f;
	FTimerHandle SlamTimer;

	// Fall recovery: the boss steers straight at players with no navmesh, so it can walk off the roof edge.
	// If it ends up well below where it spawned it is put back, instead of the run waiting forever for a kill.
	FVector Home = FVector::ZeroVector;
	bool bHomeSet = false;
	float FallingSince = -1.f;
};
