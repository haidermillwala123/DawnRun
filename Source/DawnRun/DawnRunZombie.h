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
	float Health = 75.f;
	float AttackDamage = 10.f;
	float AttackInterval = 1.2f;
	float LastAttackTime = -100.f;
	bool bDead = false;
	bool bScreamed = false;
};
