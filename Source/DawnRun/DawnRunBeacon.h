#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DawnRunBeacon.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

// The objective in the world: a tall glowing column you can see over walls, and a glowing ring on the floor
// that shows exactly where to stand for hold-outs. Purely cosmetic and local: each player's HUD spawns its own
// (never replicated) and moves it to the replicated ObjectiveLocation / ObjectiveRadius every frame.
UCLASS(NotPlaceable)
class DAWNRUN_API ADawnRunBeacon : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunBeacon();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Radius 0 hides the ring (a point objective). bColumn false hides the column (e.g. the boss).
	void Show(const FVector& Where, float Radius, const FLinearColor& Color, bool bColumn, bool bPlayerInside);
	void Hide();

	static constexpr int32 RingSegments = 36;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Column;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TArray<TObjectPtr<UStaticMeshComponent>> Ring;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ColumnMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMID;

private:
	void LayOutRing(float Radius);
	float CurrentRadius = -1.f;
	bool bInside = false;
};
