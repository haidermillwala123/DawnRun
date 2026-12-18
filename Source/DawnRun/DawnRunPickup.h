#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DawnRunTypes.h"
#include "DawnRunPickup.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

// Ammo box, medkit, the keycard or the cure. The server applies it on overlap; everyone sees it spin and glow.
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

	// Short name for the HUD tag ("AMMO", "MEDKIT"...).
	const TCHAR* GetLabel() const;
	FLinearColor GetGlowColor() const;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<USphereComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Mesh;

	// Glowing disc on the floor under the pickup, so it can be spotted across a dark room.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Halo;

	// Soft coloured light that pulses with the glow.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	UPROPERTY(ReplicatedUsing = OnRep_Type)
	EPickupType Type = EPickupType::Ammo;

	UFUNCTION()
	void OnRep_Type();

	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

private:
	void ApplyLook();
	// These two visuals share the existing, replicated pickup actor and overlap trigger.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> BasicPickupMesh;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CureCoolerMesh;
	float GlowStrength = 6.f;
	float GlowLight = 2500.f;
};

// A gun lying on the ground. Walk up and press E to take it (the server checks range).
// Spawned by the GameMode at pickup spots, as mission rewards, and when a player swaps a gun out.
UCLASS()
class DAWNRUN_API ADawnRunWeaponPickup : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunWeaponPickup();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Server. Mag / Reserve < 0 = a full gun.
	static ADawnRunWeaponPickup* SpawnWeapon(UWorld* World, EWeapon InWeapon, const FVector& Location, int32 InMag = -1, int32 InReserve = -1);
	// A random gun that no hero starts with.
	static EWeapon RandomFoundWeapon();

	EWeapon GetWeapon() const { return Weapon; }
	int32 GetMag() const { return Mag; }
	int32 GetReserve() const { return Reserve; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Halo;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMID;

	UPROPERTY(ReplicatedUsing = OnRep_Weapon)
	EWeapon Weapon = EWeapon::LMG;

	UFUNCTION()
	void OnRep_Weapon();

private:
	void ApplyLook();
	// Server only: the ammo that comes with it.
	int32 Mag = -1;
	int32 Reserve = -1;
};
