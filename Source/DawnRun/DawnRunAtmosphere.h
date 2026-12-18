#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DawnRunAtmosphere.generated.h"

class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UPostProcessComponent;
class UTextRenderComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UAudioComponent;
class ULocalLightComponent;

// A short-lived glowing shape that grows and fades out: ability rings, the boss slam warning, explosion flashes,
// dust puffs. Built from engine shapes and the additive M_Tracer material, so unlike the debug lines it replaces
// it shows in Shipping builds. Cosmetic and local: spawn it on each machine from a multicast you already have.
UCLASS(NotPlaceable)
class DAWNRUN_API ADawnRunFadeFX : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunFadeFX();
	virtual void Tick(float DeltaSeconds) override;

	// A ring on the floor: grows from StartRadius to EndRadius over Life seconds while fading.
	void InitRing(float StartRadius, float EndRadius, float Width, const FLinearColor& Color, float Life, bool bFlicker);
	// A ball (explosion flash, dust puff): scales from StartSize to EndSize (cm diameter), fades, drifts at Velocity.
	void InitBall(float StartSize, float EndSize, const FLinearColor& Color, float Life, const FVector& Velocity);

	// A small solid piece that flies, falls under gravity and spins (shell casings, sparks, chips).
	void InitDebris(class UStaticMesh* InMesh, const FVector& SizeCm, class UMaterialInterface* Material, const FVector& InVelocity, float InLife, bool bInGravity, bool bInGlowFade);

	// A light that flashes and dies away (explosions).
	void InitLightFlash(float Radius, const FLinearColor& Color, float Intensity, float Life);

	static constexpr int32 RingSegments = 40;

protected:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Segments;

	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UStaticMeshComponent> Ball;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;

	UPROPERTY(Transient)
	TObjectPtr<class UPointLightComponent> Flash;

	UPROPERTY(Transient)
	TObjectPtr<class UStaticMesh> CubeMesh;

private:
	void Layout(float Radius);
	bool bRing = false;
	bool bFlicker = false;
	bool bBallAdditive = true;
	bool bDebris = false;
	bool bGravity = false;
	bool bGlowFade = false;
	FRotator Spin = FRotator::ZeroRotator;
	FVector DebrisSize = FVector(1.f);
	float FlashIntensity = 0.f;
	float Age = 0.f;
	float Life = 1.f;
	float R0 = 100.f, R1 = 100.f, RingWidth = 12.f;
	float S0 = 50.f, S1 = 100.f;
	FLinearColor Color = FLinearColor::White;
	FVector Velocity = FVector::ZeroVector;
};

// The look and feel of a night run, layered on top of the map at runtime on every screen (never replicated,
// spawned by the GameState on each non-dedicated machine):
// - post-process: ambient occlusion, a cold-shadow / warm-highlight grade, light chromatic fringe, lens flares
// - volumetric fog tuned for light shafts: the moon and every lamp get halos, the flashlight a visible beam
// - contact shadows on every light, and full shadows from every lamp on PCs with virtual shadow maps
// - failing power: some lamps flicker and now and then cut out
// - dust motes drifting in your flashlight beam, and wind gusts that blow dust across open ground (with a wind
//   bed sound when /Game/Audio/S_Amb_Wind exists; see Tools/make_feel_sounds.py)
UCLASS(NotPlaceable)
class DAWNRUN_API ADawnRunAtmosphere : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunAtmosphere();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Current wind (cm/s, horizontal), for anything that wants to drift with it.
	static FVector GetWind(const UWorld* World);

protected:
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UPostProcessComponent> Post;

	// Dust in the flashlight beam.
	UPROPERTY(VisibleAnywhere, Category = "DawnRun")
	TObjectPtr<UInstancedStaticMeshComponent> BeamDust;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DustMID;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindLoop;

private:
	void TuneScene();
	void AddArtDirectionPracticalLights();
	void TickArtDirection(float DeltaSeconds, const FVector& Feet);
	void CreateLabStations();
	void UpdateLabStations();
	void TickDust(float DeltaSeconds, const FVector& Eye, const FRotator& View);
	void TickWind(float DeltaSeconds, const FVector& Eye);
	void TickFlicker(float DeltaSeconds);
	FVector RandomInBeam(const FVector& Eye, const FVector& Fwd) const;
	bool IsOutdoors(const FVector& At) const;

	struct FMote { FVector Pos; FVector Vel; float Size; };
	TArray<FMote> Motes;

	struct FFlicker { TWeakObjectPtr<ULocalLightComponent> Light; float Base; float Phase; float CutUntil; };
	TArray<FFlicker> Flickers;

	FVector WindDir = FVector(1, 0, 0);
	float Gust = 0.f;
	float GustTarget = 0.f;
	float NextGust = 6.f;
	float PuffTimer = 0.f;
	float OutdoorCheck = 0.f;
	bool bOutdoors = false;
	float WindVolume = 0.f;
	FVector ArtZoneBlend = FVector::ZeroVector; // crash, Lab B3, rooftop
	bool bArtDirectionMap = false;
	struct FLabStationVisual
	{
		TWeakObjectPtr<UStaticMeshComponent> StagedCooler;
		TWeakObjectPtr<UTextRenderComponent> Readout;
		int32 Side = 1;
		int32 DisplayState = INDEX_NONE;
	};
	TArray<FLabStationVisual> LabStations;

	static TWeakObjectPtr<ADawnRunAtmosphere> Current;
};

namespace DawnRunFeel
{
	// Floor rings and flashes (replaces the old debug drawing). No-ops on a dedicated server.
	void Ring(UWorld* World, const FVector& Where, float Radius, const FColor& Color, float Life = 0.6f, bool bWarning = false);
	void Explosion(UWorld* World, const FVector& Where, float Radius);
	void DustPuff(UWorld* World, const FVector& Where, float Size, const FVector& Drift = FVector::ZeroVector);

	enum class ESurface : uint8 { Concrete, Metal, Tile };
	// What the floor under a point is made of, from its material name (MI_Metal, MI_Floor...).
	ESurface SurfaceUnder(UWorld* World, const FVector& At, const AActor* Ignore);
	// One footstep: the sound for the surface, louder and heavier when Weight is high (sprinting, Brutes).
	void Footstep(UWorld* World, const FVector& Feet, ESurface Surface, float Volume, float Pitch);

	// A spent casing tumbling out of the ejection port to the right (shells for shotguns), with a tinkle.
	void Shell(UWorld* World, const FVector& Port, const FVector& Right, bool bShotgunShell);
	// A bullet striking the world: sparks off metal, chips and dust off concrete, a bullet hole decal.
	void Impact(UWorld* World, const FHitResult& Hit, const FVector& ShotDir);
}
