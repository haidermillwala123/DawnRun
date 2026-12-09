#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DawnRunTypes.h"
#include "DawnRunPickup.generated.h"

class USphereComponent;
class UStaticMeshComponent;

// Ammo box, medkit or the keycard. The server applies it on overlap; everyone sees it spin.
UCLASS()
class DAWNRUN_API ADawnRunPickup : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunPickup();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void InitType(EPickupType InType);

	// Spawns a pickup with its type set before it goes live (so a player standing there
	// cannot grab it as the default type on the first overlap).
	static ADawnRunPickup* SpawnTyped(UWorld* World, EPickupType InType, const FVector& Location);
	EPickupType GetPickupType() const { return Type; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<USphereComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(ReplicatedUsing = OnRep_Type)
	EPickupType Type = EPickupType::Ammo;

	UFUNCTION()
	void OnRep_Type();

	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

private:
	void ApplyLook();
};
