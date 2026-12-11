#include "DawnRunBeacon.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float ColumnHeight = 1200.f;   // 12 m: tall enough to show over the hospital roof line
	constexpr float ColumnWidth = 10.f;
	constexpr float RingWidth = 14.f;

	void NoCollision(UStaticMeshComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->CastShadow = false;
		C->SetGenerateOverlapEvents(false);
	}
}

ADawnRunBeacon::ADawnRunBeacon()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetActorEnableCollision(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Emissive(TEXT("/Game/Materials/M_Emissive.M_Emissive"));
	GlowMaterial = Emissive.Succeeded() ? Emissive.Object : nullptr;

	Column = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Column"));
	Column->SetupAttachment(RootComponent);
	NoCollision(Column);
	if (Cylinder.Succeeded()) { Column->SetStaticMesh(Cylinder.Object); }
	// The cylinder is 100 cm wide and 100 cm tall, centred.
	Column->SetRelativeScale3D(FVector(ColumnWidth / 100.f, ColumnWidth / 100.f, ColumnHeight / 100.f));
	Column->SetRelativeLocation(FVector(0, 0, ColumnHeight * 0.5f));

	for (int32 i = 0; i < RingSegments; ++i)
	{
		UStaticMeshComponent* Seg = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Ring%02d"), i));
		Seg->SetupAttachment(RootComponent);
		NoCollision(Seg);
		if (Cube.Succeeded()) { Seg->SetStaticMesh(Cube.Object); }
		Ring.Add(Seg);
	}
}

void ADawnRunBeacon::BeginPlay()
{
	Super::BeginPlay();
	// One material instance each for the column and the whole ring, so pulsing is two parameter sets a frame.
	if (GlowMaterial)
	{
		ColumnMID = UMaterialInstanceDynamic::Create(GlowMaterial, this);
		RingMID = UMaterialInstanceDynamic::Create(GlowMaterial, this);
		Column->SetMaterial(0, ColumnMID);
		for (UStaticMeshComponent* Seg : Ring) { Seg->SetMaterial(0, RingMID); }
	}
	else
	{
		ColumnMID = Column->CreateDynamicMaterialInstance(0);
		RingMID = Ring.Num() > 0 ? Ring[0]->CreateDynamicMaterialInstance(0) : nullptr;
		for (UStaticMeshComponent* Seg : Ring) { if (RingMID) { Seg->SetMaterial(0, RingMID); } }
	}
	Hide();
}

void ADawnRunBeacon::LayOutRing(float Radius)
{
	if (FMath::IsNearlyEqual(Radius, CurrentRadius, 1.f)) { return; }
	CurrentRadius = Radius;
	const bool bShow = Radius > 1.f;
	const float SegLen = 2.f * PI * Radius / RingSegments * 0.7f;   // gaps between dashes read better than a solid line
	for (int32 i = 0; i < Ring.Num(); ++i)
	{
		UStaticMeshComponent* Seg = Ring[i];
		Seg->SetVisibility(bShow);
		if (!bShow) { continue; }
		const float A = 2.f * PI * i / RingSegments;
		Seg->SetRelativeLocation(FVector(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius, 4.f));
		Seg->SetRelativeRotation(FRotator(0.f, FMath::RadiansToDegrees(A) + 90.f, 0.f));
		Seg->SetRelativeScale3D(FVector(SegLen / 100.f, RingWidth / 100.f, 0.03f));
	}
}

void ADawnRunBeacon::Show(const FVector& Where, float Radius, const FLinearColor& Color, bool bColumn, bool bPlayerInside)
{
	SetActorHiddenInGame(false);
	SetActorLocation(Where);
	LayOutRing(Radius);
	// Standing in the right place: the column fades so it does not blind you.
	Column->SetVisibility(bColumn && !bPlayerInside);
	bInside = bPlayerInside;
	if (ColumnMID) { ColumnMID->SetVectorParameterValue(TEXT("Color"), Color); }
	if (RingMID) { RingMID->SetVectorParameterValue(TEXT("Color"), bPlayerInside ? FLinearColor(0.35f, 1.f, 0.45f) : Color); }
}

void ADawnRunBeacon::Hide()
{
	SetActorHiddenInGame(true);
}

void ADawnRunBeacon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsHidden()) { return; }
	const float T = GetWorld()->GetTimeSeconds();
	if (ColumnMID) { ColumnMID->SetScalarParameterValue(TEXT("Strength"), 2.5f + 1.5f * FMath::Sin(T * 2.f)); }
	if (RingMID) { RingMID->SetScalarParameterValue(TEXT("Strength"), (bInside ? 4.f : 3.f) + 1.5f * FMath::Sin(T * 4.f)); }
}
