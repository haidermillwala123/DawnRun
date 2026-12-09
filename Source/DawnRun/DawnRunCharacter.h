#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DawnRunCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

// First-person player: move, look, hitscan fire, downed state and teammate revive.
// Server-authoritative: clients only send fire/revive requests.
UCLASS()
class DAWNRUN_API ADawnRunCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ADawnRunCharacter();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void NotifyControllerChanged() override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	bool IsDowned() const { return bDowned; }
	float GetReviveProgress() const { return ReviveProgress; }

	// Nearest downed teammate within revive range, or null. Safe to call on any machine.
	ADawnRunCharacter* FindReviveTarget() const;

	int32 GetAmmoInMag() const { return AmmoInMag; }
	int32 GetAmmoReserve() const { return AmmoReserve; }
	bool IsReloading() const { return bReloading; }
	float GetLastHitMarkerTime() const { return LastHitMarkerTime; }
	bool WasLastHitKill() const { return bLastHitKill; }
	float GetLastDamagedTime() const { return LastDamagedTime; }

	// Server: pickups. Return false when the player is already full.
	bool AddReserveAmmo(int32 Amount);
	bool Heal(float Amount);

	// Dev auto-run only: full health, not downed.
	void SetHealthForDev() { SetDowned(false); Health = MaxHealth; }
	// Dev auto-shoot only: fire (or reload) at a world point through the real server path.
	void DevShootAt(const FVector& Target);

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	float WeaponDamage = 25.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	float FireInterval = 0.12f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	float WeaponRange = 10000.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	int32 MagSize = 30;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	int32 MaxReserve = 240;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	float ReloadSeconds = 1.6f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Revive")
	float ReviveRange = 200.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Revive")
	float ReviveSeconds = 3.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Revive")
	float ReviveHealth = 30.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UCameraComponent> Camera;

	// Seen by other players only.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	// Seen by the owning player only.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> GunMesh;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_Downed)
	bool bDowned = false;

	UPROPERTY(Replicated)
	float ReviveProgress = 0.f;

	UPROPERTY(Replicated)
	int32 AmmoInMag = 30;

	UPROPERTY(Replicated)
	int32 AmmoReserve = 120;

	UPROPERTY(Replicated)
	bool bReloading = false;

	UFUNCTION()
	void OnRep_Health();

	UFUNCTION()
	void OnRep_Downed();

	// Input
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void FirePressed();
	void FireReleased();
	void FireOnce();
	void ReloadPressed();
	void InteractPressed();
	void InteractReleased();

	UFUNCTION(Server, Reliable)
	void ServerFire(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFireFX(FVector_NetQuantize Start, FVector_NetQuantize End, bool bHitCharacter);

	UFUNCTION(Server, Reliable)
	void ServerReload();

	UFUNCTION(Client, Unreliable)
	void ClientConfirmHit(bool bKill);

	UFUNCTION(Server, Reliable)
	void ServerStartRevive();

	UFUNCTION(Server, Reliable)
	void ServerStopRevive();

private:
	void BuildInput();
	void DrawShot(const FVector& Start, const FVector& End, bool bHitCharacter) const;
	void SetDowned(bool bNewDowned);
	void TickRevive();
	void CancelRevive();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FireAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ReloadAction;

	void FinishReload();
	FTimerHandle AutoFireTimer;
	FTimerHandle ReloadTimer;
	float LastHitMarkerTime = -100.f;
	bool bLastHitKill = false;
	float LastDamagedTime = -100.f;
	float LastSeenHealth = 100.f;

	TWeakObjectPtr<ADawnRunCharacter> ReviveTarget;
	FTimerHandle ReviveTimer;
	float LastFireTime = -1000.f;
	float DefaultWalkSpeed = 600.f;
};
