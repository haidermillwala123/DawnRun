#include "DawnRunPickup.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Unlit glow material from Tools/build_prop_materials.py (Color x Strength into emissive).
	const TCHAR* EmissivePath = TEXT("/Game/Materials/M_Emissive.M_Emissive");

	UStaticMeshComponent* MakeHalo(AActor* Owner, USceneComponent* Parent, UStaticMesh* Cylinder)
	{
		UStaticMeshComponent* H = Owner->CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Halo"));
		H->SetupAttachment(Parent);
		H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		H->SetCanEverAffectNavigation(false);
		H->CastShadow = false;
		// Absolute scale so the bob and spin of the parent do not stretch it.
		H->SetUsingAbsoluteScale(true);
		H->SetRelativeScale3D(FVector(0.9f, 0.9f, 0.01f));
		if (Cylinder) { H->SetStaticMesh(Cylinder); }
		return H;
	}

	UPointLightComponent* MakeGlowLight(AActor* Owner, USceneComponent* Parent)
	{
		UPointLightComponent* L = Owner->CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
		L->SetupAttachment(Parent);
		L->SetIntensity(2500.f);
		L->SetAttenuationRadius(420.f);
		L->SetCastShadows(false);
		return L;
	}

	// Paint a mesh with the glow material (falling back to the basic-shape colour if it is missing).
	UMaterialInstanceDynamic* Paint(UStaticMeshComponent* M, UMaterialInterface* GlowMat, const FLinearColor& Color, float Strength)
	{
		if (GlowMat) { M->SetMaterial(0, GlowMat); }
		UMaterialInstanceDynamic* D = M->CreateDynamicMaterialInstance(0);
		if (D)
		{
			D->SetVectorParameterValue(TEXT("Color"), GlowMat ? Color : Color * 2.f);
			D->SetScalarParameterValue(TEXT("Strength"), Strength);
		}
		return D;
	}

	// Put the halo on the floor under the pickup.
	void PlaceHalo(AActor* Owner, UStaticMeshComponent* Halo)
	{
		const FVector From = Owner->GetActorLocation();
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunHalo), false, Owner);
		if (Owner->GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, 400.f), ECC_Visibility, Params))
		{
			Halo->SetWorldLocation(Hit.ImpactPoint + FVector(0, 0, 1.f));
		}
		else
		{
			Halo->SetWorldLocation(From - FVector(0, 0, 60.f));
		}
	}

	float Pulse(UWorld* World, float Speed) { return 0.7f + 0.3f * FMath::Sin(World->GetTimeSeconds() * Speed); }
}

// ---------- Ammo, medkit, keycard, cure ----------

ADawnRunPickup::ADawnRunPickup()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->InitSphereRadius(90.f);
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	RootComponent = Trigger;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Emissive(EmissivePath);
	GlowMaterial = Emissive.Succeeded() ? Emissive.Object : nullptr;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Trigger);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetRelativeScale3D(FVector(0.35f, 0.25f, 0.2f));
	if (Cube.Succeeded()) { BasicPickupMesh = Cube.Object; Mesh->SetStaticMesh(Cube.Object); }
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cooler(TEXT("/Game/Meshes/AAA/SM_AAA_CureCooler.SM_AAA_CureCooler"));
	if (Cooler.Succeeded()) { CureCoolerMesh = Cooler.Object; }

	Halo = MakeHalo(this, Trigger, Cylinder.Succeeded() ? Cylinder.Object : nullptr);
	Glow = MakeGlowLight(this, Trigger);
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
	PlaceHalo(this, Halo);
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

FLinearColor ADawnRunPickup::GetGlowColor() const
{
	switch (Type)
	{
	case EPickupType::Medkit:  return FLinearColor(0.1f, 1.f, 0.35f);   // green
	case EPickupType::Cure:    return FLinearColor(0.5f, 0.95f, 1.f);   // ice
	case EPickupType::Keycard: return FLinearColor(0.2f, 0.55f, 1.f);   // blue
	default:                   return FLinearColor(1.f, 0.6f, 0.12f);   // ammo: amber
	}
}

const TCHAR* ADawnRunPickup::GetLabel() const
{
	switch (Type)
	{
	case EPickupType::Medkit:  return TEXT("MEDKIT");
	case EPickupType::Cure:    return TEXT("CURE");
	case EPickupType::Keycard: return TEXT("KEYCARD");
	default:                   return TEXT("AMMO");
	}
}

void ADawnRunPickup::ApplyLook()
{
	const FLinearColor Color = GetGlowColor();
	const bool bHasCooler = Type == EPickupType::Cure && CureCoolerMesh;
	Mesh->SetStaticMesh(bHasCooler ? CureCoolerMesh.Get() : BasicPickupMesh.Get());
	Mesh->EmptyOverrideMaterials();
	if (bHasCooler) { Mesh->SetRelativeScale3D(FVector::OneVector); }
	else if (Type == EPickupType::Cure) { Mesh->SetRelativeScale3D(FVector(0.45f, 0.3f, 0.35f)); }
	else if (Type == EPickupType::Keycard) { Mesh->SetRelativeScale3D(FVector(0.3f, 0.02f, 0.2f)); }
	else { Mesh->SetRelativeScale3D(FVector(0.35f, 0.25f, 0.2f)); }
	// Don't wash out the modeled shell: leave the baked-in cyan latch emissive.
	GlowStrength = (Type == EPickupType::Ammo || Type == EPickupType::Medkit) ? 7.f : 5.f;
	GlowLight = bHasCooler ? 1050.f : ((Type == EPickupType::Ammo || Type == EPickupType::Medkit) ? 3000.f : 2200.f);
	GlowMID = bHasCooler ? nullptr : Paint(Mesh, GlowMaterial, Color, GlowStrength);
	Paint(Halo, GlowMaterial, Color, 1.5f);
	Glow->SetLightColor(Color);
	Glow->SetIntensity(GlowLight);
}

void ADawnRunPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bCase = Type == EPickupType::Cure && CureCoolerMesh;
	Mesh->AddLocalRotation(FRotator(0.f, (bCase ? 28.f : 90.f) * DeltaSeconds, 0.f));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, (bCase ? 3.f : 10.f) * FMath::Sin(GetWorld()->GetTimeSeconds() * 3.f)));

	// Pulse the glow (cosmetic: skip on a dedicated server).
	if (GetNetMode() != NM_DedicatedServer)
	{
		const float P = Pulse(GetWorld(), 4.f);
		if (GlowMID) { GlowMID->SetScalarParameterValue(TEXT("Strength"), GlowStrength * P); }
		Glow->SetIntensity(GlowLight * P);
	}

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
	case EPickupType::Ammo:   bUsed = Player->AddReserveAmmo(3); break;   // 3 mags in hand, 1 for the other gun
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

// ---------- Guns on the ground ----------

ADawnRunWeaponPickup::ADawnRunWeaponPickup()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Emissive(EmissivePath);
	GlowMaterial = Emissive.Succeeded() ? Emissive.Object : nullptr;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	if (Cube.Succeeded()) { Mesh->SetStaticMesh(Cube.Object); }

	Halo = MakeHalo(this, Root, Cylinder.Succeeded() ? Cylinder.Object : nullptr);
	Halo->SetRelativeScale3D(FVector(1.2f, 1.2f, 0.01f));
	Glow = MakeGlowLight(this, Root);
}

void ADawnRunWeaponPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunWeaponPickup, Weapon);
}

ADawnRunWeaponPickup* ADawnRunWeaponPickup::SpawnWeapon(UWorld* World, EWeapon InWeapon, const FVector& Location, int32 InMag, int32 InReserve)
{
	if (!World || InWeapon == EWeapon::None) { return nullptr; }
	ADawnRunWeaponPickup* P = World->SpawnActorDeferred<ADawnRunWeaponPickup>(ADawnRunWeaponPickup::StaticClass(), FTransform(Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!P) { return nullptr; }
	P->Weapon = InWeapon;
	P->Mag = InMag;
	P->Reserve = InReserve;
	P->FinishSpawning(FTransform(Location));
	return P;
}

EWeapon ADawnRunWeaponPickup::RandomFoundWeapon()
{
	// Shuffled bag: every found gun turns up once before any repeats, and never the same gun twice in a row.
	static TArray<EWeapon> Bag;
	static EWeapon Last = EWeapon::None;
	if (Bag.IsEmpty())
	{
		for (int32 i = FirstFoundWeapon; i < NumWeapons; ++i) { Bag.Add(EWeapon(i)); }
		for (int32 i = Bag.Num() - 1; i > 0; --i) { Bag.Swap(i, FMath::RandRange(0, i)); }
		if (Bag.Num() > 1 && Bag.Last() == Last) { Bag.Swap(0, Bag.Num() - 1); }
	}
	Last = Bag.Pop();
	return Last;
}

void ADawnRunWeaponPickup::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	PlaceHalo(this, Halo);
}

void ADawnRunWeaponPickup::OnRep_Weapon() { ApplyLook(); }

void ADawnRunWeaponPickup::ApplyLook()
{
	const FWeaponInfo& Info = GetWeaponInfo(Weapon);
	// The same proportions as in first person, a bit bigger so it reads on the floor.
	Mesh->SetRelativeScale3D(Info.GunScale * 1.3f);
	GlowMID = Paint(Mesh, GlowMaterial, Info.Color, 5.f);
	Paint(Halo, GlowMaterial, Info.Color, 1.5f);
	Glow->SetLightColor(Info.Color);
}

void ADawnRunWeaponPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Mesh->AddLocalRotation(FRotator(0.f, 60.f * DeltaSeconds, 0.f));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 8.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.5f)));
	if (GetNetMode() != NM_DedicatedServer)
	{
		const float P = Pulse(GetWorld(), 3.f);
		if (GlowMID) { GlowMID->SetScalarParameterValue(TEXT("Strength"), 5.f * P); }
		Glow->SetIntensity(2500.f * P);
	}
}
