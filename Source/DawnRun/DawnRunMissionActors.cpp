#include "DawnRunMissionActors.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/Pawn.h"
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

// ---------- Door ----------

ADawnRunDoor::ADawnRunDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	HingeA = CreateDefaultSubobject<USceneComponent>(TEXT("HingeA"));
	HingeB = CreateDefaultSubobject<USceneComponent>(TEXT("HingeB"));
	HingeA->SetupAttachment(RootComponent);
	HingeB->SetupAttachment(RootComponent);
	LeafA = MakeMesh(this, TEXT("LeafA"), TEXT("/Engine/BasicShapes/Cube.Cube"));
	LeafB = MakeMesh(this, TEXT("LeafB"), TEXT("/Engine/BasicShapes/Cube.Cube"));
	LeafA->SetupAttachment(HingeA);
	LeafB->SetupAttachment(HingeB);
	for (UStaticMeshComponent* L : { LeafA.Get(), LeafB.Get() })
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetCanEverAffectNavigation(false);
		L->SetCollisionProfileName(TEXT("BlockAll"));
		L->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		L->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
}

void ADawnRunDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const bool bPair = Width >= 350.f;
	const float LeafW = (bPair ? Width * 0.5f : Width) - 6.f;  // a finger gap at the hinge and the middle
	// Hinge A at the -Y jamb, its leaf reaching +Y; hinge B at the +Y jamb reaching -Y (pairs only).
	HingeA->SetRelativeLocation(FVector(0, -Width * 0.5f, 0));
	HingeB->SetRelativeLocation(FVector(0, Width * 0.5f, 0));
	LeafA->SetRelativeScale3D(FVector(0.06f, LeafW / 100.f, Height / 100.f));
	LeafB->SetRelativeScale3D(FVector(0.06f, LeafW / 100.f, Height / 100.f));
	LeafA->SetRelativeLocation(FVector(0, LeafW * 0.5f + 3.f, Height * 0.5f));
	LeafB->SetRelativeLocation(FVector(0, -LeafW * 0.5f - 3.f, Height * 0.5f));
	LeafB->SetVisibility(bPair);
	LeafB->SetCollisionEnabled(bPair ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, bPair ? TEXT("/Game/Materials/MI_Metal.MI_Metal") : TEXT("/Game/Materials/MI_Wood.MI_Wood")))
	{
		LeafA->SetMaterial(0, M);
		LeafB->SetMaterial(0, M);
	}
}

void ADawnRunDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	constexpr float Reach = 260.f;
	const FTransform Xf = GetActorTransform();
	float NearX = 0.f;  // local X of the nearest pawn in reach
	float NearD = Reach;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		const FVector L = Xf.InverseTransformPosition(It->GetActorLocation());
		if (FMath::Abs(L.Y) > Width * 0.5f + 60.f || FMath::Abs(L.Z) > 300.f) { continue; }
		const float D = FMath::Abs(L.X);
		if (D < NearD) { NearD = D; NearX = L.X; }
	}
	const bool bSomeone = NearD < Reach;
	ClearTime = bSomeone ? 0.f : ClearTime + DeltaSeconds;
	// Pick the swing side only from shut, so a leaf never flips through someone mid-swing. Positive yaw on
	// hinge A swings its leaf to -X, so open away from a pawn on the +X side with a positive swing.
	if (bSomeone) { Target = FMath::Abs(Open) < 0.05f ? (NearX >= 0.f ? 1.f : -1.f) : FMath::Sign(Open); }
	else if (ClearTime > 1.5f) { Target = 0.f; }
	Open = FMath::FInterpConstantTo(Open, Target, DeltaSeconds, 2.5f);
	HingeA->SetRelativeRotation(FRotator(0, Open * 95.f, 0));
	HingeB->SetRelativeRotation(FRotator(0, -Open * 95.f, 0));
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
	Body = MakeMesh(this, TEXT("Body"), TEXT("/Game/Meshes/AAA/SM_AAA_EvacAirframe.SM_AAA_EvacAirframe"));
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Body->SetMobility(EComponentMobility::Movable);

	Rotor = MakeMesh(this, TEXT("Rotor"), TEXT("/Game/Meshes/AAA/SM_AAA_EvacRotor.SM_AAA_EvacRotor"));
	Rotor->SetupAttachment(Body);
	Rotor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rotor->SetCanEverAffectNavigation(false);
	Rotor->SetCastShadow(false);
	Rotor->SetMobility(EComponentMobility::Movable);
	if (Body->GetStaticMesh() && Rotor->GetStaticMesh())
	{
		// The body origin and skid height are authored around the original landing path.
		Rotor->SetRelativeLocation(FVector(0, 0, 142.f));
	}
	else
	{
		// A missing optional appearance asset never prevents extraction.
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Body->SetStaticMesh(Cube);
		Body->SetRelativeScale3D(FVector(6.f, 2.4f, 2.2f));
		Rotor->SetStaticMesh(Cube);
		Rotor->SetRelativeLocation(FVector(0, 0, 70.f));
		Rotor->SetRelativeScale3D(FVector(2.0f, 0.05f, 0.03f));
	}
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
