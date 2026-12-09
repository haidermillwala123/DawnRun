#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DawnRunTypes.h"
#include "DawnRunZombie.generated.h"

class UStaticMeshComponent;
class ADawnRunCharacter;

// One zombie. The server runs its brain (chase nearest standing player, hit when close);
// clients only see movement, the stand-in body and the death ragdoll.
UCLASS()
class DAWNRUN_API ADawnRunZombie : public ACharacter
{
	GENERATED_BODY()

public:
	ADawnRunZombie();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	// Server: call right after spawning.
	void InitType(EZombieType InType);

	bool IsDead() const { return bDead; }
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }
	float GetHealthPct() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	EZombieType GetZombieType() const { return Type; }

	// Server: stunned zombies stand still and do not attack.
	void Stun(float Seconds);
	// Server: KITE's scan. Marked zombies take +50% damage and show through walls.
	void Mark(float Seconds);
	// Server: shove finisher, an instant kill.
	void Finish(AController* Killer, const FVector& Direction);

	// Server time until which this zombie is marked (any machine can compare to GameState server time).
	UPROPERTY(Replicated)
	float MarkedUntil = -1.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(ReplicatedUsing = OnRep_Type)
	EZombieType Type = EZombieType::Walker;

	UFUNCTION()
	void OnRep_Type();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastDie(FVector_NetQuantizeNormal HitDirection, bool bHeadshot);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastAttack();

private:
	void Think();
	ADawnRunCharacter* PickTarget() const;
	void ApplyLook();

	FTimerHandle ThinkTimer;
	void Die(AController* Killer, const FVector& HitDir, bool bHeadshot);
	float Health = 75.f;
	float MaxHealth = 75.f;
	float StunnedUntil = -1.f;
	bool bLastHitHeadshot = false;
	float AttackDamage = 10.f;
	float AttackInterval = 1.2f;
	float LastAttackTime = -100.f;
	bool bDead = false;
	bool bScreamed = false;
};
