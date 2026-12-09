#include "DawnRunPickup.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ADawnRunPickup::ADawnRunPickup()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->InitSphereRadius(90.f);
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	RootComponent = Trigger;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Trigger);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetRelativeScale3D(FVector(0.35f, 0.25f, 0.2f));
	if (Cube.Succeeded()) { Mesh->SetStaticMesh(Cube.Object); }
}

void ADawnRunPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunPickup, Type);
}

void ADawnRunPickup::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	if (HasAuthority()) { Trigger->OnComponentBeginOverlap.AddDynamic(this, &ADawnRunPickup::OnOverlap); }
}

void ADawnRunPickup::InitType(EPickupType InType) { Type = InType; ApplyLook(); }

ADawnRunPickup* ADawnRunPickup::SpawnTyped(UWorld* World, EPickupType InType, const FVector& Location)
{
	ADawnRunPickup* P = World->SpawnActorDeferred<ADawnRunPickup>(ADawnRunPickup::StaticClass(), FTransform(Location));
	if (!P) { return nullptr; }
	P->Type = InType;
	P->FinishSpawning(FTransform(Location));
	return P;
}
void ADawnRunPickup::OnRep_Type() { ApplyLook(); }

void ADawnRunPickup::ApplyLook()
{
	FLinearColor Color(0.9f, 0.6f, 0.15f);                          // ammo: amber
	if (Type == EPickupType::Medkit) { Color = FLinearColor(0.1f, 0.8f, 0.35f); }
	if (Type == EPickupType::Cure) { Color = FLinearColor(0.5f, 0.95f, 1.f); Mesh->SetRelativeScale3D(FVector(0.45f, 0.3f, 0.35f)); }
	if (Type == EPickupType::Keycard) { Color = FLinearColor(0.2f, 0.55f, 1.f); Mesh->SetRelativeScale3D(FVector(0.3f, 0.02f, 0.2f)); }
	if (UMaterialInstanceDynamic* M = Mesh->CreateDynamicMaterialInstance(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

void ADawnRunPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Mesh->AddLocalRotation(FRotator(0.f, 90.f * DeltaSeconds, 0.f));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 10.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 3.f)));

	// Begin-overlap only fires on entry: also catch players already standing here
	// (a medkit you were too healthy for, or a cure dropped under a downed carrier).
	if (HasAuthority() && !IsActorBeingDestroyed())
	{
		TArray<AActor*> Overlapping;
		Trigger->GetOverlappingActors(Overlapping, ADawnRunCharacter::StaticClass());
		for (AActor* A : Overlapping)
		{
			OnOverlap(Trigger, A, nullptr, 0, false, FHitResult());
			if (IsActorBeingDestroyed()) { break; }
		}
	}
}

void ADawnRunPickup::OnOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	ADawnRunCharacter* Player = Cast<ADawnRunCharacter>(Other);
	if (!Player || Player->IsOut() || IsActorBeingDestroyed()) { return; }

	bool bUsed = false;
	switch (Type)
	{
	case EPickupType::Ammo:   bUsed = Player->AddReserveAmmo(2); break;
	case EPickupType::Medkit: bUsed = Player->Heal(50.f); break;
	case EPickupType::Cure:
		if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { bUsed = GM->OnCurePicked(Player); }
		break;
	case EPickupType::Keycard:
		if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnKeycardTaken(Player); }
		bUsed = true;
		break;
	}
	if (bUsed) { Destroy(); }
}
