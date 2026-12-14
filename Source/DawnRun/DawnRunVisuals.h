#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "DawnRunTypes.h"
#include "DawnRunVisuals.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

// Art made in Blender (Tools/make_meshes_blender.py -> Tools/build_meshes.py -> /Game/Meshes), with engine
// basic shapes as the fallback when a mesh has not been imported yet, so the game always runs.
namespace DawnRunArt
{
	// /Game/Meshes/<Name>, cached; null if not imported.
	UStaticMesh* Mesh(const TCHAR* Name);
	UStaticMesh* Basic(const TCHAR* Shape);   // "Cube", "Cylinder", "Sphere"
	// A material for moving things: M_Prop (Color/Roughness/Metallic) or the basic shape material.
	UMaterialInstanceDynamic* Paint(UObject* Outer, const FLinearColor& Color, float Roughness = 0.55f, float Metallic = 0.f);
	// A glowing material (M_Emissive).
	UMaterialInstanceDynamic* Glow(UObject* Outer, const FLinearColor& Color, float Strength);
	// Uniform scale that makes the mesh's size along Axis (0 X, 1 Y, 2 Z) equal Want (cm).
	float FitScale(const UStaticMesh* M, int32 Axis, float Want);
	// The Blender mesh name for a gun and its magazine, and the gun's length in cm.
	const TCHAR* GunMeshName(EWeapon W);
	const TCHAR* MagMeshName(EWeapon W);
	float GunLength(EWeapon W);
}

// A humanoid built from Blender body parts and animated in code: walk and run cycles from the owner's
// velocity, a zombie shamble (arms reaching, limp, lurching torso) or a soldier pose holding a gun, attack
// lunges, a downed pose, and on death every part falls apart under physics. Stands in for a skeletal mesh.
UCLASS(ClassGroup = DawnRun, meta = (BlueprintSpawnableComponent))
class DAWNRUN_API UDawnRunPuppet : public USceneComponent
{
	GENERATED_BODY()

public:
	UDawnRunPuppet();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	enum class EStyle : uint8 { Hero, Walker, Runner, Brute, Grabber };

	// Builds the parts (once) and paints them. HalfHeight is the owner's unscaled capsule half height.
	void Build(EStyle InStyle, float HalfHeight, const FLinearColor& Skin, const FLinearColor& Cloth, const FLinearColor& Detail);
	void SetStyle(EStyle InStyle) { Style = InStyle; }
	// A gun in the right hand (other players' view of a hero).
	void SetHeldGun(EWeapon W, const FLinearColor& Accent);
	void Attack() { AttackTime = 0.f; }
	void SetDowned(bool bIn) { bDowned = bIn; }
	// Death: every part becomes a physics piece thrown along Dir. A headshot pops the head off.
	void Ragdoll(const FVector& Dir, bool bHeadshot, float LifeSeconds = 8.f);
	USceneComponent* GetSpine() const { return Spine; }
	// Heroes: the owning player does not see their own body (first-person camera).
	bool bHideFromOwner = false;
	bool IsBuilt() const { return Torso != nullptr; }

private:
	UStaticMeshComponent* Part(USceneComponent* Parent, const TCHAR* MeshName, const TCHAR* FallbackShape, const FVector& FallbackScale, float FitZ, int32 Axis = 2);
	USceneComponent* Joint(USceneComponent* Parent, const FName& Name, const FVector& Loc);
	void Paint(UStaticMeshComponent* C, bool bImported);

	EStyle Style = EStyle::Walker;
	float Height = 1.f;        // body scale vs the 180 cm design height
	float Phase = 0.f;
	float AttackTime = 10.f;
	float Lurch = 0.f;
	bool bDowned = false;
	bool bDead = false;
	float Seed = 0.f;
	float HipsBaseZ = 0.f;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Hips;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Spine;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Neck;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ShoulderL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ShoulderR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ElbowL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ElbowR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HipL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HipR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KneeL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KneeR;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Torso;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HeldGun;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Paints;   // skin, cloth, detail
};

// The first-person gun: a Blender gun model with its magazine, gloved hands, a red-dot glow and a muzzle
// flash, animated in code the way shooters do it: weapon sway that lags your aim, bob and tilt while
// moving, a spring recoil that kicks back and up, a lowered sprint pose, a reload that drops the old mag
// and slaps in a new one, and a lower-and-raise when swapping guns. Only the owning player sees it.
UCLASS(ClassGroup = DawnRun)
class DAWNRUN_API UDawnRunGunRig : public USceneComponent
{
	GENERATED_BODY()

public:
	UDawnRunGunRig();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetWeapon(EWeapon W, const FLinearColor& HeroColor);
	void Kick(float Strength);
	void StartReload(float Seconds);
	void CancelReload() { ReloadLength = 0.f; }
	// Knife in hand instead of the gun (lower-and-raise like a gun swap), and one slash.
	void SetKnife(bool bKnife);
	void Slash() { SlashAge = 0.f; bSlashLeft = !bSlashLeft; }
	// Inputs from the character each frame.
	void SetState(float InSpeed, bool bInSprinting, bool bInGrounded) { Speed = InSpeed; bSprinting = bInSprinting; bGrounded = bInGrounded; }
	// World-space muzzle tip (falls back to the rig's own location).
	FVector GetMuzzle() const;
	FVector GetEjectPort() const;
	bool HasModel() const { return bHasModel; }

private:
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Pivot;     // animated
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Gun;
	UPROPERTY(Transient) TObjectPtr<class USkeletalMeshComponent> GunSk;   // rigged Fab gun (bullpup), rides on Gun
	// Textured arms (QuantumCharacter T-pose module) bent onto the gun by two-bone IK; the block forearms are the fallback.
	UPROPERTY(Transient) TObjectPtr<class UPoseableMeshComponent> Arms;
	FName ArmBones[6];          // upper, lower, hand: right then left
	FTransform ArmRef[6];       // reference pose, component space
	bool bArms = false;
	FVector ArmFore = FVector::ZeroVector;   // left-hand spot on the current gun (rig pivot space)
	void InitArms();
	void PoseArms(const FVector& RightWrist, const FVector& LeftWrist);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Mag;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HandR;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HandL;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlashMID;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Blade;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Handle;
	bool bKnife = false;
	bool bSlashLeft = false;
	float SlashAge = 10.f;
	FVector GunOffset = FVector(36.f, 15.f, -21.f);

	void EnsureParts();
	EWeapon Weapon = EWeapon::None;
	bool bHasModel = false;
	float Length = 75.f;
	FVector MagHome = FVector::ZeroVector;
	FVector BaseOffset = FVector(30.f, 13.f, -15.f);

	// Animation state
	FRotator LastView = FRotator::ZeroRotator;
	FVector2D Sway = FVector2D::ZeroVector;
	FVector RecoilPos = FVector::ZeroVector, RecoilVel = FVector::ZeroVector;
	FRotator RecoilRot = FRotator::ZeroRotator; FVector RecoilRotVel = FVector::ZeroVector;
	float BobPhase = 0.f;
	float SprintBlend = 0.f;
	float Speed = 0.f;
	bool bSprinting = false;
	bool bGrounded = true;
	float ReloadAge = 0.f, ReloadLength = 0.f;
	float SwapAge = 10.f;
	float FlashAge = 10.f;
	float LandDip = 0.f;
	bool bWasGrounded = true;
};

// Hospital clutter dressed onto the greybox at runtime, on each screen: beds, cabinets, wheelchairs and IV
// stands against indoor walls, drums and crates outside, rubble and papers on the floors. Cosmetic only (no
// collision, so it can never block a path, a zombie or an objective) and kept away from objectives.
UCLASS(NotPlaceable)
class DAWNRUN_API ADawnRunProps : public AActor
{
	GENERATED_BODY()

public:
	ADawnRunProps();
	virtual void BeginPlay() override;

private:
	void Dress();
	void Place(const TCHAR* MeshName, const FTransform& Xf, float FitLongest, const TArray<FString>& SlotMaterials);
};
