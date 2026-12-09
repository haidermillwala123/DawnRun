#include "DawnRunZombie.h"

#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

int32 GDawnRunFailedMoves = 0;

namespace
{
	// Walker dies to 3 body shots or 1 headshot; Runner to 2 body shots (GAME_DESIGN 4a).
	struct FZombieStats { float Health; float Speed; float Damage; float Interval; FLinearColor Body; float Scale; };
	FZombieStats StatsFor(EZombieType T)
	{
		switch (T)
		{
		case EZombieType::Runner:   return { 50.f, 470.f, 7.f, 0.9f, FLinearColor(0.20f, 0.08f, 0.06f), 0.92f };
		case EZombieType::Screamer: return { 60.f, 260.f, 5.f, 1.2f, FLinearColor(0.35f, 0.30f, 0.12f), 1.0f };
		default:                    return { 75.f, 170.f, 10.f, 1.3f, FLinearColor(0.12f, 0.16f, 0.11f), 1.0f };
		}
	}
	constexpr float HeadshotMultiplier = 3.f;
	constexpr float AttackRange = 170.f;
	constexpr float ScreamRange = 2000.f;
}

ADawnRunZombie::ADawnRunZombie()
{
	GetCapsuleComponent()->InitCapsuleSize(36.f, 90.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);
	GetCharacterMovement()->MaxWalkSpeed = 170.f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(GetCapsuleComponent());
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -15.f));
	BodyMesh->SetRelativeScale3D(FVector(0.62f, 0.5f, 1.5f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Tumbling corpse pieces must not keep rebuilding the dynamic navmesh.
	BodyMesh->SetCanEverAffectNavigation(false);
	if (Cylinder.Succeeded()) { BodyMesh->SetStaticMesh(Cylinder.Object); }

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(GetCapsuleComponent());
	HeadMesh->SetRelativeLocation(FVector(8.f, 0.f, 72.f));
	HeadMesh->SetRelativeScale3D(FVector(0.32f));
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadMesh->SetCanEverAffectNavigation(false);
	if (Sphere.Succeeded()) { HeadMesh->SetStaticMesh(Sphere.Object); }
}

void ADawnRunZombie::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunZombie, Type);
	DOREPLIFETIME(ADawnRunZombie, MarkedUntil);
}

void ADawnRunZombie::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	if (HasAuthority())
	{
		// Stagger brains so 30 zombies don't all think on the same frame.
		GetWorldTimerManager().SetTimer(ThinkTimer, this, &ADawnRunZombie::Think, 0.25f, true, FMath::FRand() * 0.25f);
	}
}

void ADawnRunZombie::InitType(EZombieType InType)
{
	Type = InType;
	const FZombieStats S = StatsFor(Type);
	Health = S.Health;
	MaxHealth = S.Health;
	AttackDamage = S.Damage;
	AttackInterval = S.Interval;
	GetCharacterMovement()->MaxWalkSpeed = S.Speed * FMath::FRandRange(0.9f, 1.1f);
	ApplyLook();
}

void ADawnRunZombie::OnRep_Type() { ApplyLook(); }

void ADawnRunZombie::ApplyLook()
{
	const FZombieStats S = StatsFor(Type);
	if (UMaterialInstanceDynamic* M = BodyMesh->CreateDynamicMaterialInstance(0)) { M->SetVectorParameterValue(TEXT("Color"), S.Body); }
	if (UMaterialInstanceDynamic* M = HeadMesh->CreateDynamicMaterialInstance(0)) { M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.45f, 0.42f, 0.36f)); }
	SetActorScale3D(FVector(S.Scale));
}

ADawnRunCharacter* ADawnRunZombie::PickTarget() const
{
	ADawnRunCharacter* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->GetController() || It->IsDead()) { continue; }
		// Standing players first; downed ones only if nobody is standing. Runners hunt the cure carrier.
		float Score = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) + (It->IsDowned() ? 1e12f : 0.f);
		if (Type == EZombieType::Runner && It->HasCure()) { Score *= 0.25f; }
		if (Score < BestScore) { BestScore = Score; Best = *It; }
	}
	return Best;
}

void ADawnRunZombie::Think()
{
	if (bDead) { return; }
	if (GetWorld()->GetTimeSeconds() < StunnedUntil) { return; }
	ADawnRunCharacter* Target = PickTarget();
	AAIController* AI = Cast<AAIController>(GetController());
	if (!Target || !AI) { return; }

	const float Dist = FVector::Dist(Target->GetActorLocation(), GetActorLocation());

	if (Type == EZombieType::Screamer && !bScreamed && Dist < ScreamRange)
	{
		bScreamed = true;
		if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnScream(this); }
	}

	if (Dist <= AttackRange)
	{
		AI->StopMovement();
		const float Now = GetWorld()->GetTimeSeconds();
		if (Now - LastAttackTime >= AttackInterval && !Target->IsDowned())
		{
			LastAttackTime = Now;
			FDamageEvent Event;
			Target->TakeDamage(AttackDamage, Event, AI, this);
			MulticastAttack();
		}
		return;
	}
	const EPathFollowingRequestResult::Type R = AI->MoveToActor(Target, AttackRange * 0.6f, true, true, true);
	if (R == EPathFollowingRequestResult::Failed) { ++GDawnRunFailedMoves; }
}

float ADawnRunZombie::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDead) { return 0.f; }

	// Radial damage (sticky bomb) gets its falloff from the engine.
	if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		DamageAmount = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	}

	bool bHeadshot = false;
	FVector HitDir = GetActorForwardVector() * -1.f;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		const float HeadZ = GetActorLocation().Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 30.f * GetActorScale3D().Z;
		bHeadshot = Point.HitInfo.ImpactPoint.Z >= HeadZ;
		HitDir = Point.ShotDirection;
	}

	const bool bMarked = MarkedUntil > GetWorld()->GetTimeSeconds();
	const float Applied = DamageAmount * (bHeadshot ? HeadshotMultiplier : 1.f) * (bMarked ? 1.5f : 1.f);
	Health -= Applied;
	bLastHitHeadshot = bHeadshot;

	if (Health <= 0.f)
	{
		UE_LOG(LogTemp, Log, TEXT("DawnRun zombie killed by %s (causer %s, instigator %s, %.0f dmg)"),
			*GetNameSafe(DamageEvent.DamageTypeClass), *GetNameSafe(DamageCauser), *GetNameSafe(EventInstigator), Applied);
		Die(EventInstigator, HitDir, bHeadshot);
	}
	return Applied;
}

void ADawnRunZombie::Die(AController* Killer, const FVector& HitDir, bool bHeadshot)
{
	if (bDead) { return; }
	bDead = true;
	Health = 0.f;
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	if (AAIController* AI = Cast<AAIController>(GetController())) { AI->StopMovement(); }
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->DisableMovement();
	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnZombieKilled(this, Killer, bHeadshot); }
	MulticastDie(HitDir, bHeadshot);
	SetLifeSpan(6.f);
}

void ADawnRunZombie::Stun(float Seconds)
{
	if (bDead) { return; }
	StunnedUntil = FMath::Max(StunnedUntil, GetWorld()->GetTimeSeconds() + Seconds);
	if (AAIController* AI = Cast<AAIController>(GetController())) { AI->StopMovement(); }
}

void ADawnRunZombie::Mark(float Seconds)
{
	if (!bDead) { MarkedUntil = GetWorld()->GetTimeSeconds() + Seconds; }
}

void ADawnRunZombie::Finish(AController* Killer, const FVector& Direction)
{
	bLastHitHeadshot = false;
	Die(Killer, Direction, false);
}

void ADawnRunZombie::MulticastDie_Implementation(FVector_NetQuantizeNormal HitDirection, bool bHeadshot)
{
	// shortcut: physics-tumbling stand-in pieces as the ragdoll; real skeletal ragdolls (cap 6-8) arrive with the Mixamo zombies
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (UStaticMeshComponent* Piece : { BodyMesh.Get(), HeadMesh.Get() })
	{
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Piece->SetSimulatePhysics(true);
	}
	const FVector Dir = FVector(HitDirection);
	BodyMesh->AddImpulse(Dir * 300.f + FVector(0, 0, 80.f), NAME_None, true);
	// Limb pop: a headshot sends the head flying.
	HeadMesh->AddImpulse(Dir * (bHeadshot ? 900.f : 200.f) + FVector(0, 0, bHeadshot ? 500.f : 100.f), NAME_None, true);
}

void ADawnRunZombie::MulticastAttack_Implementation()
{
	// Lunge the head forward so a hit reads even without animation.
	HeadMesh->SetRelativeLocation(FVector(28.f, 0.f, 66.f));
	FTimerHandle Reset;
	GetWorldTimerManager().SetTimer(Reset, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!bDead && HeadMesh) { HeadMesh->SetRelativeLocation(FVector(8.f, 0.f, 72.f)); }
	}), 0.2f, false);
}
