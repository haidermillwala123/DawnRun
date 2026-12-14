#include "DawnRunVisuals.h"
#include "Camera/CameraComponent.h"

#include "DawnRunMarker.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/StrongObjectPtr.h"

// ---------------------------------------------------------------------------------------------------------
// DawnRunArt

namespace
{
	template <typename T>
	T* Cached(const FString& Path)
	{
		static TMap<FString, TStrongObjectPtr<UObject>> Cache;
		if (TStrongObjectPtr<UObject>* Found = Cache.Find(Path)) { return Cast<T>(Found->Get()); }
		// Quiet lookup: a missing mesh is expected until build_meshes.py has run.
		T* Obj = FindObject<T>(nullptr, *Path);
		if (!Obj) { Obj = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }
		Cache.Add(Path, TStrongObjectPtr<UObject>(Obj));
		return Obj;
	}

	void Quiet(UPrimitiveComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetGenerateOverlapEvents(false);
	}

	float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	// 0 -> 1 over [A, B]
	float Ramp(float T, float A, float B) { return Ease((T - A) / FMath::Max(B - A, 1e-3f)); }
}

UStaticMesh* DawnRunArt::Mesh(const TCHAR* Name)
{
	return Cached<UStaticMesh>(FString::Printf(TEXT("/Game/Meshes/%s.%s"), Name, Name));
}

UStaticMesh* DawnRunArt::Basic(const TCHAR* Shape)
{
	return Cached<UStaticMesh>(FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape));
}

UMaterialInstanceDynamic* DawnRunArt::Paint(UObject* Outer, const FLinearColor& Color, float Roughness, float Metallic)
{
	UMaterialInterface* Parent = Cached<UMaterialInterface>(TEXT("/Game/Materials/M_Prop.M_Prop"));
	const bool bProp = Parent != nullptr;
	if (!Parent) { Parent = Cached<UMaterialInterface>(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")); }
	if (!Parent) { return nullptr; }
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, Outer);
	M->SetVectorParameterValue(TEXT("Color"), Color);
	if (bProp)
	{
		M->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		M->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	}
	return M;
}

UMaterialInstanceDynamic* DawnRunArt::Glow(UObject* Outer, const FLinearColor& Color, float Strength)
{
	UMaterialInterface* Parent = Cached<UMaterialInterface>(TEXT("/Game/Materials/M_Emissive.M_Emissive"));
	if (!Parent) { return Paint(Outer, Color); }
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, Outer);
	M->SetVectorParameterValue(TEXT("Color"), Color);
	M->SetScalarParameterValue(TEXT("Strength"), Strength);
	return M;
}

float DawnRunArt::FitScale(const UStaticMesh* M, int32 Axis, float Want)
{
	if (!M) { return 1.f; }
	const FVector Size = M->GetBoundingBox().GetSize();
	const float Have = Axis == 0 ? Size.X : (Axis == 1 ? Size.Y : Size.Z);
	return Have > 0.01f ? Want / Have : 1.f;
}

const TCHAR* DawnRunArt::GunMeshName(EWeapon W)
{
	switch (W)
	{
	case EWeapon::SMG:           return TEXT("SM_Gun_SMG");
	case EWeapon::Shotgun:       return TEXT("SM_Gun_Shotgun");
	case EWeapon::MarksmanRifle: return TEXT("SM_Gun_Marksman");
	case EWeapon::LMG:           return TEXT("SM_Gun_LMG");
	case EWeapon::Magnum:        return TEXT("SM_Gun_Magnum");
	case EWeapon::AutoShotgun:   return TEXT("SM_Gun_AutoShotgun");
	case EWeapon::Sniper:        return TEXT("SM_Gun_Sniper");
	case EWeapon::MachinePistol: return TEXT("SM_Gun_Pistol");
	default:                     return TEXT("SM_Gun_Rifle");
	}
}

const TCHAR* DawnRunArt::MagMeshName(EWeapon W)
{
	switch (W)
	{
	case EWeapon::SMG:           return TEXT("SM_Mag_SMG");
	case EWeapon::Shotgun:       return TEXT("SM_Mag_Shotgun");
	case EWeapon::LMG:           return TEXT("SM_Mag_LMG");
	case EWeapon::AutoShotgun:   return TEXT("SM_Mag_AutoShotgun");
	case EWeapon::MachinePistol: return TEXT("SM_Mag_SMG");
	case EWeapon::AssaultRifle:  return TEXT("SM_Mag_Rifle");
	default:                     return nullptr;   // marksman, sniper, magnum: no separate magazine
	}
}

float DawnRunArt::GunLength(EWeapon W)
{
	switch (W)
	{
	case EWeapon::SMG:           return 52.f;
	case EWeapon::Shotgun:       return 92.f;
	case EWeapon::MarksmanRifle: return 98.f;
	case EWeapon::LMG:           return 104.f;
	case EWeapon::Magnum:        return 32.f;
	case EWeapon::AutoShotgun:   return 86.f;
	case EWeapon::Sniper:        return 116.f;
	case EWeapon::MachinePistol: return 26.f;
	default:                     return 80.f;
	}
}

// ---------------------------------------------------------------------------------------------------------
// UDawnRunPuppet

UDawnRunPuppet::UDawnRunPuppet()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);
}

USceneComponent* UDawnRunPuppet::Joint(USceneComponent* Parent, const FName& Name, const FVector& Loc)
{
	USceneComponent* J = NewObject<USceneComponent>(GetOwner(), Name);
	J->SetupAttachment(Parent);
	J->SetRelativeLocation(Loc);
	J->RegisterComponent();
	return J;
}

UStaticMeshComponent* UDawnRunPuppet::Part(USceneComponent* Parent, const TCHAR* MeshName, const TCHAR* FallbackShape, const FVector& FallbackScale, float FitZ, int32 Axis)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner());
	C->SetupAttachment(Parent);
	Quiet(C);
	C->SetOwnerNoSee(bHideFromOwner);
	C->bCastDynamicShadow = true;
	if (UStaticMesh* M = DawnRunArt::Mesh(MeshName))
	{
		C->SetStaticMesh(M);
		C->SetRelativeScale3D(FVector(DawnRunArt::FitScale(M, Axis, FMath::Abs(FitZ))));
		C->ComponentTags.Add(TEXT("Imported"));
	}
	else
	{
		// Engine shapes are 100 cm and centred: shift so the shape hangs from (or rises from) the joint.
		C->SetStaticMesh(DawnRunArt::Basic(FallbackShape));
		C->SetRelativeScale3D(FallbackScale / 100.f);
		const float Half = FallbackScale.Z * 0.5f;
		C->SetRelativeLocation(FVector(0.f, 0.f, FitZ < 0.f ? Half : -Half));
	}
	C->RegisterComponent();
	Parts.Add(C);
	return C;
}

void UDawnRunPuppet::Paint(UStaticMeshComponent* C, bool bImported)
{
	if (!C || Paints.Num() < 3) { return; }
	if (bImported)
	{
		for (int32 i = 0; i < FMath::Min(3, C->GetNumMaterials()); ++i) { C->SetMaterial(i, Paints[i]); }
	}
}

void UDawnRunPuppet::Build(EStyle InStyle, float HalfHeight, const FLinearColor& Skin, const FLinearColor& Cloth, const FLinearColor& Detail)
{
	Style = InStyle;
	Seed = FMath::FRandRange(0.f, 100.f);
	if (Paints.Num() < 3)
	{
		Paints.Add(DawnRunArt::Paint(this, Skin, 0.7f));
		Paints.Add(DawnRunArt::Paint(this, Cloth, 0.85f));
		Paints.Add(DawnRunArt::Paint(this, Detail, 0.5f, 0.2f));
	}
	else
	{
		if (Paints[0]) { Paints[0]->SetVectorParameterValue(TEXT("Color"), Skin); }
		if (Paints[1]) { Paints[1]->SetVectorParameterValue(TEXT("Color"), Cloth); }
		if (Paints[2]) { Paints[2]->SetVectorParameterValue(TEXT("Color"), Detail); }
	}
	if (Torso) { return; }   // already built: repainted above

	Height = HalfHeight * 2.f / 180.f;
	const float H = Height;
	// Design body: hips 88 cm up, torso 64, head 25; shoulders 22 out at 52 above the hips.
	HipsBaseZ = -HalfHeight + 88.f * H;
	Hips = Joint(this, TEXT("PuppetHips"), FVector(0.f, 0.f, HipsBaseZ));
	Spine = Joint(Hips, TEXT("PuppetSpine"), FVector::ZeroVector);
	Torso = Part(Spine, TEXT("SM_Body_Torso"), TEXT("Cylinder"), FVector(34.f, 42.f, 62.f) * H, -64.f * H);
	Neck = Joint(Spine, TEXT("PuppetNeck"), FVector(0.f, 0.f, 60.f * H));
	Head = Part(Neck, TEXT("SM_Body_Head"), TEXT("Sphere"), FVector(24.f, 22.f, 26.f) * H, -25.f * H);

	auto Arm = [this, H](TObjectPtr<USceneComponent>& Shoulder, TObjectPtr<USceneComponent>& Elbow, float Side, const TCHAR* Name)
	{
		Shoulder = Joint(Spine, *FString::Printf(TEXT("PuppetShoulder%s"), Name), FVector(0.f, 22.f * Side * H, 52.f * H));
		Part(Shoulder, TEXT("SM_Body_UpperArm"), TEXT("Cylinder"), FVector(13.f, 13.f, 30.f) * H, 37.f * H);
		Elbow = Joint(Shoulder, *FString::Printf(TEXT("PuppetElbow%s"), Name), FVector(0.f, 0.f, -30.f * H));
		Part(Elbow, TEXT("SM_Body_Forearm"), TEXT("Cylinder"), FVector(10.f, 10.f, 36.f) * H, 40.f * H);
	};
	Arm(ShoulderL, ElbowL, -1.f, TEXT("L"));
	Arm(ShoulderR, ElbowR, 1.f, TEXT("R"));

	auto Leg = [this, H](TObjectPtr<USceneComponent>& Hip, TObjectPtr<USceneComponent>& Knee, float Side, const TCHAR* Name)
	{
		Hip = Joint(Hips, *FString::Printf(TEXT("PuppetHip%s"), Name), FVector(0.f, 10.f * Side * H, 0.f));
		Part(Hip, TEXT("SM_Body_Thigh"), TEXT("Cylinder"), FVector(17.f, 17.f, 42.f) * H, 42.f * H);
		Knee = Joint(Hip, *FString::Printf(TEXT("PuppetKnee%s"), Name), FVector(0.f, 0.f, -42.f * H));
		Part(Knee, TEXT("SM_Body_Shin"), TEXT("Cylinder"), FVector(13.f, 13.f, 46.f) * H, 48.f * H);
	};
	Leg(HipL, KneeL, -1.f, TEXT("L"));
	Leg(HipR, KneeR, 1.f, TEXT("R"));

	// Paint: imported parts use their three slots; engine shapes get one colour each.
	for (UStaticMeshComponent* C : Parts)
	{
		const bool bImported = C->ComponentTags.Contains(TEXT("Imported"));
		if (bImported) { Paint(C, true); }
		else
		{
			const bool bSkin = C == Head || C->GetAttachParent() == ElbowL || C->GetAttachParent() == ElbowR;
			C->SetMaterial(0, Paints[bSkin ? 0 : 1]);
		}
	}
}

void UDawnRunPuppet::SetHeldGun(EWeapon W, const FLinearColor& Accent)
{
	if (!ElbowR) { return; }
	UStaticMesh* M = DawnRunArt::Mesh(DawnRunArt::GunMeshName(W));
	if (!HeldGun)
	{
		HeldGun = NewObject<UStaticMeshComponent>(GetOwner());
		HeldGun->SetupAttachment(ElbowR);
		Quiet(HeldGun);
		HeldGun->SetOwnerNoSee(bHideFromOwner);
		HeldGun->RegisterComponent();
	}
	const float Len = DawnRunArt::GunLength(W) * Height;
	if (M)
	{
		HeldGun->SetStaticMesh(M);
		HeldGun->SetRelativeScale3D(FVector(DawnRunArt::FitScale(M, 0, Len)));
		HeldGun->SetMaterial(0, DawnRunArt::Paint(this, FLinearColor(0.03f, 0.03f, 0.035f), 0.35f, 0.9f));
		HeldGun->SetMaterial(1, DawnRunArt::Paint(this, FLinearColor(0.07f, 0.07f, 0.065f), 0.6f));
		HeldGun->SetMaterial(2, DawnRunArt::Paint(this, Accent, 0.5f));
		HeldGun->SetMaterial(3, DawnRunArt::Glow(this, FLinearColor(1.f, 0.1f, 0.05f), 6.f));
		// The forearm hangs down its -Z; the grip sits in the hand at its end, the barrel along the forearm's
		// forward-pointing direction once the arm is raised.
		HeldGun->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -36.f * Height), FRotator(-90.f, 0.f, 0.f));
	}
	else
	{
		HeldGun->SetStaticMesh(DawnRunArt::Basic(TEXT("Cube")));
		HeldGun->SetRelativeScale3D(FVector(Len, 6.f, 9.f) / 100.f);
		HeldGun->SetMaterial(0, DawnRunArt::Paint(this, FLinearColor(0.04f, 0.04f, 0.045f), 0.4f, 0.8f));
		HeldGun->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -36.f * Height - Len * 0.3f), FRotator(-90.f, 0.f, 0.f));
	}
}

void UDawnRunPuppet::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Torso || bDead || !GetOwner()) { return; }

	const FVector Vel = GetOwner()->GetVelocity();
	const float Speed = Vel.Size2D() / FMath::Max(GetComponentScale().X, 0.1f);
	float Stride = 150.f, RunSpeed = 600.f, Lean = 4.f, Swing = 32.f;
	switch (Style)
	{
	case EStyle::Walker:  Stride = 85.f;  RunSpeed = 170.f; Lean = 16.f; Swing = 22.f; break;
	case EStyle::Runner:  Stride = 150.f; RunSpeed = 470.f; Lean = 26.f; Swing = 42.f; break;
	case EStyle::Brute:   Stride = 115.f; RunSpeed = 300.f; Lean = 22.f; Swing = 26.f; break;
	case EStyle::Grabber: Stride = 135.f; RunSpeed = 400.f; Lean = 32.f; Swing = 36.f; break;
	default: break;
	}
	const float A = FMath::Clamp(Speed / RunSpeed, 0.f, 1.3f);
	Phase += DeltaTime * Speed / (Stride * Height) * PI;
	const float S = FMath::Sin(Phase);
	const float C = FMath::Cos(Phase);
	const float Time = GetWorld()->GetTimeSeconds() + Seed;

	// Attack lunge: wind up, strike, recover (0.45 s).
	AttackTime += DeltaTime;
	const float Atk = AttackTime < 0.45f ? FMath::Sin(AttackTime / 0.45f * PI) : 0.f;

	// Hero aim: arms and head follow the view pitch.
	float Aim = 0.f;
	if (const APawn* P = Cast<APawn>(GetOwner())) { Aim = FRotator::NormalizeAxis(P->GetBaseAimRotation().Pitch); }

	// --- Legs (pitch + swings a hanging limb forward; knees bend back = negative pitch)
	const bool bZombie = Style != EStyle::Hero;
	const float Limp = Style == EStyle::Walker ? 0.45f : 1.f;   // walkers drag the right leg
	HipL->SetRelativeRotation(FRotator(S * Swing * A, 0.f, 0.f));
	HipR->SetRelativeRotation(FRotator(-S * Swing * A * Limp, 0.f, Style == EStyle::Walker ? 4.f : 0.f));
	KneeL->SetRelativeRotation(FRotator(-FMath::Max(0.f, -C) * 55.f * A - 4.f, 0.f, 0.f));
	KneeR->SetRelativeRotation(FRotator(-FMath::Max(0.f, C) * 55.f * A * Limp - 4.f, 0.f, 0.f));

	// --- Hips bob and torso lean / sway (spine pitch - leans forward)
	const float Bob = -FMath::Abs(C) * 3.f * A * Height;
	Hips->SetRelativeLocation(FVector(Atk * 12.f, 0.f, HipsBaseZ));
	Lurch = FMath::FInterpTo(Lurch, bZombie ? FMath::PerlinNoise1D(Time * 0.8f) * 10.f : 0.f, DeltaTime, 2.f);
	Spine->SetRelativeLocation(FVector(0.f, 0.f, Bob));
	Spine->SetRelativeRotation(FRotator(-(Lean + 6.f * A + Atk * 22.f), S * 5.f * A, S * (bZombie ? 7.f : 3.f) * A + Lurch * 0.4f));

	// --- Arms
	if (!bZombie)
	{
		// Rifle held at the shoulder: right hand on the grip, left hand forward on the handguard.
		const float Breath = FMath::Sin(Time * 1.6f) * 1.5f;
		ShoulderR->SetRelativeRotation(FRotator(55.f + Aim * 0.8f + Breath, 10.f, 0.f));
		ElbowR->SetRelativeRotation(FRotator(35.f, 0.f, 0.f));
		ShoulderL->SetRelativeRotation(FRotator(62.f + Aim * 0.8f + Breath, 28.f, 0.f));
		ElbowL->SetRelativeRotation(FRotator(38.f, 0.f, 0.f));
	}
	else if (Style == EStyle::Runner)
	{
		ShoulderL->SetRelativeRotation(FRotator(25.f - S * 55.f * A + Atk * 70.f, 0.f, -10.f));
		ShoulderR->SetRelativeRotation(FRotator(25.f + S * 55.f * A + Atk * 70.f, 0.f, 10.f));
		ElbowL->SetRelativeRotation(FRotator(60.f, 0.f, 0.f));
		ElbowR->SetRelativeRotation(FRotator(60.f, 0.f, 0.f));
	}
	else if (Style == EStyle::Brute)
	{
		// Heavy arms hanging wide of the bulk, swinging; the attack is a two-handed overhead smash.
		ShoulderL->SetRelativeRotation(FRotator(10.f - S * 22.f * A + Atk * 140.f, 0.f, -16.f));
		ShoulderR->SetRelativeRotation(FRotator(10.f + S * 22.f * A + Atk * 140.f, 0.f, 16.f));
		ElbowL->SetRelativeRotation(FRotator(20.f + Atk * 30.f, 0.f, 0.f));
		ElbowR->SetRelativeRotation(FRotator(20.f + Atk * 30.f, 0.f, 0.f));
	}
	else
	{
		// The classic shamble: both arms reaching for you, each drifting on its own.
		const float DriftL = FMath::PerlinNoise1D(Time * 0.9f) * 12.f;
		const float DriftR = FMath::PerlinNoise1D(Time * 0.9f + 37.f) * 12.f;
		const float Reach = (Style == EStyle::Grabber ? 108.f : 96.f) + Lean * 0.5f;   // offsets the torso lean
		ShoulderL->SetRelativeRotation(FRotator(Reach + DriftL + Atk * 30.f, -6.f, -4.f));
		ShoulderR->SetRelativeRotation(FRotator(Reach + DriftR + Atk * 30.f, 6.f, 4.f));
		ElbowL->SetRelativeRotation(FRotator(12.f + Atk * -10.f, 0.f, 0.f));
		ElbowR->SetRelativeRotation(FRotator(18.f + Atk * -10.f, 0.f, 0.f));
	}

	// --- Head: heroes look where they aim; zombies loll and twitch.
	if (bZombie)
	{
		const float Twitch = FMath::PerlinNoise1D(Time * 6.f) > 0.6f ? FMath::PerlinNoise1D(Time * 30.f) * 10.f : 0.f;
		Neck->SetRelativeRotation(FRotator(8.f + Atk * 15.f, Twitch, 14.f + Lurch + FMath::Sin(Time * 0.7f) * 6.f));
	}
	else
	{
		Neck->SetRelativeRotation(FRotator(Aim * 0.5f, 0.f, 0.f));
	}

	// --- Downed (heroes): lie on the side.
	SetRelativeRotation(bDowned ? FRotator(80.f, 0.f, 0.f) : FRotator::ZeroRotator);
	SetRelativeLocation(bDowned ? FVector(0.f, 0.f, -60.f) : FVector::ZeroVector);
}

void UDawnRunPuppet::Ragdoll(const FVector& Dir, bool bHeadshot, float LifeSeconds)
{
	if (bDead) { return; }
	bDead = true;
	const FVector D = Dir.GetSafeNormal();
	for (UStaticMeshComponent* C : Parts)
	{
		if (!C) { continue; }
		const UBodySetup* Body = C->GetStaticMesh() ? C->GetStaticMesh()->GetBodySetup() : nullptr;
		if (!Body || Body->AggGeom.GetElementCount() == 0)
		{
			C->SetVisibility(false);   // no collision shape to fall with
			continue;
		}
		C->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		C->SetCollisionProfileName(TEXT("PhysicsActor"));
		C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		// Shots trace Visibility: corpses must not soak up bullets meant for the living.
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		C->SetSimulatePhysics(true);
		const bool bIsHead = C == Head;
		const float Push = bIsHead && bHeadshot ? 900.f : FMath::FRandRange(150.f, 350.f);
		C->AddImpulse(D * Push + FVector(0.f, 0.f, bIsHead && bHeadshot ? 450.f : FMath::FRandRange(40.f, 160.f)), NAME_None, true);
		C->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::FRandRange(90.f, 400.f));
	}
	if (HeldGun) { HeldGun->SetVisibility(false); }
}

// ---------------------------------------------------------------------------------------------------------
// UDawnRunGunRig

UDawnRunGunRig::UDawnRunGunRig()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;   // after the camera moved this frame
	SetIsReplicatedByDefault(false);
}

void UDawnRunGunRig::EnsureParts()
{
	if (Pivot) { return; }
	AActor* Owner = GetOwner();
	auto Make = [this, Owner](USceneComponent* Parent) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Parent);
		Quiet(C);
		C->SetOnlyOwnerSee(true);
		C->SetCastShadow(false);
		C->RegisterComponent();
		return C;
	};
	Pivot = NewObject<USceneComponent>(Owner, TEXT("GunRigPivot"));
	Pivot->SetupAttachment(this);
	Pivot->RegisterComponent();
	Gun = Make(Pivot);
	GunSk = NewObject<USkeletalMeshComponent>(Owner);
	GunSk->SetupAttachment(Gun);
	Quiet(GunSk);
	GunSk->SetOnlyOwnerSee(true);
	GunSk->SetCastShadow(false);
	GunSk->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	GunSk->SetVisibility(false);
	GunSk->RegisterComponent();
	Mag = Make(Gun);
	HandR = Make(Pivot);
	HandL = Make(Pivot);
	Flash = Make(Gun);
	Flash->SetStaticMesh(DawnRunArt::Basic(TEXT("Sphere")));
	if (UMaterialInterface* Tracer = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Tracer.M_Tracer")))
	{
		FlashMID = UMaterialInstanceDynamic::Create(Tracer, this);
		Flash->SetMaterial(0, FlashMID);
	}
	Flash->SetVisibility(false);

	// Combat knife (built from basic shapes like the old block guns): a steel blade on a dark grip,
	// held edge forward in the right hand. Hidden until the knife is drawn.
	Blade = Make(Pivot);
	Handle = Make(Pivot);
	Blade->SetStaticMesh(DawnRunArt::Basic(TEXT("Cube")));
	Blade->SetRelativeScale3D(FVector(0.2f, 0.008f, 0.032f));
	Blade->SetRelativeLocation(FVector(17.f, 0.f, 1.f));
	Blade->SetMaterial(0, DawnRunArt::Paint(this, FLinearColor(0.55f, 0.56f, 0.58f), 0.22f, 1.f));
	Handle->SetStaticMesh(DawnRunArt::Basic(TEXT("Cube")));
	Handle->SetRelativeScale3D(FVector(0.11f, 0.026f, 0.034f));
	Handle->SetRelativeLocation(FVector(1.5f, 0.f, 0.f));
	Handle->SetMaterial(0, DawnRunArt::Paint(this, FLinearColor(0.03f, 0.028f, 0.025f), 0.8f));
	Blade->SetVisibility(false);
	Handle->SetVisibility(false);

	// Gloved hands and forearms, from the body set (dark tactical gloves, sleeves in cloth colour).
	UStaticMesh* Forearm = DawnRunArt::Mesh(TEXT("SM_Body_Forearm"));
	for (UStaticMeshComponent* Hand : { HandR.Get(), HandL.Get() })
	{
		if (Forearm)
		{
			Hand->SetStaticMesh(Forearm);
			Hand->SetRelativeScale3D(FVector(DawnRunArt::FitScale(Forearm, 2, 40.f)));
			Hand->SetMaterial(0, DawnRunArt::Paint(this, FLinearColor(0.035f, 0.033f, 0.03f), 0.8f));   // glove
			Hand->SetMaterial(1, DawnRunArt::Paint(this, FLinearColor(0.09f, 0.1f, 0.085f), 0.9f));     // sleeve
			Hand->SetMaterial(2, DawnRunArt::Paint(this, FLinearColor(0.05f, 0.05f, 0.05f), 0.6f));
		}
		else
		{
			Hand->SetVisibility(false);
		}
	}
	InitArms();
}

void UDawnRunGunRig::InitArms()
{
	USkeletalMesh* Mesh = Cached<USkeletalMesh>(TEXT("/Game/QuantumCharacter/Mesh/Modules/SKM_Arms.SKM_Arms"));
	if (!Mesh) { return; }
	Arms = NewObject<UPoseableMeshComponent>(GetOwner());
	Arms->SetupAttachment(Pivot);
	Quiet(Arms);
	Arms->SetOnlyOwnerSee(true);
	Arms->SetCastShadow(false);
	Arms->SetSkinnedAssetAndUpdate(Mesh);
	Arms->RegisterComponent();
	// Bone names differ between rigs (UE mannequin, Mixamo): match by name.
	auto Find = [this](std::initializer_list<const TCHAR*> Keys) -> FName
	{
		for (int32 i = 0; i < Arms->GetNumBones(); ++i)
		{
			const FString N = Arms->GetBoneName(i).ToString().ToLower();
			for (const TCHAR* K : Keys) { if (N == K) { return Arms->GetBoneName(i); } }
		}
		return NAME_None;
	};
	ArmBones[0] = Find({ TEXT("upperarm_r"), TEXT("rightarm"), TEXT("mixamorig:rightarm") });
	ArmBones[1] = Find({ TEXT("lowerarm_r"), TEXT("rightforearm"), TEXT("mixamorig:rightforearm") });
	ArmBones[2] = Find({ TEXT("hand_r"), TEXT("righthand"), TEXT("mixamorig:righthand") });
	ArmBones[3] = Find({ TEXT("upperarm_l"), TEXT("leftarm"), TEXT("mixamorig:leftarm") });
	ArmBones[4] = Find({ TEXT("lowerarm_l"), TEXT("leftforearm"), TEXT("mixamorig:leftforearm") });
	ArmBones[5] = Find({ TEXT("hand_l"), TEXT("lefthand"), TEXT("mixamorig:lefthand") });
	for (int32 i = 0; i < 6; ++i)
	{
		if (ArmBones[i].IsNone())
		{
			UE_LOG(LogTemp, Warning, TEXT("DawnRun: arms mesh bone %d not found (%d bones, first %s); using block forearms"),
				i, Arms->GetNumBones(), Arms->GetNumBones() > 0 ? *Arms->GetBoneName(0).ToString() : TEXT("-"));
			Arms->DestroyComponent();
			Arms = nullptr;
			return;
		}
		ArmRef[i] = Arms->GetBoneTransformByName(ArmBones[i], EBoneSpaces::ComponentSpace);
	}
	bArms = true;
	HandR->SetVisibility(false);
	HandL->SetVisibility(false);
}

void UDawnRunGunRig::PoseArms(const FVector& RightWrist, const FVector& LeftWrist)
{
	constexpr float FingerCurl = 55.f;
	if (!bArms) { return; }
	// Face the rig's +X with the right arm on +Y (works whichever way the mesh was modelled), scaled up like
	// most shooters' view arms, shoulders a little below and behind the camera.
	constexpr float ArmScale = 1.4f;
	FRotator Rot(0.f, -90.f, 0.f);
	if (Rot.RotateVector(ArmRef[0].GetLocation()).Y < Rot.RotateVector(ArmRef[3].GetLocation()).Y) { Rot.Yaw = 90.f; }
	const FVector Mid = (ArmRef[0].GetLocation() + ArmRef[3].GetLocation()) * 0.5f;
	const FVector ShouldersCam(0.f, 0.f, -30.f);   // camera-local
	Arms->SetRelativeRotation(Rot);
	Arms->SetRelativeScale3D(FVector(ArmScale));
	Arms->SetRelativeLocation(ShouldersCam - BaseOffset - Rot.RotateVector(Mid) * ArmScale);

	const FTransform Rel = Arms->GetRelativeTransform();
	auto Solve = [&](int32 U, const FVector& TargetPivot, const FVector& PolePivot, float TwistDeg)
	{
		const FVector T = Rel.InverseTransformPosition(TargetPivot);
		const FVector Pole = Rel.InverseTransformVectorNoScale(PolePivot).GetSafeNormal();
		const FVector S = ArmRef[U].GetLocation(), E0 = ArmRef[U + 1].GetLocation(), H0 = ArmRef[U + 2].GetLocation();
		const float A = FVector::Dist(S, E0), B = FVector::Dist(E0, H0);
		FVector D = T - S;
		const float Dist = FMath::Clamp(D.Size(), FMath::Abs(A - B) + 1.f, (A + B) * 0.995f);
		D = D.GetSafeNormal();
		// Law of cosines: how far along the shoulder-wrist line the elbow sits, and how far off it.
		const float Along = (A * A + Dist * Dist - B * B) / (2.f * Dist);
		const float Off = FMath::Sqrt(FMath::Max(A * A - Along * Along, 0.f));
		const FVector P = (Pole - D * FVector::DotProduct(Pole, D)).GetSafeNormal();
		const FVector E = S + D * Along + P * Off;
		const FVector H = S + D * Dist;
		const FQuat QU = FQuat::FindBetweenNormals((E0 - S).GetSafeNormal(), (E - S).GetSafeNormal());
		const FQuat QL = FQuat::FindBetweenNormals((H0 - E0).GetSafeNormal(), (H - E).GetSafeNormal());
		Arms->SetBoneRotationByName(ArmBones[U], (QU * ArmRef[U].GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);
		Arms->SetBoneRotationByName(ArmBones[U + 1], (QL * ArmRef[U + 1].GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);
		// The T-pose hand is palm down: turn it about the forearm so it can wrap the gun.
		const FQuat Twist((H - E).GetSafeNormal(), FMath::DegreesToRadians(TwistDeg));
		Arms->SetBoneRotationByName(ArmBones[U + 2], (Twist * QL * ArmRef[U + 2].GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);
	};
	Solve(0, RightWrist, FVector(-0.3f, 0.7f, -1.f), 90.f);     // right elbow down and out; palm turned onto the grip
	Solve(3, LeftWrist, FVector(-0.2f, -0.6f, -1.f), 160.f);    // left elbow down and out; palm up under the handguard

	// Curl every finger joint (thumb less) so the hands hold rather than lie flat.
	const FReferenceSkeleton& RefSkel = Arms->GetSkinnedAsset()->GetRefSkeleton();
	for (int32 i = 0; i < Arms->BoneSpaceTransforms.Num() && i < RefSkel.GetNum(); ++i)
	{
		const FString N = RefSkel.GetBoneName(i).ToString().ToLower();
		const bool bThumb = N.Contains(TEXT("thumb"));
		if (!bThumb && !N.Contains(TEXT("index")) && !N.Contains(TEXT("middle")) && !N.Contains(TEXT("ring")) && !N.Contains(TEXT("pinky"))) { continue; }
		const FQuat Curl(FVector::YAxisVector, FMath::DegreesToRadians(bThumb ? 20.f : FingerCurl));
		Arms->BoneSpaceTransforms[i].SetRotation(RefSkel.GetRefBonePose()[i].GetRotation() * Curl);
	}
	Arms->MarkRefreshTransformDirty();
}

void UDawnRunGunRig::SetWeapon(EWeapon W, const FLinearColor& HeroColor)
{
	EnsureParts();
	if (W == Weapon) { return; }
	const bool bFirst = Weapon == EWeapon::None;
	Weapon = W;
	SwapAge = bFirst ? 10.f : 0.f;
	ReloadLength = 0.f;

	const FWeaponInfo& Info = GetWeaponInfo(W);
	Length = DawnRunArt::GunLength(W);
	const bool bPistol = W == EWeapon::Magnum || W == EWeapon::MachinePistol;
	GunOffset = bPistol ? FVector(38.f, 12.f, -17.f) : FVector(36.f, 15.f, -21.f);
	BaseOffset = bKnife ? FVector(32.f, 14.f, -17.f) : GunOffset;

	// Textured Fab guns where a pack has one: the rigged bullpup (own fire and reload clips) for the rifle and SMG,
	// the M1911 for both pistols. Facing: the bullpup is modelled along Y, the M1911 along X.
	constexpr float BullpupYaw = -90.f;
	constexpr float PistolYaw = 180.f;
	const bool bBullpup = W == EWeapon::AssaultRifle || W == EWeapon::SMG;
	USkeletalMesh* Bullpup = bBullpup ? Cached<USkeletalMesh>(TEXT("/Game/assault_rifle_bull/mesh/SKEL_assault_rifle_bullpup.SKEL_assault_rifle_bullpup")) : nullptr;
	UStaticMesh* M1911 = bPistol ? Cached<UStaticMesh>(TEXT("/Game/M1911/Meshes/NonRigged_M1911.NonRigged_M1911")) : nullptr;
	// Long guns from the Fab packs, own materials: the AK (modelled along Y, muzzle +Y) for the LMG and marksman rifle,
	// the pump shotgun (along X, muzzle +X) for both shotguns, the sniper pack (copy reduced 608k -> 24k tris) for the sniper.
	const TCHAR* FabPath = nullptr;
	float FabYaw = 0.f;
	if (W == EWeapon::LMG || W == EWeapon::MarksmanRifle) { FabPath = TEXT("/Game/Fab/Soviet_Assault_Rifle/AK47NoSubdiv.AK47NoSubdiv"); FabYaw = -90.f; }
	if (W == EWeapon::Shotgun || W == EWeapon::AutoShotgun) { FabPath = TEXT("/Game/Fab/SHOTGUN_W/T-SHOTGUN.T-SHOTGUN"); FabYaw = 0.f; }
	if (W == EWeapon::Sniper) { FabPath = TEXT("/Game/Fab/Sniper_Rifle/SM_Sniper_FP.SM_Sniper_FP"); FabYaw = 0.f; }
	UStaticMesh* Fab = FabPath ? Cached<UStaticMesh>(FabPath) : nullptr;
	GunSk->SetVisibility(Bullpup != nullptr && !bKnife);
	GunSk->Stop();
	Gun->SetRelativeRotation(FRotator::ZeroRotator);
	Gun->EmptyOverrideMaterials();
	float ForeX = bPistol ? 1.f : Length * 0.5f;

	UStaticMesh* M = (Bullpup || M1911 || Fab) ? nullptr : DawnRunArt::Mesh(DawnRunArt::GunMeshName(W));
	bHasModel = M != nullptr || Bullpup || M1911 || Fab;
	float S = 1.f;
	if (Bullpup)
	{
		// Grip at the rig origin (like the Blender guns): a bullpup's grip sits ~55% back from the muzzle.
		Gun->SetStaticMesh(nullptr);
		Gun->SetRelativeScale3D(FVector(1.f));
		Gun->SetRelativeLocation(FVector::ZeroVector);
		const FBoxSphereBounds B = Bullpup->GetBounds();
		const float BS = Length / FMath::Max(B.BoxExtent.Y * 2.f, 1.f);
		const FRotator Rot(0.f, BullpupYaw, 0.f);
		GunSk->SetSkeletalMesh(Bullpup);
		GunSk->SetRelativeRotation(Rot);
		GunSk->SetRelativeScale3D(FVector(BS));
		GunSk->SetRelativeLocation(FVector(-0.05f * Length, 0.f, 2.f) - Rot.RotateVector(B.Origin) * BS);
		Flash->SetRelativeLocation(FVector(0.45f * Length + 2.f, 0.f, 3.f));
		Flash->SetRelativeScale3D(FVector(0.16f, 0.1f, 0.1f));
		ForeX = Length * 0.28f;   // handguard is short on a bullpup
	}
	else if (M1911)
	{
		const FBox B = M1911->GetBoundingBox();
		S = Length / FMath::Max(B.GetSize().X, 1.f);
		Gun->SetStaticMesh(M1911);
		Gun->SetRelativeScale3D(FVector(S));
		Gun->SetRelativeRotation(FRotator(0.f, PistolYaw, 0.f));
		Gun->SetRelativeLocation(FVector::ZeroVector);
		const float TipX = PistolYaw == 0.f ? B.Max.X + 1.f : B.Min.X - 1.f;
		Flash->SetRelativeLocation(FVector(TipX, 0.f, B.Max.Z - 2.f));
		Flash->SetRelativeScale3D(FVector(0.16f, 0.1f, 0.1f) / FMath::Max(S, 0.01f));
	}
	else if (Fab)
	{
		// Turned to face +X, scaled to the gun's length, stock 35% behind the grip, bore ~5 cm above it.
		const FRotator Rot(0.f, FabYaw, 0.f);
		// The sniper pack also holds a tripod (slots 5-7, beside the rifle): hidden, and the rifle's own box used.
		const bool bSniper = W == EWeapon::Sniper;
		const FBox B = (bSniper ? FBox(FVector(-2224.f, -1687.f, 652.f), FVector(488.f, -1460.f, 1292.f)) : Fab->GetBoundingBox()).TransformBy(FTransform(Rot));
		S = Length / FMath::Max(B.GetSize().X, 1.f);
		Gun->SetStaticMesh(Fab);
		// The shotgun pack's own material renders white; Tools/make_shotgun_material.py rebuilds it from its textures.
		if (W == EWeapon::Shotgun || W == EWeapon::AutoShotgun)
		{
			if (UMaterialInterface* SG = Cached<UMaterialInterface>(TEXT("/Game/Materials/M_Shotgun_Fab.M_Shotgun_Fab"))) { Gun->SetMaterial(0, SG); }
		}
		if (bSniper)
		{
			UMaterialInterface* Hide = Cached<UMaterialInterface>(TEXT("/Game/Materials/M_Invisible.M_Invisible"));
			for (int32 i = 5; i <= 7; ++i) { Gun->SetMaterial(i, Hide); }
		}
		Gun->SetRelativeRotation(Rot);
		Gun->SetRelativeScale3D(FVector(S));
		Gun->SetRelativeLocation(FVector(-0.35f * Length - B.Min.X * S, -B.GetCenter().Y * S, 5.f - B.Max.Z * S));
		// Flash is in the gun's local (unrotated, unscaled) space.
		Flash->SetRelativeLocation(Rot.UnrotateVector(FVector(B.Max.X + 1.f, B.GetCenter().Y, B.Max.Z - 0.15f * B.GetSize().Z)));
		Flash->SetRelativeScale3D(FVector(0.16f, 0.1f, 0.1f) / FMath::Max(S, 0.01f));
		ForeX = Length * 0.3f;
	}
	else if (M)
	{
		S = DawnRunArt::FitScale(M, 0, Length);
		Gun->SetStaticMesh(M);
		Gun->SetRelativeScale3D(FVector(S));
		Gun->SetRelativeLocation(FVector::ZeroVector);
		Gun->SetMaterial(0, DawnRunArt::Paint(this, FLinearColor(0.025f, 0.025f, 0.028f), 0.32f, 0.95f));   // blued steel
		Gun->SetMaterial(1, DawnRunArt::Paint(this, Info.Color * 0.12f + FLinearColor(0.04f, 0.04f, 0.04f), 0.62f));  // polymer, tinted per gun
		const bool bWood = W == EWeapon::Shotgun || W == EWeapon::MarksmanRifle || W == EWeapon::Sniper;
		Gun->SetMaterial(2, DawnRunArt::Paint(this, bWood ? FLinearColor(0.2f, 0.09f, 0.035f) : HeroColor * 0.5f, bWood ? 0.45f : 0.5f));
		Gun->SetMaterial(3, DawnRunArt::Glow(this, FLinearColor(1.f, 0.08f, 0.04f), 12.f));   // red dot / sights
	}
	else
	{
		// No imported model yet: the old block gun, tinted.
		Gun->SetStaticMesh(DawnRunArt::Basic(TEXT("Cube")));
		Gun->SetRelativeScale3D(Info.GunScale);
		Gun->SetRelativeLocation(FVector(Length * 0.3f, 0.f, 4.f));
		Gun->SetMaterial(0, DawnRunArt::Paint(this, Info.Color * 0.35f, 0.4f, 0.6f));
	}

	// Magazine in the mag well (design units: cm in the Blender file, so they share the gun's scale).
	const TCHAR* MagName = DawnRunArt::MagMeshName(W);
	UStaticMesh* MagMesh = (M && MagName) ? DawnRunArt::Mesh(MagName) : nullptr;
	Mag->SetVisibility(MagMesh != nullptr);
	if (!MagMesh) { Mag->SetStaticMesh(nullptr); }   // else reload and knife-swap would show the last gun's mag
	if (MagMesh)
	{
		Mag->SetStaticMesh(MagMesh);
		Mag->SetMaterial(0, DawnRunArt::Paint(this, FLinearColor(0.03f, 0.03f, 0.03f), 0.4f, 0.8f));
		Mag->SetMaterial(1, DawnRunArt::Paint(this, FLinearColor(0.06f, 0.06f, 0.06f), 0.6f));
		MagHome = W == EWeapon::LMG ? FVector(8.f, 0.f, 0.f) : (W == EWeapon::Shotgun ? FVector(5.f, 0.f, 2.f) : FVector(11.f, 0.f, 3.f));
		Mag->SetRelativeLocation(MagHome);
		Mag->SetRelativeScale3D(FVector(1.f));
		// The shotgun's "mag" is a shell, only seen while loading.
		if (W == EWeapon::Shotgun) { Mag->SetVisibility(false); }
	}

	// Muzzle flash at the tip of the barrel (mesh-local units, then undo the gun's scale for its size).
	if (!Bullpup && !M1911 && !Fab)
	{
		const float Tip = M ? M->GetBoundingBox().Max.X : 50.f;
		Flash->SetRelativeLocation(FVector(Tip + 2.f, 0.f, M ? 6.5f : 0.f));
		Flash->SetRelativeScale3D(FVector(0.16f, 0.1f, 0.1f) / FMath::Max(M ? S : 1.f, 0.01f));
	}

	// Hands: right on the grip (forearm pointing back toward the camera), left on the handguard.
	// The forearm hangs down its -Z with the hand at the end; pitch past 90 points it forward and slightly up.
	const float HandLen = 36.f;
	const FRotator RightRot(100.f, -15.f, 0.f);   // forearm rises from a low elbow at the right
	HandR->SetRelativeRotation(RightRot);
	HandR->SetRelativeLocation(-RightRot.RotateVector(FVector(0.f, 0.f, -HandLen)) + FVector(0.f, 0.f, -3.f));
	const FVector Fore(ForeX, bPistol ? -2.f : 0.f, bPistol ? -4.f : 0.f);
	const FRotator LeftRot(95.f, 28.f, 0.f);
	HandL->SetRelativeRotation(LeftRot);
	HandL->SetRelativeLocation(Fore - LeftRot.RotateVector(FVector(0.f, 0.f, -HandLen)));
	// A gun picked up with the knife drawn stays on the back until the player switches to it.
	if (bKnife) { Gun->SetVisibility(false); GunSk->SetVisibility(false); Mag->SetVisibility(false); HandL->SetVisibility(false); }
	ArmFore = Fore;
	PoseArms(FVector(-5.f, 1.f, -6.f), bKnife ? FVector(-15.f, -30.f, -45.f) : Fore + FVector(-4.f, 1.f, -7.f));
	if (bArms) { HandR->SetVisibility(false); HandL->SetVisibility(false); }
}

void UDawnRunGunRig::SetKnife(bool bInKnife)
{
	EnsureParts();
	if (bInKnife == bKnife) { return; }
	bKnife = bInKnife;
	SwapAge = 0.f;
	ReloadLength = 0.f;
	SlashAge = 10.f;
	BaseOffset = bKnife ? FVector(32.f, 14.f, -17.f) : GunOffset;
	Gun->SetVisibility(!bKnife);
	GunSk->SetVisibility(!bKnife && GunSk->GetSkeletalMeshAsset() != nullptr && (Weapon == EWeapon::AssaultRifle || Weapon == EWeapon::SMG));
	Mag->SetVisibility(!bKnife && Mag->GetStaticMesh() != nullptr && Weapon != EWeapon::Shotgun);
	HandL->SetVisibility(!bArms && !bKnife && HandL->GetStaticMesh() != nullptr);
	PoseArms(FVector(-5.f, 1.f, -6.f), bKnife ? FVector(-15.f, -30.f, -45.f) : ArmFore + FVector(-4.f, 1.f, -7.f));
	Blade->SetVisibility(bKnife);
	Handle->SetVisibility(bKnife);
}

void UDawnRunGunRig::Kick(float Strength)
{
	const float K = FMath::Clamp(Strength, 0.2f, 3.f);
	RecoilVel += FVector(-90.f * K, FMath::FRandRange(-8.f, 8.f) * K, 14.f * K);
	RecoilRotVel += FVector(260.f * K, FMath::FRandRange(-70.f, 70.f) * K, FMath::FRandRange(-120.f, 120.f) * K);
	FlashAge = 0.f;
	if (GunSk && GunSk->IsVisible())
	{
		GunSk->PlayAnimation(Cached<UAnimSequenceBase>(TEXT("/Game/assault_rifle_bull/animation/Anim_fire.Anim_fire")), false);
		GunSk->SetPlayRate(1.f);
	}
	if (Flash)
	{
		Flash->SetVisibility(true);
		Flash->SetRelativeRotation(FRotator(0.f, 0.f, FMath::FRandRange(0.f, 360.f)));
	}
}

void UDawnRunGunRig::StartReload(float Seconds)
{
	ReloadLength = FMath::Max(Seconds, 0.3f);
	ReloadAge = 0.f;
	// The bullpup's own mag-swap clip, stretched to the reload time.
	UAnimSequenceBase* Clip = (GunSk && GunSk->IsVisible()) ? Cached<UAnimSequenceBase>(TEXT("/Game/assault_rifle_bull/animation/Anim_mag_reload.Anim_mag_reload")) : nullptr;
	if (Clip)
	{
		GunSk->PlayAnimation(Clip, false);
		GunSk->SetPlayRate(Clip->GetPlayLength() / ReloadLength);
	}
}

FVector UDawnRunGunRig::GetMuzzle() const
{
	if (Flash) { return Flash->GetComponentLocation(); }
	return GetComponentLocation() + GetForwardVector() * Length;
}

FVector UDawnRunGunRig::GetEjectPort() const
{
	if (Gun && bHasModel) { return Gun->GetComponentTransform().TransformPosition(FVector(8.f, 3.f, 8.f)); }
	return GetComponentLocation();
}

void UDawnRunGunRig::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Pivot || DeltaTime <= 0.f) { return; }
	const float Dt = FMath::Min(DeltaTime, 0.05f);

	// --- Sway: the gun lags behind fast aim, then catches up.
	FRotator View = GetComponentRotation();
	if (const APawn* P = Cast<APawn>(GetOwner())) { if (P->GetController()) { View = P->GetController()->GetControlRotation(); } }
	const FRotator Delta = (View - LastView).GetNormalized();
	LastView = View;
	const FVector2D Target(FMath::Clamp(-Delta.Yaw / Dt * 0.012f, -6.f, 6.f), FMath::Clamp(-Delta.Pitch / Dt * 0.012f, -5.f, 5.f));
	Sway = FMath::Vector2DInterpTo(Sway, Target, Dt, 7.f);

	// --- Bob while moving: a figure-eight, bigger when sprinting.
	const float K = bGrounded ? FMath::Clamp(Speed / 600.f, 0.f, 1.5f) * (bSprinting ? 1.7f : 1.f) : 0.f;
	BobPhase += Dt * Speed / (bSprinting ? 185.f : 150.f) * PI;
	const FVector Bob(0.f, FMath::Sin(BobPhase) * 0.9f * K, -FMath::Abs(FMath::Cos(BobPhase)) * 0.8f * K);

	// --- Landing dip
	if (bGrounded && !bWasGrounded) { LandDip = 1.f; }
	bWasGrounded = bGrounded;
	LandDip = FMath::Max(0.f, LandDip - Dt * 4.f);

	// --- Recoil springs (critically-ish damped)
	const float Stiff = 260.f, Damp = 24.f;
	RecoilVel += (-RecoilPos * Stiff - RecoilVel * Damp) * Dt;
	RecoilPos += RecoilVel * Dt;
	const FVector RotVec(RecoilRot.Pitch, RecoilRot.Yaw, RecoilRot.Roll);
	RecoilRotVel += (-RotVec * Stiff - RecoilRotVel * Damp) * Dt;
	const FVector NewRot = RotVec + RecoilRotVel * Dt;
	RecoilRot = FRotator(NewRot.X, NewRot.Y, NewRot.Z);

	// --- Camera punch: a fraction of the gun's recoil spring, plus a dip on landing, on top of the aim rotation.
	if (UCameraComponent* Cam = Cast<UCameraComponent>(GetAttachParent()))
	{
		Cam->ClearAdditiveOffset();
		Cam->AddAdditiveOffset(FTransform(FRotator(RecoilRot.Pitch * 0.06f - LandDip * 1.5f, RecoilRot.Yaw * 0.04f, RecoilRot.Roll * 0.05f)), 0.f);
	}

	// --- Sprint pose: gun lowered and canted across the body.
	const bool bReloading = ReloadLength > 0.f;
	SprintBlend = FMath::FInterpTo(SprintBlend, bSprinting && !bReloading ? 1.f : 0.f, Dt, 9.f);

	// --- Reload: tilt in, old mag drops, new mag in, slap, tilt back.
	FVector ReloadPos = FVector::ZeroVector;
	FRotator ReloadRot = FRotator::ZeroRotator;
	if (bReloading)
	{
		ReloadAge += Dt;
		const float T = ReloadAge / ReloadLength;
		const float In = Ramp(T, 0.f, 0.15f) * (1.f - Ramp(T, 0.85f, 1.f));
		ReloadRot = FRotator(10.f * In, -12.f * In, 32.f * In);
		ReloadPos = FVector(-3.f, -2.f, -5.f) * In;
		if (Mag && Mag->GetStaticMesh())
		{
			const float Out = Ramp(T, 0.15f, 0.4f);
			const float Back = Ramp(T, 0.55f, 0.8f);
			// The old mag is gone between 0.4 and 0.55; the shotgun shows a shell only while loading it.
			const bool bShown = Weapon == EWeapon::Shotgun ? (T > 0.2f && T < 0.8f) : (T < 0.4f || T > 0.55f);
			Mag->SetVisibility(bShown);
			const FVector Away(0.f, 0.f, -28.f);
			Mag->SetRelativeLocation(MagHome + (T < 0.5f ? Away * Out : Away * (1.f - Back)));
			// Slap the new mag home.
			if (T > 0.8f && T < 0.86f) { ReloadPos.Z += 1.5f; ReloadRot.Pitch += 4.f; }
		}
		if (T >= 1.f)
		{
			ReloadLength = 0.f;
			if (Mag && Mag->GetStaticMesh()) { Mag->SetRelativeLocation(MagHome); Mag->SetVisibility(Weapon != EWeapon::Shotgun); }
		}
	}

	// --- Swap: lowered out of view, then raised.
	SwapAge += Dt;
	const float SwapDown = SwapAge < 0.4f ? 1.f - Ease(SwapAge / 0.4f) : 0.f;

	// --- Knife slash: wind up, a fast diagonal cut across the view, recover. Alternates sides.
	FVector SlashPos = FVector::ZeroVector;
	FRotator SlashRot = FRotator::ZeroRotator;
	SlashAge += Dt;
	if (bKnife && SlashAge < 0.38f)
	{
		const float T = SlashAge / 0.38f;
		const float Wind = Ramp(T, 0.f, 0.18f) * (1.f - Ramp(T, 0.18f, 0.32f));
		const float Cut = Ease(Ramp(T, 0.18f, 0.45f)) * (1.f - Ramp(T, 0.6f, 1.f));
		const float Side = bSlashLeft ? -1.f : 1.f;
		SlashPos = FVector(-6.f * Wind + 16.f * Cut, (8.f * Wind - 22.f * Cut) * Side, 6.f * Wind - 4.f * Cut);
		SlashRot = FRotator(14.f * Wind - 10.f * Cut, (25.f * Wind - 70.f * Cut) * Side, (-30.f * Wind + 80.f * Cut) * Side);
	}

	// --- Muzzle flash: two frames, random size.
	FlashAge += Dt;
	if (Flash)
	{
		const bool bOn = FlashAge < 0.045f;
		Flash->SetVisibility(bOn);
		if (bOn && FlashMID) { FlashMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(40.f, 22.f, 8.f) * FMath::FRandRange(0.7f, 1.3f)); }
	}

	const FVector Loc = BaseOffset + Bob + RecoilPos + ReloadPos + SlashPos
		+ FVector(-5.f, -5.f, -7.f) * SprintBlend
		+ FVector(0.f, Sway.X * 0.35f, Sway.Y * 0.35f - 3.f * LandDip - 22.f * SwapDown);
	const FRotator Rot = FRotator(Sway.Y + RecoilRot.Pitch - 18.f * SprintBlend - 25.f * SwapDown + ReloadRot.Pitch,
		Sway.X + RecoilRot.Yaw - 38.f * SprintBlend + ReloadRot.Yaw,
		RecoilRot.Roll + Sway.X * 1.5f + 22.f * SprintBlend + ReloadRot.Roll + FMath::Sin(BobPhase) * 1.2f * K) + SlashRot;
	Pivot->SetRelativeLocationAndRotation(Loc, Rot);
}

// ---------------------------------------------------------------------------------------------------------
// ADawnRunProps

ADawnRunProps::ADawnRunProps()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetActorEnableCollision(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADawnRunProps::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) { Destroy(); return; }
	Dress();
}

void ADawnRunProps::Place(const TCHAR* MeshName, const FTransform& Xf, float FitLongest, const TArray<FString>& SlotMaterials)
{
	UStaticMesh* M = DawnRunArt::Mesh(MeshName);
	if (!M) { return; }
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetMobility(EComponentMobility::Movable);
	Quiet(C);
	C->SetStaticMesh(M);
	const FVector Size = M->GetBoundingBox().GetSize();
	const float S = FitLongest / FMath::Max(Size.GetMax(), 0.01f);
	C->SetWorldTransform(FTransform(Xf.GetRotation(), Xf.GetLocation(), FVector(S)));
	for (int32 i = 0; i < SlotMaterials.Num() && i < C->GetNumMaterials(); ++i)
	{
		if (UMaterialInterface* Mat = Cached<UMaterialInterface>(FString::Printf(TEXT("/Game/Materials/%s.%s"), *SlotMaterials[i], *SlotMaterials[i])))
		{
			C->SetMaterial(i, Mat);
		}
	}
	C->RegisterComponent();
}

void ADawnRunProps::Dress()
{
	UWorld* World = GetWorld();
	if (!DawnRunArt::Mesh(TEXT("SM_Prop_Bed"))) { return; }   // meshes not imported yet

	// Floors of the greybox: static mesh actors whose material names the surface.
	struct FFloor { FBox Box; bool bIndoor; float Area; };
	TArray<FFloor> Floors;
	float TotalArea = 0.f;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || !C->GetMaterial(0)) { continue; }
		const FString Mat = C->GetMaterial(0)->GetName();
		const bool bIndoor = Mat.Contains(TEXT("Floor"));
		const bool bOutdoor = Mat.Contains(TEXT("Asphalt")) || Mat.Contains(TEXT("Ground")) || Mat.Contains(TEXT("Concrete"));
		if (!bIndoor && !bOutdoor) { continue; }
		const FBox B = C->Bounds.GetBox();
		const FVector Sz = B.GetSize();
		if (Sz.X < 300.f || Sz.Y < 300.f || Sz.Z > 200.f) { continue; }   // floor slabs only
		Floors.Add({ B, bIndoor, Sz.X * Sz.Y });
		TotalArea += Sz.X * Sz.Y;
	}
	if (Floors.Num() == 0) { return; }

	// Keep clear of objectives (markers) so nothing hides a ring or a switch.
	TArray<FVector> Keepout;
	for (TActorIterator<ADawnRunMarker> It(World); It; ++It) { Keepout.Add(It->GetActorLocation()); }

	FRandomStream Rng(20261211);
	TArray<FVector> Big;
	int32 BigCount = 0, SmallCount = 0;
	const int32 MaxBig = 45, MaxSmall = 90;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunProps), false);

	for (int32 Try = 0; Try < 900 && (BigCount < MaxBig || SmallCount < MaxSmall); ++Try)
	{
		// Pick a floor by area.
		float Pick = Rng.FRand() * TotalArea;
		const FFloor* F = &Floors[0];
		for (const FFloor& Fl : Floors) { Pick -= Fl.Area; if (Pick <= 0.f) { F = &Fl; break; } }
		const FVector P(Rng.FRandRange(F->Box.Min.X + 60.f, F->Box.Max.X - 60.f), Rng.FRandRange(F->Box.Min.Y + 60.f, F->Box.Max.Y - 60.f), F->Box.Max.Z + 150.f);

		FHitResult Down;
		if (!World->LineTraceSingleByChannel(Down, P, P - FVector(0, 0, 400.f), ECC_Visibility, Q)) { continue; }
		if (FMath::Abs(Down.ImpactPoint.Z - F->Box.Max.Z) > 20.f) { continue; }   // landed on something else
		const FVector Ground = Down.ImpactPoint;

		bool bClear = true;
		for (const FVector& K : Keepout) { if (FVector::Dist2D(K, Ground) < 650.f) { bClear = false; break; } }
		if (!bClear) { continue; }

		// Nearest wall within 2 m: big props go against it, facing out.
		float BestDist = 200.f;
		FVector WallNormal = FVector::ZeroVector;
		for (int32 d = 0; d < 8; ++d)
		{
			const FVector Dir = FRotator(0.f, d * 45.f, 0.f).Vector();
			FHitResult W;
			if (World->LineTraceSingleByChannel(W, Ground + FVector(0, 0, 60.f), Ground + FVector(0, 0, 60.f) + Dir * BestDist, ECC_Visibility, Q))
			{
				BestDist = W.Distance;
				WallNormal = W.ImpactNormal.GetSafeNormal2D();
			}
		}

		const bool bWall = !WallNormal.IsNearlyZero();
		if (bWall && BigCount < MaxBig)
		{
			bool bSpaced = true;
			for (const FVector& B : Big) { if (FVector::Dist2D(B, Ground) < 450.f) { bSpaced = false; break; } }
			if (!bSpaced) { continue; }
			const FRotator Face = WallNormal.Rotation();
			const FVector Base = Ground - WallNormal * (BestDist - 45.f);   // hug the wall
			const float Pick2 = Rng.FRand();
			if (F->bIndoor)
			{
				if (Pick2 < 0.35f)
				{
					// Bed along the wall (its length runs along X, so turn it parallel).
					Place(TEXT("SM_Prop_Bed"), FTransform(FRotator(0.f, Face.Yaw + 90.f, 0.f), Base + WallNormal * 10.f), 205.f, { TEXT("MI_Metal"), TEXT("MI_Sheet"), TEXT("MI_Sheet") });
				}
				else if (Pick2 < 0.55f)
				{
					Place(TEXT("SM_Prop_Cabinet"), FTransform(Face, Base - WallNormal * 15.f), 180.f, { TEXT("MI_Cabinet"), TEXT("MI_Metal"), TEXT("MI_Chrome") });
				}
				else if (Pick2 < 0.75f)
				{
					Place(TEXT("SM_Prop_Wheelchair"), FTransform(FRotator(0.f, Face.Yaw + Rng.FRandRange(-40.f, 40.f), 0.f), Base + WallNormal * 30.f), 105.f, { TEXT("MI_Chrome"), TEXT("MI_Sheet"), TEXT("MI_Metal") });
				}
				else
				{
					Place(TEXT("SM_Prop_IVStand"), FTransform(FRotator(Rng.FRandRange(-3.f, 3.f), Rng.FRandRange(0.f, 360.f), 0.f), Base + WallNormal * 20.f), 180.f, { TEXT("MI_Chrome"), TEXT("MI_Metal"), TEXT("MI_Sheet") });
				}
			}
			else
			{
				if (Pick2 < 0.5f)
				{
					Place(TEXT("SM_Prop_Drum"), FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Base), 90.f, { TEXT("MI_Metal"), TEXT("MI_Fence"), TEXT("MI_Chrome") });
					if (Rng.FRand() < 0.5f) { Place(TEXT("SM_Prop_Drum"), FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Base + FRotator(0.f, Face.Yaw + 90.f, 0.f).Vector() * 62.f), 90.f, { TEXT("MI_Metal"), TEXT("MI_Fence"), TEXT("MI_Chrome") }); }
				}
				else
				{
					Place(TEXT("SM_Prop_Crate"), FTransform(FRotator(0.f, Face.Yaw + Rng.FRandRange(-15.f, 15.f), 0.f), Base), 82.f, { TEXT("MI_Wood"), TEXT("MI_Wood"), TEXT("MI_Metal") });
					if (Rng.FRand() < 0.4f) { Place(TEXT("SM_Prop_Crate"), FTransform(FRotator(0.f, Face.Yaw + Rng.FRandRange(-25.f, 25.f), 0.f), Base + FVector(0, 0, 70.f)), 82.f, { TEXT("MI_Wood"), TEXT("MI_Wood"), TEXT("MI_Metal") }); }
				}
			}
			Big.Add(Ground);
			++BigCount;
		}
		else if (SmallCount < MaxSmall)
		{
			// Floor clutter anywhere: papers indoors, rubble everywhere.
			const bool bPapers = F->bIndoor && Rng.FRand() < 0.6f;
			Place(bPapers ? TEXT("SM_Prop_Papers") : TEXT("SM_Prop_Rubble"), FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Ground),
				bPapers ? 140.f : Rng.FRandRange(70.f, 130.f), { TEXT("MI_Debris"), TEXT("MI_Concrete"), bPapers ? TEXT("MI_Sheet") : TEXT("MI_Metal") });
			++SmallCount;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("DawnRun props: %d big, %d clutter on %d floors"), BigCount, SmallCount, Floors.Num());
}
