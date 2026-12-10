#include "DawnRunFX.h"

#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	// Design doc section 4a: a budget of 40 blood decals; the oldest goes first.
	constexpr int32 MaxDecals = 40;
	TArray<TWeakObjectPtr<UDecalComponent>> Decals;

	template <typename T>
	T* Load(const TCHAR* Path)
	{
		static TMap<FString, TStrongObjectPtr<UObject>> Cache;
		if (TStrongObjectPtr<UObject>* Found = Cache.Find(Path)) { return Cast<T>(Found->Get()); }
		T* Obj = LoadObject<T>(nullptr, Path);
		Cache.Add(Path, TStrongObjectPtr<UObject>(Obj));
		return Obj;
	}

	bool IsCosmeticWorld(UWorld* World) { return World && World->GetNetMode() != NM_DedicatedServer; }

	USoundBase* LoadSound(const FString& Name)
	{
		return Load<USoundBase>(*FString::Printf(TEXT("/Game/Audio/%s.%s"), *Name, *Name));
	}

	AStaticMeshActor* SpawnMesh(UWorld* World, const TCHAR* Mesh, const TCHAR* Material, const FTransform& Xf, float Life)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xf, P);
		if (!A) { return nullptr; }
		UStaticMeshComponent* C = A->GetStaticMeshComponent();
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Load<UStaticMesh>(Mesh));
		C->SetMaterial(0, Load<UMaterialInterface>(Material));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetCanEverAffectNavigation(false);
		A->SetActorScale3D(Xf.GetScale3D());
		A->SetLifeSpan(Life);
		return A;
	}

	void Splat(UWorld* World, const FHitResult& Hit, float Size)
	{
		UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("/Game/Materials/M_BloodDecal.M_BloodDecal"));
		if (!Mat) { return; }
		FRotator Rot = (-Hit.ImpactNormal).Rotation();
		Rot.Roll = FMath::FRandRange(-180.f, 180.f);
		UDecalComponent* D = UGameplayStatics::SpawnDecalAtLocation(World, Mat, FVector(8.f, Size, Size), Hit.ImpactPoint, Rot, 0.f);
		if (!D) { return; }
		D->SetFadeOut(25.f, 6.f, true);
		D->SetFadeScreenSize(0.002f);
		Decals.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& W) { return !W.IsValid(); });
		Decals.Add(D);
		while (Decals.Num() > MaxDecals)
		{
			if (UDecalComponent* Old = Decals[0].Get()) { Old->DestroyComponent(); }
			Decals.RemoveAt(0);
		}
	}
}

void DawnRunFX::Tracer(UWorld* World, const FVector& Start, const FVector& End)
{
	if (!IsCosmeticWorld(World)) { return; }
	const FVector Delta = End - Start;
	const float Len = Delta.Size();
	if (Len < 50.f) { return; }
	// The engine cylinder is 100 cm tall along Z: rotate Z onto the shot and stretch it.
	const FQuat Rot = FRotationMatrix::MakeFromZ(Delta / Len).ToQuat();
	SpawnMesh(World, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Game/Materials/M_Tracer.M_Tracer"),
		FTransform(Rot, Start + Delta * 0.5f, FVector(0.012f, 0.012f, Len / 100.f)), 0.045f);
}

void DawnRunFX::Blood(UWorld* World, const FVector& Point, const FVector& Dir, float Scale)
{
	if (!IsCosmeticWorld(World)) { return; }
	const FVector D = Dir.GetSafeNormal();
	for (int32 i = 0; i < 5; ++i)
	{
		const float S = FMath::FRandRange(0.025f, 0.06f) * Scale;
		AStaticMeshActor* Drop = SpawnMesh(World, TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Game/Materials/M_Blood.M_Blood"),
			FTransform(FQuat::Identity, Point, FVector(S)), 0.9f);
		if (!Drop) { continue; }
		UStaticMeshComponent* C = Drop->GetStaticMeshComponent();
		C->SetCollisionProfileName(TEXT("PhysicsActor"));
		C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		C->SetSimulatePhysics(true);
		C->AddImpulse((D + FMath::VRand() * 0.6f + FVector(0, 0, 0.3f)) * FMath::FRandRange(250.f, 500.f), NAME_None, true);
	}

	// Splat on whatever is behind the hit (a wall), else on the floor below.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunBlood), false);
	Q.bReturnPhysicalMaterial = false;
	FHitResult Hit;
	const bool bWall = World->LineTraceSingleByChannel(Hit, Point, Point + D * 250.f, ECC_WorldStatic, Q);
	if (bWall || World->LineTraceSingleByChannel(Hit, Point, Point - FVector(0, 0, 400.f), ECC_WorldStatic, Q))
	{
		Splat(World, Hit, FMath::FRandRange(28.f, 45.f) * Scale);
	}
}

void DawnRunFX::BloodPool(UWorld* World, const FVector& Point, float Scale)
{
	if (!IsCosmeticWorld(World)) { return; }
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunBloodPool), false);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Point + FVector(0, 0, 50.f), Point - FVector(0, 0, 400.f), ECC_WorldStatic, Q))
	{
		Splat(World, Hit, FMath::FRandRange(70.f, 100.f) * Scale);
	}
}

void DawnRunFX::Sound(UWorld* World, const FString& Name, const FVector& At, float Volume, float Pitch, int32 Count)
{
	if (!IsCosmeticWorld(World)) { return; }
	const FString Full = Count > 1 ? FString::Printf(TEXT("%s_%02d"), *Name, FMath::RandRange(1, Count)) : Name;
	if (USoundBase* S = LoadSound(Full))
	{
		USoundAttenuation* Att = Load<USoundAttenuation>(TEXT("/Game/Audio/SA_World.SA_World"));
		UGameplayStatics::PlaySoundAtLocation(World, S, At, Volume, Pitch * FMath::FRandRange(0.95f, 1.05f), 0.f, Att);
	}
}

void DawnRunFX::Sound2D(UWorld* World, const FString& Name, float Volume, float Pitch)
{
	if (!IsCosmeticWorld(World)) { return; }
	if (USoundBase* S = LoadSound(Name)) { UGameplayStatics::PlaySound2D(World, S, Volume, Pitch); }
}

UAudioComponent* DawnRunFX::Loop2D(UWorld* World, const FString& Name, float Volume)
{
	if (!IsCosmeticWorld(World)) { return nullptr; }
	USoundBase* S = LoadSound(Name);
	return S ? UGameplayStatics::SpawnSound2D(World, S, Volume, 1.f, 0.f, nullptr, false, false) : nullptr;
}
