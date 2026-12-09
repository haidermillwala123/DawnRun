#include "DawnRunMarker.h"

#include "Components/BillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ADawnRunMarker::ADawnRunMarker()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
#if WITH_EDITORONLY_DATA
	if (UBillboardComponent* Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite")))
	{
		Sprite->SetupAttachment(RootComponent);
	}
#endif
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	ZoneDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ZoneDisc"));
	ZoneDisc->SetupAttachment(RootComponent);
	ZoneDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ZoneDisc->CastShadow = false;
	ZoneDisc->SetCanEverAffectNavigation(false);
	if (Cylinder.Succeeded()) { ZoneDisc->SetStaticMesh(Cylinder.Object); }
	ZoneDisc->SetHiddenInGame(true);
}

void ADawnRunMarker::BeginPlay()
{
	Super::BeginPlay();
	if (!IsZone()) { return; }

	// Cylinder is 100 cm wide and 100 cm tall.
	ZoneDisc->SetWorldScale3D(FVector(Radius / 50.f, Radius / 50.f, 0.02f));
	ZoneDisc->SetHiddenInGame(false);
	if (UMaterialInstanceDynamic* M = ZoneDisc->CreateDynamicMaterialInstance(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), MarkerType == EMarkerKind::Extraction
			? FLinearColor(0.15f, 0.6f, 0.3f) : FLinearColor(0.9f, 0.55f, 0.2f));
	}
}
