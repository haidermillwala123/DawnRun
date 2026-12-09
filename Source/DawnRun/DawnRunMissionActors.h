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
