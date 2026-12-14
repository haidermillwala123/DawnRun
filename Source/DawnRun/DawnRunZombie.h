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
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	// Server: call right after spawning (or, better, between SpawnActorDeferred and FinishSpawning,
	// so the spawn collision check already sees the type's real size).
	void InitType(EZombieType InType);
	// The body scale of a type (Brutes and the boss are bigger). The capsule is 36 x 90 cm before scaling.
	static float ScaleFor(EZombieType InType);
	// Server: override the type's health (Subject Seven scales with difficulty).
	void SetMaxHealth(float NewMax) { MaxHealth = NewMax; Health = NewMax; }

	bool IsDead() const { return bDead; }
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }
	float GetHealthPct() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	EZombieType GetZombieType() const { return Type; }

	// Server: stunned zombies stand still and do not attack.
	virtual void Stun(float Seconds);
	// Server: KITE's scan. Marked zombies take +50% damage and show through walls.
	void Mark(float Seconds);
	// Server: shove finisher, an instant kill.
	void Finish(AController* Killer, const FVector& Direction);

	// Server time until which this zombie is marked (any machine can compare to GameState server time).
	UPROPERTY(Replicated)
	float MarkedUntil = -1.f;

	// M2 version B: this Brute is Dorsey and drops the keycard when killed (server only).
	bool bDropsKeycard = false;

protected:
	// Server brain, every 0.25 s.
	virtual void Think();
	// Damage multiplier for one hit. bBack = the shot came from behind.
	virtual float DamageScale(bool bRadial, bool bHeadshot, bool bBack, AController* Instigator);
	ADawnRunCharacter* PickTarget() const;
	// True when nothing solid (walls, doors, rubble, a shield wall) stands between this zombie and Target.
	// Without it, a zombie pressed against the other side of a 30 cm wall hit players through it.
	bool CanReach(const AActor* Target) const;
	// Server: remove a zombie that is stuck or fell out of the level, without counting a kill.
	void Recycle(const TCHAR* Why);
	void Die(AController* Killer, const FVector& HitDir, bool bHeadshot);
	float ZombieDamageScale() const;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	// The animated body (shamble, reach, lunge, fall apart). BodyMesh/HeadMesh stay hidden behind it.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<class UDawnRunPuppet> Puppet;

	UPROPERTY(ReplicatedUsing = OnRep_Type)
	EZombieType Type = EZombieType::Walker;

	// Real body (ZombieMale_AAB, not in git; the puppet shows if the pack is missing). Bit 0 = open shirt,
	// bit 1 = torn trousers. Picked by the server so every client dresses the zombie the same way.
	UPROPERTY(ReplicatedUsing = OnRep_Type)
	uint8 BodyVariant = 0;
	// Client-side animation: loops idle/walk/run by speed, plays attack/scream once (single node, no AnimBP).
	bool bSkeletal = false;
	// UPROPERTY keeps the loaded clips alive; a raw pointer let GC free them mid-run (crash in PlayAnimation).
	UPROPERTY(Transient)
	TObjectPtr<class UAnimSequenceBase> AnimLoops[3];
	UPROPERTY(Transient)
	TArray<TObjectPtr<class USkeletalMeshComponent>> Clothes;
	class UAnimSequenceBase* PlayingLoop = nullptr;
	float AttackAnimUntil = 0.f;
	bool ApplySkeletalBody();
	void ApplySkinLook();
	void TickBodyAnim();
	void PlayOneShot(class UAnimSequenceBase* Anim, float Rate, float MaxSeconds);

	UFUNCTION()
	void OnRep_Type();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastDie(FVector_NetQuantizeNormal HitDirection, bool bHeadshot);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastAttack();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastScream();

	// Brute charge wind-up: it stops, roars and its back glows hot for 0.6 s before it charges.
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastChargeWindup();

	// Brute armor (front plates, shoulder pads) and the glowing weak spot on its back, made when the type
	// becomes Brute so other zombies carry no extra components.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ArmorParts;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> BackSpot;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> BackSpotMID;

	void BuildBruteArmor();

	// Footsteps (cosmetic, every machine): distance walked since the last step.
	float StrideDistance = 0.f;
	FVector LastFootPos = FVector::ZeroVector;
	float WindupGlowUntil = -1.f;
	void TickFootsteps(float DeltaSeconds);

	// Client-side voice: idle moans on a timer, and one roar when a Brute or the boss shows up.
	FTimerHandle MoanTimer;
	bool bRoared = false;
	void Moan();

	void ApplyLook();

	// Grabber: the player it holds, when it grabbed them, and when it may grab again (server only).
	TWeakObjectPtr<class ADawnRunCharacter> Pinned;
	float PinStart = 0.f;
	float NextPinTime = 0.f;
	void ReleasePin(float Cooldown);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
public:
	bool IsPinning() const { return Pinned.IsValid(); }
protected:

	FTimerHandle ThinkTimer;
	float Health = 75.f;
	float MaxHealth = 75.f;
	float StunnedUntil = -1.f;
	bool bLastHitHeadshot = false;
	float AttackDamage = 10.f;
	float AttackInterval = 1.2f;
	float LastAttackTime = -100.f;
	bool bDead = false;
	bool bScreamed = false;
	float NextChargeTime = 0.f;
	float ChargeStart = -100.f;
	float BaseSpeed = 170.f;
	// Stuck check: closest it has got to its target, and when it last got closer.
	float ClosestDist = TNumericLimits<float>::Max();
	float LastProgressTime = 0.f;
	FVector ProgressPos = FVector::ZeroVector;
};
