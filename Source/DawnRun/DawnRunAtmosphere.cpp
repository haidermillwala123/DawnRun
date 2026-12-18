#include "DawnRunAtmosphere.h"

#include "DawnRunFX.h"
#include "DawnRunGameState.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "TimerManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Light.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/StrongObjectPtr.h"

TWeakObjectPtr<ADawnRunAtmosphere> ADawnRunAtmosphere::Current;

namespace
{
	constexpr int32 NumMotes = 70;
	constexpr float MoteNear = 60.f;
	constexpr float MoteFar = 700.f;
	constexpr float BeamHalfAngleDeg = 22.f;   // a little inside the flashlight's 26 degree outer cone

	void Quiet(UPrimitiveComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->SetGenerateOverlapEvents(false);
		C->SetMobility(EComponentMobility::Movable);
	}

	UMaterialInterface* LoadMat(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path);
	}

	// Soft translucent dust if Tools/build_materials.py has made it, else the additive tracer material.
	UMaterialInterface* DustMaterial(bool& bAdditive)
	{
		static TStrongObjectPtr<UMaterialInterface> Dust(LoadMat(TEXT("/Game/Materials/M_Dust.M_Dust")));
		static TStrongObjectPtr<UMaterialInterface> Tracer(LoadMat(TEXT("/Game/Materials/M_Tracer.M_Tracer")));
		bAdditive = !Dust.IsValid();
		return Dust.IsValid() ? Dust.Get() : Tracer.Get();
	}

	UMaterialInterface* GlowMaterial()
	{
		static TStrongObjectPtr<UMaterialInterface> Tracer(LoadMat(TEXT("/Game/Materials/M_Tracer.M_Tracer")));
		return Tracer.Get();
	}

	bool IsCosmetic(const UWorld* World) { return World && World->GetNetMode() != NM_DedicatedServer; }

	APawn* LocalPawn(const UWorld* World, FVector& Eye, FRotator& View)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC || !PC->IsLocalController()) { return nullptr; }
		PC->GetPlayerViewPoint(Eye, View);
		return PC->GetPawn();
	}
}

// ---------------------------------------------------------------------------------------------------------------
// ADawnRunFadeFX

ADawnRunFadeFX::ADawnRunFadeFX()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetActorEnableCollision(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	// Ring segments are made only for rings (InitRing), so the many small dust puffs stay one component each.
	if (Cube.Succeeded()) { CubeMesh = Cube.Object; }

	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	Ball->SetupAttachment(RootComponent);
	Quiet(Ball);
	if (Sphere.Succeeded()) { Ball->SetStaticMesh(Sphere.Object); }
	Ball->SetVisibility(false);
}

void ADawnRunFadeFX::InitRing(float StartRadius, float EndRadius, float Width, const FLinearColor& InColor, float InLife, bool bInFlicker)
{
	bRing = true;
	R0 = StartRadius; R1 = EndRadius; RingWidth = Width;
	Color = InColor; Life = FMath::Max(InLife, 0.05f); bFlicker = bInFlicker;
	MID = GlowMaterial() ? UMaterialInstanceDynamic::Create(GlowMaterial(), this) : nullptr;
	for (int32 i = 0; i < RingSegments; ++i)
	{
		UStaticMeshComponent* Seg = NewObject<UStaticMeshComponent>(this);
		Seg->SetupAttachment(RootComponent);
		Quiet(Seg);
		Seg->SetStaticMesh(CubeMesh);
		if (MID) { Seg->SetMaterial(0, MID); }
		Seg->RegisterComponent();
		Segments.Add(Seg);
	}
	Layout(R0);
	SetLifeSpan(Life + 0.1f);
	Tick(0.f);
}

void ADawnRunFadeFX::InitBall(float StartSize, float EndSize, const FLinearColor& InColor, float InLife, const FVector& InVelocity)
{
	bRing = false;
	S0 = StartSize; S1 = EndSize;
	Color = InColor; Life = FMath::Max(InLife, 0.05f); Velocity = InVelocity;
	bool bAdditive = true;
	// Bright colours (explosions) glow; dull ones (dust) want the soft translucent material.
	const bool bDust = InColor.GetMax() <= 1.f;
	UMaterialInterface* Parent = bDust ? DustMaterial(bAdditive) : GlowMaterial();
	MID = Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
	if (!bDust) { bAdditive = true; }
	bBallAdditive = bAdditive;
	if (MID) { Ball->SetMaterial(0, MID); }
	Ball->SetVisibility(true);
	SetLifeSpan(Life + 0.1f);
	Tick(0.f);
}

void ADawnRunFadeFX::InitDebris(UStaticMesh* InMesh, const FVector& SizeCm, UMaterialInterface* Material, const FVector& InVelocity, float InLife, bool bInGravity, bool bInGlowFade)
{
	bRing = false;
	bDebris = true;
	bGravity = bInGravity;
	bGlowFade = bInGlowFade;
	Life = FMath::Max(InLife, 0.05f);
	Velocity = InVelocity;
	DebrisSize = SizeCm / 100.f;
	Spin = FRotator(FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-900.f, 900.f));
	if (InMesh) { Ball->SetStaticMesh(InMesh); }
	if (bGlowFade)
	{
		MID = GlowMaterial() ? UMaterialInstanceDynamic::Create(GlowMaterial(), this) : nullptr;
		if (MID) { Ball->SetMaterial(0, MID); }
	}
	else if (Material)
	{
		Ball->SetMaterial(0, Material);
	}
	Ball->SetRelativeScale3D(DebrisSize);
	Ball->SetRelativeRotation(FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f));
	Ball->SetVisibility(true);
	SetLifeSpan(Life + 0.1f);
}

void ADawnRunFadeFX::InitLightFlash(float Radius, const FLinearColor& InColor, float Intensity, float InLife)
{
	Life = FMath::Max(InLife, 0.05f);
	bRing = false;
	S0 = S1 = 0.f;
	Flash = NewObject<UPointLightComponent>(this, TEXT("Flash"));
	Flash->SetupAttachment(RootComponent);
	Flash->SetMobility(EComponentMobility::Movable);
	Flash->SetAttenuationRadius(Radius);
	Flash->SetLightColor(InColor);
	Flash->SetCastShadows(false);
	Flash->SetVolumetricScatteringIntensity(2.f);
	Flash->RegisterComponent();
	FlashIntensity = Intensity;
	Flash->SetIntensity(Intensity);
	SetLifeSpan(Life + 0.1f);
}

void ADawnRunFadeFX::Layout(float Radius)
{
	const float Step = 2.f * PI / RingSegments;
	// Each cube is 100 cm; stretch it along the circle so the segments just touch.
	const float Chord = 2.f * Radius * FMath::Sin(Step * 0.5f) * 1.05f;
	for (int32 i = 0; i < RingSegments; ++i)
	{
		const float A = Step * (i + 0.5f);
		const FVector P(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius, 4.f);
		Segments[i]->SetRelativeLocationAndRotation(P, FRotator(0.f, FMath::RadiansToDegrees(A) + 90.f, 0.f));
		Segments[i]->SetRelativeScale3D(FVector(FMath::Max(Chord, 1.f) / 100.f, RingWidth / 100.f, 0.04f));
	}
}

void ADawnRunFadeFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / Life, 0.f, 1.f);
	// Fast out, slow settle: reads as a shockwave rather than a scaling circle.
	const float Grow = 1.f - FMath::Square(1.f - T);
	float Fade = 1.f - T;

	if (bRing)
	{
		Layout(FMath::Lerp(R0, R1, Grow));
		if (bFlicker) { Fade *= 0.6f + 0.4f * FMath::Abs(FMath::Sin(Age * 22.f)); }
		if (MID) { MID->SetVectorParameterValue(TEXT("Color"), Color * Fade); }
	}
	else if (bDebris)
	{
		if (bGravity) { Velocity.Z -= 980.f * DeltaSeconds; }
		const FVector Step = Velocity * DeltaSeconds;
		// Bounce once off the floor, losing most of the speed.
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunDebris), false);
		if (bGravity && GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), GetActorLocation() + Step, ECC_WorldStatic, Q))
		{
			SetActorLocation(Hit.ImpactPoint + Hit.ImpactNormal * 0.5f);
			Velocity = FMath::GetReflectionVector(Velocity, Hit.ImpactNormal) * 0.3f;
			Spin *= 0.4f;
		}
		else
		{
			AddActorWorldOffset(Step);
		}
		Ball->AddLocalRotation(Spin * DeltaSeconds);
		if (bGlowFade && MID) { MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(30.f, 12.f, 2.f) * Fade * Fade); }
		if (bGlowFade) { Ball->SetRelativeScale3D(DebrisSize * FMath::Max(Fade, 0.2f)); }
	}
	else
	{
		if (Flash) { Flash->SetIntensity(FlashIntensity * Fade * Fade); }
		AddActorWorldOffset(Velocity * DeltaSeconds);
		Velocity *= FMath::Max(0.f, 1.f - DeltaSeconds * 1.5f);
		Ball->SetRelativeScale3D(FVector(FMath::Lerp(S0, S1, Grow) / 100.f));
		if (MID)
		{
			if (bBallAdditive) { MID->SetVectorParameterValue(TEXT("Color"), Color * Fade * Fade); }
			else
			{
				MID->SetVectorParameterValue(TEXT("Color"), Color);
				MID->SetScalarParameterValue(TEXT("Opacity"), 0.45f * Fade);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// ADawnRunAtmosphere

ADawnRunAtmosphere::ADawnRunAtmosphere()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // after the camera moved, so the motes stay in the beam
	bReplicates = false;
	SetActorEnableCollision(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(RootComponent);
	Post->bUnbound = true;
	Post->Priority = 10.f;   // above the map's volume; only the fields set below override it

	FPostProcessSettings& S = Post->Settings;
	// Grounding: soft contact darkening where walls meet floors and around props.
	S.bOverride_AmbientOcclusionIntensity = true;  S.AmbientOcclusionIntensity = 0.75f;
	S.bOverride_AmbientOcclusionRadius = true;     S.AmbientOcclusionRadius = 120.f;
	// Night grade: cool, slightly desaturated shadows; warm highlights so lamps and fire read as warm.
	S.bOverride_ColorSaturationShadows = true;     S.ColorSaturationShadows = FVector4(0.85f, 0.9f, 1.0f, 0.85f);
	S.bOverride_ColorGainShadows = true;           S.ColorGainShadows = FVector4(0.92f, 0.97f, 1.08f, 1.f);
	S.bOverride_ColorGainHighlights = true;        S.ColorGainHighlights = FVector4(1.06f, 1.0f, 0.92f, 1.f);
	S.bOverride_ColorContrast = true;              S.ColorContrast = FVector4(1.08f, 1.08f, 1.08f, 1.f);
	S.bOverride_ColorGamma = true;                 S.ColorGamma = FVector4(1.f, 1.f, 1.f, 0.97f);
	// Lens: flares off bright lamps, a gentler fringe and grain than the greybox volume.
	S.bOverride_LensFlareIntensity = true;         S.LensFlareIntensity = 0.35f;
	S.bOverride_LensFlareThreshold = true;         S.LensFlareThreshold = 4.f;
	S.bOverride_BloomIntensity = true;             S.BloomIntensity = 0.75f;
	S.bOverride_BloomThreshold = true;             S.BloomThreshold = 1.2f;
	S.bOverride_SceneFringeIntensity = true;       S.SceneFringeIntensity = 0.35f;
	S.bOverride_FilmGrainIntensity = true;         S.FilmGrainIntensity = 0.22f;
	S.bOverride_VignetteIntensity = true;          S.VignetteIntensity = 0.5f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	BeamDust = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BeamDust"));
	BeamDust->SetupAttachment(RootComponent);
	Quiet(BeamDust);
	BeamDust->SetUsingAbsoluteLocation(true);
	BeamDust->SetUsingAbsoluteRotation(true);
	BeamDust->SetUsingAbsoluteScale(true);
	if (Sphere.Succeeded()) { BeamDust->SetStaticMesh(Sphere.Object); }
}

void ADawnRunAtmosphere::BeginPlay()
{
	Super::BeginPlay();
	if (!IsCosmetic(GetWorld()) || (Current.IsValid() && Current.Get() != this && Current->GetWorld() == GetWorld()))
	{
		Destroy();
		return;
	}
	Current = this;

	TuneScene();
	bArtDirectionMap = GetWorld()->GetMapName().EndsWith(TEXT("L_Greybox"));
	if (bArtDirectionMap) { AddArtDirectionPracticalLights(); CreateLabStations(); }

	bool bAdditive = true;
	if (UMaterialInterface* M = DustMaterial(bAdditive))
	{
		DustMID = UMaterialInstanceDynamic::Create(M, this);
		BeamDust->SetMaterial(0, DustMID);
		if (bAdditive) { DustMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.5f, 0.45f, 0.36f)); }
		else
		{
			DustMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.2f, 1.1f, 0.95f));
			DustMID->SetScalarParameterValue(TEXT("Opacity"), 0.6f);
		}
	}

	Motes.SetNum(NumMotes);
	for (int32 i = 0; i < NumMotes; ++i)
	{
		Motes[i].Pos = FVector::ZeroVector;
		Motes[i].Vel = FVector::ZeroVector;
		Motes[i].Size = FMath::FRandRange(0.35f, 0.9f);
		BeamDust->AddInstance(FTransform(FQuat::Identity, FVector(0, 0, -100000.f), FVector(0.01f)), true);
	}

	WindDir = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
	WindLoop = DawnRunFX::Loop2D(GetWorld(), TEXT("S_Amb_Wind"), 0.05f);
}

FVector ADawnRunAtmosphere::GetWind(const UWorld* World)
{
	const ADawnRunAtmosphere* A = Current.Get();
	if (!A || A->GetWorld() != World) { return FVector::ZeroVector; }
	return A->WindDir * (60.f + 420.f * A->Gust);
}

void ADawnRunAtmosphere::TuneScene()
{
	UWorld* World = GetWorld();
	const IConsoleVariable* VSM = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable"));
	const bool bHighEnd = VSM && VSM->GetInt() != 0;   // Windows/PC config; the Mac config turns VSM off

	// Fog: thick enough near the ground for light shafts and lamp halos, thinning with height.
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		UExponentialHeightFogComponent* Fog = It->GetComponent();
		if (!Fog) { continue; }
		Fog->SetFogDensity(0.035f);
		Fog->SetFogHeightFalloff(0.35f);
		Fog->SetFogInscatteringColor(FLinearColor(0.02f, 0.028f, 0.045f));
		Fog->SetVolumetricFog(true);
		Fog->SetVolumetricFogScatteringDistribution(0.55f);   // forward scattering: beams glow when you look along them
		Fog->SetVolumetricFogAlbedo(FColor(225, 228, 235));
		Fog->SetVolumetricFogExtinctionScale(1.4f);
		Fog->SetVolumetricFogDistance(bHighEnd ? 6000.f : 3500.f);
	}

	for (TActorIterator<ALight> It(World); It; ++It)
	{
		ULightComponent* L = It->GetLightComponent();
		if (!L || L->Mobility != EComponentMobility::Movable) { continue; }

		// Contact shadows: small screen-space shadows under feet, props and wall edges that shadow maps miss.
		L->ContactShadowLength = 0.03f;

		if (UDirectionalLightComponent* Moon = Cast<UDirectionalLightComponent>(L))
		{
			Moon->bEnableLightShaftBloom = true;
			Moon->BloomScale = 0.12f;
			Moon->BloomThreshold = 4.f;
			Moon->bEnableLightShaftOcclusion = true;
			Moon->OcclusionMaskDarkness = 0.4f;
			Moon->SetVolumetricScatteringIntensity(1.2f);
			Moon->SetCastShadows(true);
			Moon->MarkRenderStateDirty();
			continue;
		}

		ULocalLightComponent* Lamp = Cast<ULocalLightComponent>(L);
		if (!Lamp) { continue; }
		Lamp->SetVolumetricScatteringIntensity(1.6f);   // halos in the fog
		if (bHighEnd) { Lamp->SetCastShadows(true); }  // virtual shadow maps make every lamp shadow affordable
		Lamp->MarkRenderStateDirty();

		// Failing power: about one lamp in six flickers.
		if (FMath::FRand() < 0.17f)
		{
			Flickers.Add({ Lamp, Lamp->Intensity, FMath::FRandRange(0.f, 100.f), 0.f });
		}
	}
}

void ADawnRunAtmosphere::AddArtDirectionPracticalLights()
{
	// The coordinates match Tools/build_greybox.py. These are small, shadowless accents, not
	// replacement fixtures: the art pass must not block paths or add duties to the server.
	struct FPractical { const TCHAR* Name; FVector Where; FColor Tint; float Intensity; float Radius; };
	const FPractical Practicals[] = {
		{ TEXT("Art_WreckAmber"), FVector(-6250, 150, 174), FColor(255, 171, 103), 420.f, 730.f },
		{ TEXT("Art_EntryCyan"), FVector(-3900, 0, 322), FColor(122, 206, 255), 490.f, 810.f },
		{ TEXT("Art_CorridorWest"), FVector(-2020, 0, 356), FColor(147, 218, 234), 250.f, 690.f },
		{ TEXT("Art_LabNorth"), FVector(1010, 589, 338), FColor(119, 228, 206), 300.f, 680.f },
		{ TEXT("Art_LabSouth"), FVector(1010, -589, 338), FColor(119, 228, 206), 300.f, 680.f },
		{ TEXT("Art_RampAmber"), FVector(3930, -1500, 330), FColor(255, 191, 121), 295.f, 630.f },
		{ TEXT("Art_LiftAmber"), FVector(3990, 1500, 330), FColor(255, 191, 121), 295.f, 630.f },
		{ TEXT("Art_HelipadDawn"), FVector(7230, 0, 920), FColor(212, 199, 255), 465.f, 1020.f },
	};
	for (const FPractical& P : Practicals)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this, FName(P.Name));
		Lamp->SetupAttachment(RootComponent);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetRelativeLocation(P.Where - GetActorLocation());
		Lamp->SetAttenuationRadius(P.Radius);
		Lamp->SetIntensity(P.Intensity);
		Lamp->SetLightColor(FLinearColor(P.Tint));
		Lamp->SetCastShadows(false);
		Lamp->SetVolumetricScatteringIntensity(0.f);
		Lamp->RegisterComponent();
	}

	// Diegetic labels are placed just above confirmed openings, not in the way of movement.
	struct FSign { FText Text; FVector Where; float Yaw; FColor Ink; };
	const FColor Cyan(171, 226, 233);
	const FColor Amber(255, 201, 134);
	const FSign Signs[] = {
		{ NSLOCTEXT("DawnRunArt", "Emergency", "EMERGENCY"), FVector(-4020, 0, 365), 180.f, Cyan },
		{ NSLOCTEXT("DawnRunArt", "LabB3", "LAB B3"), FVector(1000, 280, 352), -90.f, Cyan },
		{ NSLOCTEXT("DawnRunArt", "LabB3", "LAB B3"), FVector(1000, -280, 352), 90.f, Cyan },
		{ NSLOCTEXT("DawnRunArt", "RoofAccess", "ROOF ACCESS"), FVector(3980, -1500, 363), 180.f, Amber },
		{ NSLOCTEXT("DawnRunArt", "ServiceLift", "SERVICE LIFT"), FVector(3980, 1500, 363), 180.f, Amber },
	};
	for (const FSign& Spec : Signs)
	{
		UTextRenderComponent* Sign = NewObject<UTextRenderComponent>(this);
		Sign->SetupAttachment(RootComponent);
		Quiet(Sign);
		Sign->SetRelativeLocationAndRotation(Spec.Where - GetActorLocation(), FRotator(0.f, Spec.Yaw, 0.f));
		Sign->SetHorizontalAlignment(EHTA_Center);
		Sign->SetVerticalAlignment(EVRTA_TextCenter);
		Sign->SetWorldSize(26.f);
		Sign->SetTextRenderColor(Spec.Ink);
		Sign->SetText(Spec.Text);
		Sign->RegisterComponent();
	}
}

void ADawnRunAtmosphere::CreateLabStations()
{
	UStaticMesh* StationAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/AAA/SM_AAA_LabSealStation.SM_AAA_LabSealStation"));
	UStaticMesh* CaseAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/AAA/SM_AAA_CureCooler.SM_AAA_CureCooler"));
	if (!StationAsset || !CaseAsset) { return; }

	const auto Prop = [this](UStaticMesh* Asset, USceneComponent* Parent, const FVector& Offset, FRotator Rotation)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(Parent);
		Quiet(C);
		C->SetStaticMesh(Asset);
		C->SetRelativeLocationAndRotation(Offset, Rotation);
		C->RegisterComponent();
		return C;
	};
	// Put both alternatives along the back wall; neither covers the hold-zone marker or makes a nav obstacle.
	for (int32 Side : { 1, -1 })
	{
		UStaticMeshComponent* Station = Prop(StationAsset, RootComponent, FVector(1735.f, 2332.f * Side, 0.f) - GetActorLocation(),
			FRotator(0.f, Side > 0 ? 0.f : 180.f, 0.f));
		UStaticMeshComponent* Cooler = Prop(CaseAsset, Station, FVector(0.f, -11.f, 114.f), FRotator::ZeroRotator);
		Cooler->SetVisibility(false);

		UTextRenderComponent* Readout = NewObject<UTextRenderComponent>(this);
		Readout->SetupAttachment(Station);
		Quiet(Readout);
		Readout->SetRelativeLocationAndRotation(FVector(0.f, -16.f, 129.f), FRotator(0.f, -90.f, 0.f));
		Readout->SetHorizontalAlignment(EHTA_Center);
		Readout->SetVerticalAlignment(EVRTA_TextCenter);
		Readout->SetWorldSize(6.f);
		Readout->SetTextRenderColor(FColor(151, 239, 233));
		Readout->RegisterComponent();
		LabStations.Add({ Cooler, Readout, Side, INDEX_NONE });
	}
	UpdateLabStations();
	UE_LOG(LogTemp, Display, TEXT("AAA lab stations ready: %d"), LabStations.Num());
}

void ADawnRunAtmosphere::UpdateLabStations()
{
	const ADawnRunGameState* GS = GetWorld()->GetGameState<ADawnRunGameState>();
	for (FLabStationVisual& Station : LabStations)
	{
		const bool bActive = GS && GS->Phase == ERunPhase::Lab && GS->ObjectiveLocation.Y * Station.Side > 0.f;
		const bool bPowerReady = bActive && (GS->MissionVersion == 0 || GS->bPowerOn);
		const int32 Code = bPowerReady ? FMath::Clamp(FMath::RoundToInt(GS->HoldProgress * 100.f), 0, 100) : bActive ? -2 : -3;
		if (Code == Station.DisplayState) { continue; }
		if (Code == -2 || (Code >= 0 && Station.DisplayState < 0))
		{
			UE_LOG(LogTemp, Display, TEXT("AAA lab readout: %s"), bPowerReady ? TEXT("sealing") : TEXT("restore power"));
		}
		Station.DisplayState = Code;
		if (UStaticMeshComponent* Cooler = Station.StagedCooler.Get()) { Cooler->SetVisibility(bActive); }
		if (UTextRenderComponent* Readout = Station.Readout.Get())
		{
			Readout->SetText(Code >= 0 ? FText::Format(NSLOCTEXT("DawnRunArt", "SealPercent", "SEALING  {0}%"), FText::AsNumber(Code)) :
				bActive ? NSLOCTEXT("DawnRunArt", "SealOffline", "RESTORE POWER") : NSLOCTEXT("DawnRunArt", "SealStandby", "LAB B3  /  STANDBY"));
			Readout->SetTextRenderColor(Code == -2 ? FColor(255, 179, 96) : FColor(151, 239, 233));
		}
	}
}

void ADawnRunAtmosphere::TickArtDirection(float DeltaSeconds, const FVector& Feet)
{
	// Smooth local-camera looks: warm crash site, clinical sea-green lab, restrained violet dawn on the roof.
	// Continuous falloffs avoid exposure cuts crossing a doorway; the lab stays legible under dim settings.
	auto Area = [&Feet](const FVector2D& Centre, float Radius)
	{
		const float T = 1.f - FVector2D::Distance(FVector2D(Feet.X, Feet.Y), Centre) / Radius;
		return FMath::SmoothStep(0.f, 0.55f, FMath::Clamp(T, 0.f, 1.f));
	};
	const float Crash = Area(FVector2D(-6200, 0), 1900.f);
	const float Lab = FMath::Max(Area(FVector2D(1000, 1170), 1400.f), Area(FVector2D(1000, -1170), 1400.f));
	const float Roof = Area(FVector2D(6880, 0), 2400.f) * FMath::SmoothStep(450.f, 660.f, static_cast<float>(Feet.Z));
	ArtZoneBlend = FMath::VInterpTo(ArtZoneBlend, FVector(Crash, Lab, Roof), DeltaSeconds, 3.5f);
	const float WreckW = ArtZoneBlend.X;
	const float LabW = ArtZoneBlend.Y;
	const float RoofW = ArtZoneBlend.Z;
	FPostProcessSettings& S = Post->Settings;
	S.ColorGainShadows = FVector4(.92f - .045f * LabW + .035f * RoofW,
		.97f + .045f * LabW, 1.08f - .035f * WreckW + .02f * RoofW, 1.f);
	S.ColorGainHighlights = FVector4(1.06f + .06f * WreckW + .055f * RoofW - .055f * LabW,
		1.f + .035f * LabW, .92f - .045f * WreckW + .095f * RoofW + .045f * LabW, 1.f);
	S.ColorContrast = FVector4(1.06f, 1.06f, 1.06f, 1.f);
	S.BloomIntensity = .47f + .11f * WreckW + .09f * RoofW;
	S.LensFlareIntensity = .18f + .09f * RoofW;
	S.VignetteIntensity = .25f + .055f * WreckW;
	S.FilmGrainIntensity = .13f;
	S.SceneFringeIntensity = .12f;
}

void ADawnRunAtmosphere::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	FVector Eye; FRotator View;
	APawn* Me = LocalPawn(GetWorld(), Eye, View);
	if (!Me) { BeamDust->SetVisibility(false); return; }
	BeamDust->SetVisibility(true);

	OutdoorCheck -= DeltaSeconds;
	if (OutdoorCheck <= 0.f)
	{
		OutdoorCheck = 0.5f;
		bOutdoors = IsOutdoors(Eye);
		if (bArtDirectionMap) { UpdateLabStations(); }
	}

	const FVector Feet = Me->GetActorLocation();
	if (bArtDirectionMap) { TickArtDirection(DeltaSeconds, Feet); }
	TickWind(DeltaSeconds, Feet);
	TickDust(DeltaSeconds, Eye, View);
	TickFlicker(DeltaSeconds);
}

bool ADawnRunAtmosphere::IsOutdoors(const FVector& At) const
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunSky), false);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, At, At + FVector(0, 0, 4000.f), ECC_Visibility, Q);
}

FVector ADawnRunAtmosphere::RandomInBeam(const FVector& Eye, const FVector& Fwd) const
{
	const FVector Dir = FMath::VRandCone(Fwd, FMath::DegreesToRadians(BeamHalfAngleDeg));
	// More motes close by, where they are big enough to see.
	const float D = FMath::Lerp(MoteNear, MoteFar, FMath::Square(FMath::FRand()));
	return Eye + Dir * D;
}

void ADawnRunAtmosphere::TickDust(float DeltaSeconds, const FVector& Eye, const FRotator& View)
{
	const FVector Fwd = View.Vector();
	const FVector Wind = bOutdoors ? WindDir * (40.f + 260.f * Gust) : FVector::ZeroVector;

	// Hide the motes when the flashlight is off (there is nothing to light them).
	bool bBeam = true;
	if (APawn* Me = GetWorld()->GetFirstPlayerController()->GetPawn())
	{
		if (USpotLightComponent* Torch = Me->FindComponentByClass<USpotLightComponent>())
		{
			bBeam = Torch->IsVisible() && Torch->Intensity > 1.f;
		}
	}

	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(BeamHalfAngleDeg + 4.f));
	const float Time = GetWorld()->GetTimeSeconds();
	TArray<FTransform> Xfs;
	Xfs.Reserve(Motes.Num());
	for (int32 i = 0; i < Motes.Num(); ++i)
	{
		FMote& M = Motes[i];
		const FVector ToMote = M.Pos - Eye;
		const float Dist = ToMote.Size();
		const bool bInBeam = Dist > MoteNear * 0.5f && Dist < MoteFar * 1.1f && (ToMote / FMath::Max(Dist, 1.f) | Fwd) > CosHalf;
		if (!bInBeam)
		{
			M.Pos = RandomInBeam(Eye, Fwd);
			M.Vel = FMath::VRand() * FMath::FRandRange(2.f, 8.f);
		}
		// Brownian drift plus a slow sink, carried by the wind outdoors.
		M.Vel += FMath::VRand() * 12.f * DeltaSeconds;
		M.Vel = M.Vel.GetClampedToMaxSize(10.f);
		const FVector Swirl(FMath::Sin(Time * 0.7f + i), FMath::Cos(Time * 0.5f + i * 1.3f), -0.3f);
		M.Pos += (M.Vel + Swirl * 4.f + Wind) * DeltaSeconds;

		// Fade by distance and toward the beam edge by shrinking (one material for all of them).
		const float Edge = FMath::Clamp((((M.Pos - Eye).GetSafeNormal() | Fwd) - CosHalf) / (1.f - CosHalf) * 3.f, 0.f, 1.f);
		const float Far = 1.f - FMath::Clamp((Dist - MoteFar * 0.6f) / (MoteFar * 0.5f), 0.f, 1.f);
		const float Size = bBeam ? M.Size * Edge * Far : 0.f;
		Xfs.Add(FTransform(FQuat::Identity, M.Pos, FVector(FMath::Max(Size, 0.001f) / 100.f)));
	}
	BeamDust->BatchUpdateInstancesTransforms(0, Xfs, true, true, true);
}

void ADawnRunAtmosphere::TickWind(float DeltaSeconds, const FVector& Feet)
{
	NextGust -= DeltaSeconds;
	if (NextGust <= 0.f)
	{
		NextGust = FMath::FRandRange(5.f, 14.f);
		GustTarget = FMath::FRandRange(0.5f, 1.f);
		// The wind veers a little with each gust.
		WindDir = WindDir.RotateAngleAxis(FMath::FRandRange(-35.f, 35.f), FVector::UpVector).GetSafeNormal2D();
	}
	// Gusts build over a second or two and die away.
	Gust = FMath::FInterpTo(Gust, GustTarget, DeltaSeconds, GustTarget > Gust ? 1.2f : 0.6f);
	GustTarget = FMath::Max(0.f, GustTarget - DeltaSeconds * 0.12f);

	const float WantVolume = bOutdoors ? 0.25f + 0.55f * Gust : 0.08f + 0.1f * Gust;
	WindVolume = FMath::FInterpTo(WindVolume, WantVolume, DeltaSeconds, 1.5f);
	if (WindLoop) { WindLoop->SetVolumeMultiplier(FMath::Max(WindVolume, 0.001f)); }

	// Dust blowing across open ground around the player in strong gusts.
	if (!bOutdoors || Gust < 0.35f) { return; }
	PuffTimer -= DeltaSeconds;
	if (PuffTimer > 0.f) { return; }
	PuffTimer = FMath::Lerp(0.35f, 0.08f, Gust);

	// Upwind of the player and to the sides, so the dust blows past and through the view.
	const FVector Side = FVector::CrossProduct(WindDir, FVector::UpVector);
	const FVector Start = Feet - WindDir * FMath::FRandRange(200.f, 900.f) + Side * FMath::FRandRange(-900.f, 900.f) + FVector(0, 0, 200.f);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunDust), false);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0, 0, 600.f), ECC_Visibility, Q))
	{
		const FVector Drift = WindDir * (250.f + 450.f * Gust) + FVector(0, 0, FMath::FRandRange(10.f, 50.f));
		DawnRunFeel::DustPuff(GetWorld(), Hit.ImpactPoint + FVector(0, 0, 25.f), FMath::FRandRange(80.f, 200.f), Drift);
	}
}

void ADawnRunAtmosphere::TickFlicker(float DeltaSeconds)
{
	const float Time = GetWorld()->GetTimeSeconds();
	for (FFlicker& F : Flickers)
	{
		ULocalLightComponent* L = F.Light.Get();
		if (!L) { continue; }
		float K;
		if (Time < F.CutUntil)
		{
			K = 0.02f;   // a short power cut
		}
		else
		{
			// Two noise layers: a slow sag and a fast buzz.
			K = 0.75f + 0.2f * FMath::PerlinNoise1D(Time * 1.3f + F.Phase) + 0.12f * FMath::PerlinNoise1D(Time * 17.f + F.Phase);
			if (FMath::FRand() < DeltaSeconds * 0.08f) { F.CutUntil = Time + FMath::FRandRange(0.05f, 0.6f); }
		}
		L->SetIntensity(F.Base * FMath::Clamp(K, 0.f, 1.2f));
	}
}

// ---------------------------------------------------------------------------------------------------------------
// DawnRunFeel

namespace
{
	ADawnRunFadeFX* SpawnFade(UWorld* World, const FVector& Where)
	{
		if (!IsCosmetic(World)) { return nullptr; }
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<ADawnRunFadeFX>(ADawnRunFadeFX::StaticClass(), FTransform(Where), P);
	}

	// Rings are drawn on the floor under the point, so a ring started at chest height still reads.
	FVector OnFloor(UWorld* World, const FVector& Where)
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunRingFloor), false);
		Q.bTraceComplex = false;
		// Object-type query: only level geometry, never the pawn standing on the spot.
		if (World->LineTraceSingleByObjectType(Hit, Where + FVector(0, 0, 50.f), Where - FVector(0, 0, 400.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
		{
			return Hit.ImpactPoint;
		}
		return Where;
	}

	int32 LiveDust = 0;
}

void DawnRunFeel::Ring(UWorld* World, const FVector& Where, float Radius, const FColor& InColor, float Life, bool bWarning)
{
	if (!IsCosmetic(World)) { return; }
	const FVector Floor = OnFloor(World, Where);
	if (ADawnRunFadeFX* FX = SpawnFade(World, Floor))
	{
		// Glow colours are HDR: x6 so they bloom.
		const FLinearColor C = FLinearColor(InColor) * 6.f;
		if (bWarning)
		{
			// A warning holds its final size and flickers, so you can read where not to stand.
			FX->InitRing(Radius, Radius, 18.f, C, Life, true);
		}
		else
		{
			FX->InitRing(Radius * 0.2f, Radius, 14.f, C, Life, false);
		}
	}
}

void DawnRunFeel::Explosion(UWorld* World, const FVector& Where, float Radius)
{
	if (!IsCosmetic(World)) { return; }
	if (ADawnRunFadeFX* Flash = SpawnFade(World, Where))
	{
		Flash->InitBall(Radius * 0.3f, Radius * 1.1f, FLinearColor(14.f, 6.f, 1.5f), 0.35f, FVector::ZeroVector);
	}
	Ring(World, Where, Radius, FColor(255, 140, 40), 0.5f, false);
	for (int32 i = 0; i < 6; ++i)
	{
		const FVector Dir = FMath::VRand().GetSafeNormal2D() + FVector(0, 0, 0.3f);
		DustPuff(World, OnFloor(World, Where) + FVector(0, 0, 40.f), FMath::FRandRange(120.f, 220.f), Dir * FMath::FRandRange(150.f, 350.f));
	}
	// A brief, bright light so the room lights up with the blast.
	if (ADawnRunFadeFX* Holder = SpawnFade(World, Where + FVector(0, 0, 60.f)))
	{
		Holder->InitLightFlash(Radius * 2.5f, FLinearColor(1.f, 0.55f, 0.2f), 60000.f, 0.4f);
	}
}

void DawnRunFeel::DustPuff(UWorld* World, const FVector& Where, float Size, const FVector& Drift)
{
	if (!IsCosmetic(World)) { return; }
	// A budget, so a firefight in the wind does not pile up hundreds of puffs.
	LiveDust = 0;
	for (TActorIterator<ADawnRunFadeFX> It(World); It; ++It) { ++LiveDust; }
	if (LiveDust > 60) { return; }
	if (ADawnRunFadeFX* FX = SpawnFade(World, Where))
	{
		// Dim: it is lit by the night, not glowing (unlit material, fixed exposure).
		FX->InitBall(Size * 0.4f, Size, FLinearColor(0.11f, 0.1f, 0.085f), FMath::FRandRange(0.9f, 1.6f), Drift);
	}
}

DawnRunFeel::ESurface DawnRunFeel::SurfaceUnder(UWorld* World, const FVector& At, const AActor* Ignore)
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunStep), false, Ignore);
	if (!World || !World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 20.f), At - FVector(0, 0, 150.f), ECC_Visibility, Q))
	{
		return ESurface::Concrete;
	}
	const UPrimitiveComponent* C = Hit.GetComponent();
	const UMaterialInterface* M = C ? C->GetMaterial(0) : nullptr;
	const FString Name = M ? M->GetName() : FString();
	const FString Owner = Hit.GetActor() ? Hit.GetActor()->GetName() : FString();
	if (Name.Contains(TEXT("Metal")) || Owner.Contains(TEXT("Wreck")) || Owner.Contains(TEXT("Bridge")) || Owner.Contains(TEXT("Vent")) || Owner.Contains(TEXT("Lift")))
	{
		return ESurface::Metal;
	}
	if (Name.Contains(TEXT("Floor")) || Name.Contains(TEXT("Tile")))
	{
		return ESurface::Tile;
	}
	return ESurface::Concrete;
}

void DawnRunFeel::Footstep(UWorld* World, const FVector& Feet, ESurface Surface, float Volume, float Pitch)
{
	const TCHAR* Name = Surface == ESurface::Metal ? TEXT("S_Step_Metal") : Surface == ESurface::Tile ? TEXT("S_Step_Tile") : TEXT("S_Step_Concrete");
	DawnRunFX::Sound(World, Name, Feet, Volume, Pitch, 6);
}

// ---------------------------------------------------------------------------------------------------------
// Casings and impacts

namespace
{
	TArray<TWeakObjectPtr<UDecalComponent>> Holes;
	constexpr int32 MaxHoles = 80;

	UMaterialInterface* LoadMatOnce(const TCHAR* Path)
	{
		static TMap<FString, TStrongObjectPtr<UMaterialInterface>> Cache;
		if (TStrongObjectPtr<UMaterialInterface>* F = Cache.Find(Path)) { return F->Get(); }
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Cache.Add(Path, TStrongObjectPtr<UMaterialInterface>(M));
		return M;
	}

	UMaterialInterface* BrassMaterial(bool bShell)
	{
		static TStrongObjectPtr<UMaterialInstanceDynamic> Brass;
		static TStrongObjectPtr<UMaterialInstanceDynamic> Red;
		TStrongObjectPtr<UMaterialInstanceDynamic>& Slot = bShell ? Red : Brass;
		if (!Slot.IsValid())
		{
			UMaterialInterface* Parent = LoadMatOnce(TEXT("/Game/Materials/M_Prop.M_Prop"));
			if (!Parent) { Parent = LoadMatOnce(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")); }
			if (!Parent) { return nullptr; }
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, GetTransientPackage());
			M->SetVectorParameterValue(TEXT("Color"), bShell ? FLinearColor(0.5f, 0.04f, 0.03f) : FLinearColor(0.8f, 0.55f, 0.2f));
			M->SetScalarParameterValue(TEXT("Roughness"), 0.3f);
			M->SetScalarParameterValue(TEXT("Metallic"), bShell ? 0.f : 1.f);
			Slot.Reset(M);
		}
		return Slot.Get();
	}

	UStaticMesh* ShapeMesh(const TCHAR* Name)
	{
		static TMap<FString, TStrongObjectPtr<UStaticMesh>> Cache;
		if (TStrongObjectPtr<UStaticMesh>* F = Cache.Find(Name)) { return F->Get(); }
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
		Cache.Add(Name, TStrongObjectPtr<UStaticMesh>(M));
		return M;
	}
}

void DawnRunFeel::Shell(UWorld* World, const FVector& Port, const FVector& Right, bool bShotgunShell)
{
	if (!IsCosmetic(World)) { return; }
	if (ADawnRunFadeFX* FX = SpawnFade(World, Port))
	{
		const FVector Vel = Right * FMath::FRandRange(180.f, 280.f) + FVector(0, 0, FMath::FRandRange(160.f, 260.f)) - FVector::CrossProduct(Right, FVector::UpVector) * FMath::FRandRange(-40.f, 20.f);
		const FVector Size = bShotgunShell ? FVector(2.f, 2.f, 6.5f) : FVector(1.f, 1.f, 3.f);
		FX->InitDebris(ShapeMesh(TEXT("Cylinder")), Size, BrassMaterial(bShotgunShell), Vel, 1.4f, true, false);
	}
	// The casing lands a moment later.
	FTimerHandle T;
	TWeakObjectPtr<UWorld> W = World;
	const FVector Where = Port - FVector(0, 0, 140.f);
	World->GetTimerManager().SetTimer(T, FTimerDelegate::CreateLambda([W, Where]()
	{
		if (W.IsValid()) { DawnRunFX::Sound(W.Get(), TEXT("S_Step_Metal"), Where, 0.12f, 2.6f, 6); }
	}), FMath::FRandRange(0.45f, 0.6f), false);
}

void DawnRunFeel::Impact(UWorld* World, const FHitResult& Hit, const FVector& ShotDir)
{
	if (!IsCosmetic(World) || !Hit.bBlockingHit) { return; }
	const FVector N = Hit.ImpactNormal;
	const ESurface Surface = SurfaceUnder(World, Hit.ImpactPoint + N * 5.f, nullptr);
	const UPrimitiveComponent* C = Hit.GetComponent();
	const FString Mat = (C && C->GetMaterial(0)) ? C->GetMaterial(0)->GetName() : FString();
	const bool bMetal = Surface == ESurface::Metal || Mat.Contains(TEXT("Metal")) || Mat.Contains(TEXT("Chrome")) || Mat.Contains(TEXT("Fence")) || Mat.Contains(TEXT("CarPaint"));
	const FVector Bounce = FMath::GetReflectionVector(ShotDir.GetSafeNormal(), N);

	// Sparks: bright, fast, falling (more off metal).
	const int32 Sparks = bMetal ? 7 : 2;
	for (int32 i = 0; i < Sparks; ++i)
	{
		if (ADawnRunFadeFX* FX = SpawnFade(World, Hit.ImpactPoint + N * 2.f))
		{
			const FVector V = FMath::VRandCone(Bounce, FMath::DegreesToRadians(35.f)) * FMath::FRandRange(400.f, 1000.f);
			FX->InitDebris(ShapeMesh(TEXT("Sphere")), FVector(1.2f), nullptr, V, FMath::FRandRange(0.15f, 0.35f), true, true);
		}
	}
	// Chips and a puff of dust off stone, plaster and floors.
	if (!bMetal)
	{
		DustPuff(World, Hit.ImpactPoint + N * 6.f, FMath::FRandRange(26.f, 40.f), N * 60.f);
		for (int32 i = 0; i < 3; ++i)
		{
			if (ADawnRunFadeFX* FX = SpawnFade(World, Hit.ImpactPoint + N * 2.f))
			{
				const FVector V = FMath::VRandCone(N, FMath::DegreesToRadians(50.f)) * FMath::FRandRange(150.f, 380.f);
				FX->InitDebris(ShapeMesh(TEXT("Cube")), FVector(FMath::FRandRange(0.8f, 1.6f)), C ? C->GetMaterial(0) : nullptr, V, 0.8f, true, false);
			}
		}
	}

	// Bullet hole that fades after a while (budgeted, oldest first).
	if (UMaterialInterface* HoleMat = LoadMatOnce(TEXT("/Game/Materials/M_BulletHole.M_BulletHole")))
	{
		FRotator Rot = (-N).Rotation();
		Rot.Roll = FMath::FRandRange(-180.f, 180.f);
		const float Size = FMath::FRandRange(3.f, 4.5f);
		if (UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(World, HoleMat, FVector(4.f, Size, Size), Hit.ImpactPoint, Rot, 0.f))
		{
			D->SetFadeOut(20.f, 5.f, true);
			D->SetFadeScreenSize(0.001f);
			Holes.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& H) { return !H.IsValid(); });
			Holes.Add(D);
			while (Holes.Num() > MaxHoles)
			{
				if (UDecalComponent* Old = Holes[0].Get()) { Old->DestroyComponent(); }
				Holes.RemoveAt(0);
			}
		}
	}
	DawnRunFX::Sound(World, bMetal ? TEXT("S_Step_Metal") : TEXT("S_Step_Concrete"), Hit.ImpactPoint, 0.35f, bMetal ? 2.2f : 1.8f, 6);
}
