#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DawnRunAbilityActors.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UProjectileMovementComponent;

// ANVIL's shield wall: blocks zombies (Pawn channel) for a few seconds, bullets pass through.
UCLASS()
class DAWNRUN_API ADawnRunShield : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunShield();

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Wall;
};

// CINDER's sticky bomb: thrown, sticks to whatever it hits, blows after 4 s or when Cinder presses again.
UCLASS()
class DAWNRUN_API ADawnRunBomb : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunBomb();
	virtual void BeginPlay() override;

	// Server.
	void Detonate();

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun")
	float Damage = 160.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun")
	float Radius = 450.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UProjectileMovementComponent> Movement;

	UFUNCTION()
	void OnStop(const FHitResult& Hit);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastExplode(FVector_NetQuantize Where);

private:
	FTimerHandle FuseTimer;
	bool bDetonated = false;
};
