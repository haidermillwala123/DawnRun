#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DawnRunTypes.h"
#include "DawnRunCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UInputAction;
class UInputMappingContext;
class ADawnRunBomb;
struct FInputActionValue;

// A floating damage number on the shooter's screen (Fortnite/Valorant style), and a hit taken from a direction.
struct FDawnRunDamagePop { FVector Where; int32 Amount; bool bHead; bool bKill; float Time; };
struct FDawnRunHurt { FVector From; float Time; };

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
	bool IsDead() const { return bDead; }
	bool IsOut() const { return bDowned || bDead; }
	// A Grabber holds this player: no moving, shooting or abilities until a teammate frees them.
	bool IsPinned() const { return PinnedBy != nullptr; }
	void SetPinnedBy(class ADawnRunZombie* Zombie); // server only
	// Player ping (Z or middle mouse): where, server time, and whether it marked a zombie.
	FVector GetPingSpot() const { return PingSpot; }
	float GetPingTime() const { return PingAt; }
	bool IsPingOnZombie() const { return bPingZombie; }
	// Ultimate charge 0..1 (owner only). Kills add 4%, revives 15%.
	float GetUltCharge() const { return UltCharge; }
	void AddUltCharge(float Amount) { if (HasAuthority()) { UltCharge = FMath::Min(1.f, UltCharge + Amount); } }
	void DevFireUlt();
	EHero GetHero() const { return Hero; }
	const FHeroInfo& GetHeroInfo() const { return ::GetHeroInfo(Hero); }
	bool HasCure() const { return bHasCure; }
	float GetAbilityReadyTime() const { return AbilityReadyTime; }
	float GetCurePulseReadyTime() const { return CurePulseReadyTime; }
	float GetBleedOutTime() const { return BleedOutTime; }
	float GetRespawnTime() const { return RespawnTime; }
	float GetShoveCharges() const { return ShoveCharges; }
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }
	bool IsSolAuraActive() const;
	// Holding F with nobody to revive (the M3 power switch).
	bool IsInteracting() const { return bInteracting; }

	// Server.
	void SetHero(EHero NewHero);

	// Local camera shake (stomps, slams, blasts). 1 = a big hit; it decays by itself.
	void AddShake(float Amount) { ShakeAmount = FMath::Clamp(ShakeAmount + Amount, 0.f, 1.5f); }
	bool IsSprinting() const { return bSprinting; }
	void SetHasCure(bool bNew);
	void Respawn(const FVector& Where);
	void ReduceCooldowns(float Seconds) { AbilityReadyTime -= Seconds; CurePulseReadyTime -= Seconds; }
	float GetReviveProgress() const { return ReviveProgress; }

	// Nearest downed teammate within revive range, or null. Safe to call on any machine.
	ADawnRunCharacter* FindReviveTarget() const;

	int32 GetAmmoInMag() const { return AmmoInMag; }
	int32 GetAmmoReserve() const { return AmmoReserve; }

	// Weapons: two slots. Slot 0 starts with the hero's gun; guns found on the ground fill slot 1
	// (or replace the gun in your hands when both slots are full). 1 / 2 / mouse wheel switch, E picks up.
	EWeapon GetWeapon() const { return Weapon; }
	const FWeaponInfo& GetWeaponInfo() const { return ::GetWeaponInfo(Weapon); }
	// The gun in the slot you are not holding (owner only), or None.
	EWeapon GetOtherWeapon() const { return OtherWeapon; }
	int32 GetOtherMag() const { return StashMag; }
	int32 GetOtherReserve() const { return StashReserve; }
	uint8 GetActiveSlot() const { return ActiveSlot; }
	// Slot 3: the knife. Always carried, never runs dry. 3 selects it, the wheel cycles gun 1 -> gun 2 -> knife.
	bool IsKnifeOut() const { return bKnifeOut; }
	// Local time the knife can swing again (owner only), for the HUD.
	float GetKnifeReadyTime() const { return KnifeReadyLocal; }
	// Nearest gun on the ground within reach, or null. Safe to call on any machine.
	class ADawnRunWeaponPickup* FindWeaponPickup() const;
	// Server: put a gun in the player's hands (merges ammo if they already carry that gun).
	void GiveWeapon(EWeapon NewWeapon, int32 Mag, int32 Reserve);
	bool IsReloading() const { return bReloading; }
	float GetLastHitMarkerTime() const { return LastHitMarkerTime; }
	bool WasLastHitKill() const { return bLastHitKill; }
	float GetLastDamagedTime() const { return LastDamagedTime; }

	// Server: pickups. Return false when the player is already full.
	bool AddReserveAmmo(int32 Mags);
	bool Heal(float Amount);

	// Dev auto-run only: full health, not downed.
	void SetHealthForDev() { bDead = false; SetDowned(false); Health = MaxHealth; }
	// Dev auto-shoot only: fire (or reload) at a world point through the real server path.
	void DevShootAt(const FVector& Target);
	// Dev auto-run only: press ability, shove, and (carrier) pulse then pass, through the server paths.
	void DevExercise();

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

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Combat")
	float WeaponPickupRange = 220.f;

	// Knife: kills a Walker in two body stabs or one to the head, but only from inside its own reach (170).
	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Knife")
	float KnifeDamage = 45.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Knife")
	float KnifeRange = 165.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Knife")
	float KnifeCooldown = 0.55f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Revive")
	float ReviveRange = 200.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Revive")
	float ReviveSeconds = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Revive")
	float BleedOutSeconds = 30.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Shove")
	float ShoveRange = 260.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Cure")
	float CurePulseRadius = 800.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Cure")
	float CurePulseCooldown = 25.f;

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun|Revive")
	float ReviveHealth = 30.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UCameraComponent> Camera;

	// Seen by other players only.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> CarriedCure;

	// Seen by the owning player only.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> GunMesh;

	// Weapon flashlight. Everyone sees everyone's beam; only your own casts shadows (M4 budget).
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<class USpotLightComponent> Flashlight;

	// First-person gun model with procedural sway, recoil, reload and sprint animation (owner only).
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<class UDawnRunGunRig> GunRig;

	// Third-person body for everyone else: animated parts in place of the old cylinder.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<class UDawnRunPuppet> Puppet;
	bool bWasReloading = false;

	// Muzzle flash: a point light that pops for one frame-ish per shot.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<class UPointLightComponent> MuzzleLight;
	FTimerHandle MuzzleTimer;

	// Night ambience bed for the local player.
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> AmbienceLoop;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastBoom(FVector_NetQuantize Where);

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

	UPROPERTY(ReplicatedUsing = OnRep_Hero)
	EHero Hero = EHero::Cinder;

	// The gun in hands (everyone sees it), the other slot and its ammo (owner only).
	UPROPERTY(ReplicatedUsing = OnRep_Weapon)
	EWeapon Weapon = EWeapon::AssaultRifle;

	UPROPERTY(Replicated)
	EWeapon OtherWeapon = EWeapon::None;

	// Shift: sprint (forward only, 1.45x speed). Everyone sees it, so sprinting steps sound heavier.
	UPROPERTY(Replicated)
	bool bSprinting = false;
	bool bWantsSprint = false;

	UFUNCTION(Server, Reliable)
	void ServerSetSprint(bool bWants);

	void SprintPressed();
	void SprintReleased();

	UPROPERTY(Replicated)
	int32 StashMag = 0;

	UPROPERTY(Replicated)
	int32 StashReserve = 0;

	UPROPERTY(Replicated)
	uint8 ActiveSlot = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Weapon)
	bool bKnifeOut = false;
	float KnifeReadyLocal = 0.f;
	float KnifeReadyServer = 0.f;
	void SelectKnife();
	void PickSlot(uint8 Slot);
	void KnifeSwing();
	// Out of ammo in both guns: hand the player the knife instead of clicking an empty gun.
	void SwitchFromEmptyGun();
	UFUNCTION(Server, Reliable)
	void ServerSetKnife(bool bOut);
	UFUNCTION(Server, Reliable)
	void ServerKnife(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction);

	UFUNCTION()
	void OnRep_Weapon();

	UPROPERTY(ReplicatedUsing = OnRep_Downed)
	bool bDead = false;

	UPROPERTY(ReplicatedUsing = OnRep_HasCure)
	bool bHasCure = false;

	UFUNCTION()
	void OnRep_HasCure();

	// All times below are server world time (GameState::GetServerWorldTimeSeconds on clients).
	UPROPERTY(Replicated)
	float AbilityReadyTime = 0.f;

	UPROPERTY(Replicated)
	float CurePulseReadyTime = 0.f;

	UPROPERTY(Replicated)
	float SolAuraUntil = -1.f;

	UPROPERTY(Replicated)
	float BleedOutTime = 0.f;

	UPROPERTY(Replicated)
	float RespawnTime = 0.f;

	UPROPERTY(Replicated)
	float ShoveCharges = 3.f;

	UPROPERTY(Replicated)
	TObjectPtr<class ADawnRunZombie> PinnedBy;

	UPROPERTY(Replicated)
	float UltCharge = 0.f;

	void UltPressed();
	UFUNCTION(Server, Reliable)
	void ServerUlt();
	void Airstrike(FVector Where);

	UPROPERTY(Replicated)
	FVector_NetQuantize PingSpot = FVector::ZeroVector;

	UPROPERTY(Replicated)
	float PingAt = -100.f;

	UPROPERTY(Replicated)
	bool bPingZombie = false;

	void PingPressed();
	UFUNCTION(Server, Reliable)
	void ServerPing(FVector_NetQuantize Where, bool bZombie);

	UFUNCTION()
	void OnRep_Hero();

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
	void AbilityPressed();
	void ShovePressed();
	void CurePulsePressed();
	void PassCurePressed();
	void SelectSlot1();
	void SelectSlot2();
	void CycleWeapon();
	void PickupPressed();

	UFUNCTION(Server, Reliable)
	void ServerSelectSlot(uint8 Slot);

	UFUNCTION(Server, Reliable)
	void ServerPickupWeapon();

	UFUNCTION(Server, Reliable)
	void ServerAbility();

	UFUNCTION(Server, Reliable)
	void ServerShove();

	UFUNCTION(Server, Reliable)
	void ServerCurePulse();

	UFUNCTION(Server, Reliable)
	void ServerPassCure();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastRing(FVector_NetQuantize Where, float Radius, FColor Color);

	UFUNCTION(Server, Reliable)
	void ServerFire(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFireFX(FVector_NetQuantize Start, FVector_NetQuantize End, bool bHitCharacter);

	UFUNCTION(Server, Reliable)
	void ServerReload();

	UFUNCTION(Client, Unreliable)
	void ClientConfirmHit(bool bKill, bool bHeadshot);

	// Shooter: the damage one shot did to one zombie (pellets added up), shown as a number where it hit.
	UFUNCTION(Client, Unreliable)
	void ClientDamageNumber(FVector_NetQuantize Where, int32 Amount, bool bHead, bool bKill);

	// Victim: where the hit came from, for the red direction marker around the crosshair.
	UFUNCTION(Client, Unreliable)
	void ClientHurtFrom(FVector_NetQuantize From);
public:
	const TArray<FDawnRunDamagePop>& GetDamagePops() const { return DamagePops; }
	const TArray<FDawnRunHurt>& GetHurts() const { return Hurts; }
protected:
	TArray<FDawnRunDamagePop> DamagePops;
	TArray<FDawnRunHurt> Hurts;

	UFUNCTION(Server, Reliable)
	void ServerStartRevive();

	UFUNCTION(Server, Reliable)
	void ServerStopRevive();

	// Cutscenes: vote to skip (Enter). A cutscene this player has seen before votes by itself.
	UFUNCTION(Server, Reliable)
	void ServerVoteSkip();

	// H: ask Dr. Vale for help with the current objective (team cooldown).
	UFUNCTION(Server, Reliable)
	void ServerAskVale(const FString& Question);

	void SkipPressed();
	void AskValePressed();
	void MissionMapPressed();

private:
	void BuildInput();
	void DrawShot(const FVector& Start, const FVector& End, bool bHitCharacter);
	void SetDowned(bool bNewDowned);
	void TickRevive();
	void CancelRevive();
	void BleedOut();
	void ApplyHeroLook();
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;
	float ServerNow() const;

	// Game feel (every machine for steps, owner for the camera): sprint speed, footsteps by surface,
	// head bob, sprint FOV, camera shake, dust kicked up by sprinting and landing.
	void TickFeel(float DeltaSeconds);
	void UpdateSprint();
	float StepDistance = 0.f;
	bool bLeftFoot = false;
	float BobAmount = 0.f;
	float ShakeAmount = 0.f;
	float FallSpeed = 0.f;
	FVector LastFeelPos = FVector::ZeroVector;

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
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AbilityAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ShoveAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CurePulseAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PassCureAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SkipAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AskAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MissionMapAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PingAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> UltAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Slot1Action;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Slot2Action;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> Slot3Action;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CycleAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PickupAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SprintAction;

	// Server: the stats of the gun in hands (fire rate, range, mag, reserve cap).
	void ApplyWeaponStats();
	void DrawGunLook();
	// Server fire-rate guard: a small bucket of shots so network jitter that bunches packets
	// does not throw away real shots (it used to: the tracer showed, the zombie took nothing).
	float ShotCredit = 2.f;
	float ShotCreditTime = 0.f;
	bool bInteracting = false;
	int32 DownCount = 0;
	FName LastCutsceneSeen;

	TWeakObjectPtr<ADawnRunBomb> ActiveBomb;
	FTimerHandle BleedTimer;
	bool bLastHitHeadshot = false;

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
