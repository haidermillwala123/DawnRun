#include "DawnRunMissionActors.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	UStaticMeshComponent* MakeMesh(AActor* Owner, FName Name, const TCHAR* Path)
	{
		UStaticMeshComponent* M = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path)) { M->SetStaticMesh(Mesh); }
		return M;
	}

	void Paint(UStaticMeshComponent* M, const FLinearColor& C)
	{
		if (UMaterialInstanceDynamic* D = M ? M->CreateDynamicMaterialInstance(0) : nullptr) { D->SetVectorParameterValue(TEXT("Color"), C); }
	}
}

// ---------- Lift ----------

ADawnRunLift::ADawnRunLift()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicatingMovement(true);
	Platform = MakeMesh(this, TEXT("Platform"), TEXT("/Engine/BasicShapes/Cube.Cube"));
	RootComponent = Platform;
	Platform->SetMobility(EComponentMobility::Movable);
	// 4 m x 4 m deck, 30 cm thick. A moving deck must not rebuild the navmesh.
	Platform->SetRelativeScale3D(FVector(4.f, 4.f, 0.3f));
	Platform->SetCanEverAffectNavigation(false);
}

void ADawnRunLift::BeginPlay()
{
	Super::BeginPlay();
	BaseZ = GetActorLocation().Z;
	Paint(Platform, FLinearColor(0.35f, 0.33f, 0.28f));
}

void ADawnRunLift::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority()) { return; }

	const FVector Loc = GetActorLocation();
	bool bRider = false;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		const FVector P = It->GetActorLocation();
		if (!It->IsDead() && FMath::Abs(P.X - Loc.X) < 200.f && FMath::Abs(P.Y - Loc.Y) < 200.f && P.Z > Loc.Z && P.Z - Loc.Z < 200.f) { bRider = true; break; }
	}
	EmptyTime = bRider ? 0.f : EmptyTime + DeltaSeconds;

	const float TopZ = BaseZ + Rise;
	float Z = Loc.Z;
	if (bRider) { Z = FMath::Min(TopZ, Z + Speed * DeltaSeconds); }
	else if (EmptyTime > 4.f) { Z = FMath::Max(BaseZ, Z - Speed * DeltaSeconds); }
	if (Z != Loc.Z) { SetActorLocation(FVector(Loc.X, Loc.Y, Z)); }

	if (!bToldHalfway && Z > BaseZ + Rise * 0.5f)
	{
		bToldHalfway = true;
		if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnLiftHalfway(GetActorLocation() + FVector(0, 0, Rise * 0.5f + 200.f)); }
	}
}

// ---------- Blocker ----------

ADawnRunBlocker::ADawnRunBlocker()
{
	bReplicates = true;
	Mesh = MakeMesh(this, TEXT("Mesh"), TEXT("/Engine/BasicShapes/Cube.Cube"));
	RootComponent = Mesh;
	// 2 m deep, 6 m wide, 4 m tall: fills a corridor door.
	Mesh->SetRelativeScale3D(FVector(2.f, 6.f, 4.f));
	Mesh->SetRelativeLocation(FVector(0, 0, 200.f));
}

// ---------- Vent ----------

ADawnRunVent::ADawnRunVent()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	Disc = MakeMesh(this, TEXT("Disc"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	RootComponent = Disc;
	Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Disc->SetCanEverAffectNavigation(false);
	Disc->SetRelativeScale3D(FVector(3.4f, 3.4f, 0.04f));
}

void ADawnRunVent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunVent, bActive);
}

void ADawnRunVent::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Active();
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(ToggleTimer, this, &ADawnRunVent::Toggle, 4.f, true, FMath::FRandRange(1.f, 4.f));
	}
}

void ADawnRunVent::Toggle()
{
	bActive = !bActive;
	OnRep_Active();
}

void ADawnRunVent::OnRep_Active()
{
	Paint(Disc, bActive ? FLinearColor(1.f, 0.9f, 0.8f) * 3.f : FLinearColor(0.2f, 0.18f, 0.16f));
}

void ADawnRunVent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || !bActive) { return; }
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		const FVector D = It->GetActorLocation() - GetActorLocation();
		if (!It->IsOut() && D.Size2D() < Radius && FMath::Abs(D.Z) < 200.f)
		{
			FDamageEvent Event;
			It->TakeDamage(DamagePerSecond * DeltaSeconds, Event, nullptr, this);
		}
	}
}

// ---------- Helicopter ----------

ADawnRunHeli::ADawnRunHeli()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicatingMovement(true);
	Body = MakeMesh(this, TEXT("Body"), TEXT("/Engine/BasicShapes/Cube.Cube"));
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Body->SetRelativeScale3D(FVector(6.f, 2.4f, 2.2f));
	Rotor = MakeMesh(this, TEXT("Rotor"), TEXT("/Engine/BasicShapes/Cube.Cube"));
	Rotor->SetupAttachment(Body);
	Rotor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Child scale is relative to the body's.
	Rotor->SetRelativeLocation(FVector(0, 0, 70.f));
	Rotor->SetRelativeScale3D(FVector(2.0f, 0.05f, 0.03f));
}

void ADawnRunHeli::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Rotor->AddLocalRotation(FRotator(0.f, 1400.f * DeltaSeconds, 0.f));
	if (!HasAuthority() || bLanded) { return; }

	if (!bLanding)
	{
		Angle += DeltaSeconds * 0.25f;
		const FVector Goal = Pad + FVector(FMath::Cos(Angle) * 2500.f, FMath::Sin(Angle) * 2500.f, 2200.f);
		SetActorLocationAndRotation(FMath::VInterpTo(GetActorLocation(), Goal, DeltaSeconds, 1.5f), FRotator(0.f, FMath::RadiansToDegrees(Angle) + 90.f, 0.f));
		return;
	}
	const FVector Goal = Pad + FVector(0, 0, 130.f);
	const FVector Next = FMath::VInterpConstantTo(GetActorLocation(), Goal, DeltaSeconds, 900.f);
	SetActorLocation(Next);
	bLanded = Next.Equals(Goal, 5.f);
}
