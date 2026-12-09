#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DawnRunTypes.h"
#include "DawnRunMarker.generated.h"

class UStaticMeshComponent;

// Level designer marker: zombie spawn point, keycard spot, pickup spot, hold zone or extraction zone.
// The GameMode picks among these at random each run, so every run plays differently.
UCLASS()
class DAWNRUN_API ADawnRunMarker : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunMarker();
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DawnRun")
	EMarkerKind MarkerType = EMarkerKind::ZombieSpawn;

	// For HoldZone and Extraction: players must stand within this radius (cm).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DawnRun")
	float Radius = 500.f;

	bool IsZone() const { return MarkerType == EMarkerKind::HoldZone || MarkerType == EMarkerKind::Extraction; }

protected:
	// Flat disc on the floor so players can see zone edges.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> ZoneDisc;
};
