#include "DawnRunBoss.h"

#include "DawnRunAbilityActors.h"
#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DawnRunAtmosphere.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float SlamRadius = 650.f;
	constexpr float MeleeRange = 270.f;
}

ADawnRunBoss::ADawnRunBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	WeakPoint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeakPoint"));
	WeakPoint->SetupAttachment(GetCapsuleComponent());
	WeakPoint->SetRelativeLocation(FVector(-34.f, 0.f, 25.f));
	WeakPoint->SetRelativeScale3D(FVector(0.12f, 0.42f, 0.5f));
	WeakPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeakPoint->SetCanEverAffectNavigation(false);
	if (Cube.Succeeded()) { WeakPoint->SetStaticMesh(Cube.Object); }
}

void ADawnRunBoss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunBoss, bWeakOpen);
}

void ADawnRunBoss::OnRep_WeakOpen()
{
	if (UMaterialInstanceDynamic* M = WeakPoint->CreateDynamicMaterialInstance(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), bWeakOpen ? FLinearColor(1.f, 0.55f, 0.1f) * 4.f : FLinearColor(0.08f, 0.08f, 0.09f));
	}
}

void ADawnRunBoss::Stun(float Seconds)
{
	Super::Stun(FMath::Min(Seconds, 0.8f));
}

ADawnRunCharacter* ADawnRunBoss::BossTarget() const
{
	// Subject Seven goes after the cure carrier (GAME_DESIGN section 4).
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (It->HasCure() && !It->IsOut()) { return *It; }
	}
	return PickTarget();
}

void ADawnRunBoss::Think()
{
	if (IsDead()) { return; }
	ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>();
	const float Now = GetWorld()->GetTimeSeconds();

	const float Pct = GetHealthPct();
	const uint8 NewPhase = Pct > 0.65f ? 1 : (Pct > 0.30f ? 2 : 3);
	if (NewPhase != Phase)
	{
		Phase = NewPhase;
		PhaseStart = Now;
		NextSummon = Now + 2.f;
		if (GM) { GM->OnBossPhase(Phase); }
	}
	if (GM) { GM->SetBossHealth(Pct, Phase); }

	// Weak point: open once the armor is gone (P1, P2); in P3 it opens 8 s out of every 14 s.
	const bool bOpen = Phase == 3 ? FMath::Fmod(Now - PhaseStart, 14.f) < 8.f : ArmorHealth <= 0.f;
	if (bOpen != bWeakOpen) { bWeakOpen = bOpen; OnRep_WeakOpen(); }

	Target = BossTarget();
	if (Now < StunnedUntil || !Target.IsValid()) { return; }
	const float Dist = FVector::Dist2D(Target->GetActorLocation(), GetActorLocation());

	if (Phase == 2 && Now >= NextSummon && GM)
	{
		NextSummon = Now + 30.f;
		GM->BossSummon(GetActorLocation(), 4);
	}

	bool bAnyNear = false;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		bAnyNear |= !It->IsOut() && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < SlamRadius;
	}
	if (bAnyNear && Now >= NextSlam)
	{
		// Telegraph for a second, then slam. ANVIL's wall between the boss and a player blocks it.
		NextSlam = Now + (Phase == 3 ? 8.f : 11.f);
		MulticastTelegraph(GetActorLocation(), SlamRadius, FColor(255, 60, 40));
		GetWorldTimerManager().SetTimer(SlamTimer, this, &ADawnRunBoss::Slam, 1.f, false);
		StunnedUntil = Now + 1.1f;
		return;
	}
	if (Dist > 600.f && Now >= NextCharge)
	{
		NextCharge = Now + 9.f;
		ChargeUntil = Now + 1.6f;
	}
	if (Dist < MeleeRange && Now - LastMelee >= 1.5f)
	{
		LastMelee = Now;
		HitPlayer(Target.Get(), 20.f, 500.f);
		MulticastAttack();
	}
}

void ADawnRunBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || IsDead()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();

	if (!bHomeSet && !GetCharacterMovement()->IsFalling())
	{
		Home = GetActorLocation();
		bHomeSet = true;
	}
	if (bHomeSet)
	{
		// Off the edge: more than 4 m below the roof, or falling for over 2.5 s.
		FallingSince = GetCharacterMovement()->IsFalling() ? (FallingSince < 0.f ? Now : FallingSince) : -1.f;
		if (GetActorLocation().Z < Home.Z - 400.f || (FallingSince > 0.f && Now - FallingSince > 2.5f))
		{
			GetCharacterMovement()->StopMovementImmediately();
			TeleportTo(Home, GetActorRotation(), false, true);
			FallingSince = -1.f;
			ChargeUntil = -1.f;
			StunnedUntil = Now + 1.f;   // a beat to land before it comes again
			MulticastTelegraph(Home, SlamRadius, FColor(255, 200, 120));
			return;
		}
	}
	if (!Target.IsValid()) { return; }
	if (Now < StunnedUntil) { return; }

	const FVector To = Target->GetActorLocation() - GetActorLocation();
	const bool bCharging = Now < ChargeUntil;
	GetCharacterMovement()->MaxWalkSpeed = bCharging ? 900.f : (Phase == 3 ? 380.f : 260.f);
	if (To.Size2D() > MeleeRange * 0.7f) { AddMovementInput(To.GetSafeNormal2D()); }
	if (bCharging && To.Size2D() < MeleeRange)
	{
		ChargeUntil = -1.f;
		HitPlayer(Target.Get(), 30.f, 1200.f);
	}
}

void ADawnRunBoss::HitPlayer(ADawnRunCharacter* P, float Damage, float Push)
{
	if (!P || P->IsOut()) { return; }
	const ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>();
	FDamageEvent Event;
	P->TakeDamage(Damage * (GM ? GM->GetZombieDamageScale() : 1.f), Event, GetController(), this);
	P->LaunchCharacter((P->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * Push + FVector(0, 0, 350.f), true, true);
}

void ADawnRunBoss::Slam()
{
	if (IsDead()) { return; }
	const FVector Me = GetActorLocation();
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || FVector::Dist2D(It->GetActorLocation(), Me) > SlamRadius) { continue; }
		bool bBlocked = false;
		for (TActorIterator<ADawnRunShield> S(GetWorld()); S && !bBlocked; ++S)
		{
			const FVector P = It->GetActorLocation();
			bBlocked = FMath::LineBoxIntersection(S->GetComponentsBoundingBox(), Me, P, P - Me);
		}
		if (!bBlocked) { HitPlayer(*It, 30.f, 900.f); }
	}
	MulticastTelegraph(Me, SlamRadius, FColor(255, 200, 120));
}

float ADawnRunBoss::DamageScale(bool bRadial, bool bHeadshot, bool bBack, AController* Instigator)
{
	// P1 armor plates: CINDER's bombs and any shotgun (ANVIL's, or an auto shotgun found on the ground) chip them off.
	const ADawnRunCharacter* Shooter = Instigator ? Cast<ADawnRunCharacter>(Instigator->GetPawn()) : nullptr;
	const bool bBreaker = bRadial || (Shooter && IsShotgun(Shooter->GetWeapon()));
	if (Phase == 1 && ArmorHealth > 0.f && bBreaker)
	{
		ArmorHealth -= bRadial ? 150.f : 14.f;
		if (ArmorHealth <= 0.f)
		{
			if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnBossArmorBroken(); }
		}
	}
	if (bRadial) { return 1.f; }
	if (bBack && bWeakOpen) { return 3.f; }
	return 0.25f;
}

void ADawnRunBoss::MulticastTelegraph_Implementation(FVector_NetQuantize Where, float Radius, FColor Color)
{
	const FVector Floor = FVector(Where) + FVector(0, 0, -150.f);
	// Red is the warning (a flickering ring that holds where the slam will land); pale is the impact itself.
	if (Color.G < 150)
	{
		DawnRunFeel::Ring(GetWorld(), Floor, Radius, Color, 1.f, true);
		return;
	}
	DawnRunFeel::Ring(GetWorld(), Floor, Radius, Color, 0.5f, false);
	for (int32 i = 0; i < 8; ++i)
	{
		const FVector Dir = FMath::VRand().GetSafeNormal2D();
		DawnRunFeel::DustPuff(GetWorld(), Floor + Dir * Radius * 0.3f + FVector(0, 0, 40.f), FMath::FRandRange(160.f, 280.f), Dir * FMath::FRandRange(300.f, 600.f));
	}
	if (GetNetMode() == NM_DedicatedServer) { return; }
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (ADawnRunCharacter* Me = Cast<ADawnRunCharacter>(PC->GetPawn()))
		{
			const float D = FVector::Dist2D(Me->GetActorLocation(), Floor);
			Me->AddShake(FMath::GetMappedRangeValueClamped(FVector2D(Radius, Radius * 3.f), FVector2D(1.f, 0.f), D));
		}
	}
}
