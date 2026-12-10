#include "DawnRunAbilityActors.h"

#include "DawnRunCharacter.h"
#include "DawnRunFX.h"
#include "DawnRunZombie.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ADawnRunShield::ADawnRunShield()
{
	bReplicates = true;
	InitialLifeSpan = 6.f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Wall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wall"));
	RootComponent = Wall;
	if (Cube.Succeeded()) { Wall->SetStaticMesh(Cube.Object); }
	// 4 m wide, 2.2 m tall, thin. The cube is 100 cm, centred.
	Wall->SetWorldScale3D(FVector(0.15f, 4.f, 2.2f));
	Wall->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Wall->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);   // shoot through it
	Wall->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Wall->SetCanEverAffectNavigation(false);
	Wall->CastShadow = false;
}

ADawnRunBomb::ADawnRunBomb()
{
	bReplicates = true;
	SetReplicateMovement(true);

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(8.f);
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Collision->SetCanEverAffectNavigation(false);
	RootComponent = Collision;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetRelativeScale3D(FVector(0.16f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Sphere.Succeeded()) { Mesh->SetStaticMesh(Sphere.Object); }

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->InitialSpeed = 1800.f;
	Movement->MaxSpeed = 1800.f;
	Movement->ProjectileGravityScale = 0.6f;
	Movement->bShouldBounce = false;
}

void ADawnRunBomb::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInstanceDynamic* M = Mesh->CreateDynamicMaterialInstance(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.3f, 0.05f));
	}
	if (HasAuthority())
	{
		Collision->IgnoreActorWhenMoving(GetOwner(), true);
		Movement->OnProjectileStop.AddDynamic(this, &ADawnRunBomb::OnStop);
		GetWorldTimerManager().SetTimer(FuseTimer, this, &ADawnRunBomb::Detonate, 4.f, false);
	}
}

void ADawnRunBomb::OnStop(const FHitResult& Hit)
{
	// Stick: ride along with whatever we hit (a zombie keeps carrying it).
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USceneComponent* Target = Hit.GetComponent())
	{
		AttachToComponent(Target, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void ADawnRunBomb::Detonate()
{
	if (!HasAuthority() || bDetonated) { return; }
	bDetonated = true;

	// Friendly fire is off, so the blast only hurts zombies.
	TArray<AActor*> Ignore;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It) { Ignore.Add(*It); }
	const FVector Where = GetActorLocation();
	UGameplayStatics::ApplyRadialDamageWithFalloff(this, Damage, Damage * 0.3f, Where, Radius * 0.4f, Radius, 1.f,
		UDamageType::StaticClass(), Ignore, this, GetInstigatorController(), ECC_Visibility);
	MulticastExplode(Where);
	SetLifeSpan(0.2f);
}

void ADawnRunBomb::MulticastExplode_Implementation(FVector_NetQuantize Where)
{
	// shortcut: debug sphere as the blast until the Niagara feel pack lands
	Mesh->SetVisibility(false);
	DawnRunFX::Sound(GetWorld(), TEXT("S_Explosion"), Where, 1.f, 1.f, 2);
	if (GetNetMode() != NM_DedicatedServer)
	{
		DrawDebugSphere(GetWorld(), Where, Radius, 16, FColor(255, 120, 30), false, 0.35f, 0, 3.f);
		DrawDebugSphere(GetWorld(), Where, Radius * 0.4f, 12, FColor(255, 220, 120), false, 0.35f, 0, 6.f);
	}
}
