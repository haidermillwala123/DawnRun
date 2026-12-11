#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DawnRunMissionActors.generated.h"

class UStaticMeshComponent;

// M4 elevator route: a service lift placed in the map. Rises while a player stands on it,
// sinks back once it has stood empty at the top. Halfway up it tells the GameMode ("The Last Elevator").
UCLASS()
class DAWNRUN_API ADawnRunLift : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunLift();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "DawnRun")
	float Rise = 600.f;

	UPROPERTY(EditAnywhere, Category = "DawnRun")
	float Speed = 140.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Platform;

private:
	float BaseZ = 0.f;
	float EmptyTime = 0.f;
	bool bToldHalfway = false;
};

// M4 route blocker (rubble). Spawned by the server in front of the closed route.
UCLASS()
class DAWNRUN_API ADawnRunBlocker : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunBlocker();

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Mesh;
};

// Hinged door in a wall gap (placed by build_greybox.py; local Y runs along the wall). Swings open away from
// whoever comes near (players and zombies alike) and shuts once the doorway has been clear for a moment.
// Every machine runs it from pawn positions, so it needs no replication. Leaves ignore pawns and never touch
// the navmesh, so nothing gets stuck on a swinging leaf; a shut door still stops bullets and sight.
UCLASS()
class DAWNRUN_API ADawnRunDoor : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunDoor();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	// Gap width in cm; 3.5 m and wider gets a pair of leaves.
	UPROPERTY(EditAnywhere, Category = "DawnRun")
	float Width = 300.f;

	UPROPERTY(EditAnywhere, Category = "DawnRun")
	float Height = 280.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<USceneComponent> HingeA;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<USceneComponent> HingeB;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> LeafA;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> LeafB;

private:
	float Open = 0.f;    // -1..1: signed swing (sign = side it swings to)
	float Target = 0.f;
	float ClearTime = 0.f;
};

// M5 P2 steam vent: cycles on and off; burns players standing on it while on.
UCLASS()
class DAWNRUN_API ADawnRunVent : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunVent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "DawnRun")
	float Radius = 170.f;

	UPROPERTY(EditAnywhere, Category = "DawnRun")
	float DamagePerSecond = 15.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Disc;

	UPROPERTY(ReplicatedUsing = OnRep_Active)
	bool bActive = false;

	UFUNCTION()
	void OnRep_Active();

private:
	void Toggle();
	FTimerHandle ToggleTimer;
};

// M5 rescue helicopter: circles the helipad until Subject Seven dies, then lands on it.
UCLASS()
class DAWNRUN_API ADawnRunHeli : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunHeli();
	virtual void Tick(float DeltaSeconds) override;

	// Server.
	void Setup(const FVector& InPad) { Pad = InPad; }
	void Land() { bLanding = true; }
	bool HasLanded() const { return bLanded; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Rotor;

private:
	FVector Pad = FVector::ZeroVector;
	float Angle = 0.f;
	bool bLanding = false;
	bool bLanded = false;
};
