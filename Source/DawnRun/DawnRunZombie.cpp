#include "DawnRunZombie.h"
#include "DawnRunFX.h"
#include "DawnRunAtmosphere.h"
#include "DawnRunVisuals.h"

#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

int32 GDawnRunFailedMoves = 0;

namespace
{
	// Walker dies to 2 rifle body shots or 1 headshot; Runner to 2 SMG body shots (rebalanced Dec 2026).
	struct FZombieStats { float Health; float Speed; float Damage; float Interval; FLinearColor Body; float Scale; };
	FZombieStats StatsFor(EZombieType T)
	{
		switch (T)
		{
		case EZombieType::Runner:   return { 40.f, 470.f, 7.f, 0.9f, FLinearColor(0.20f, 0.08f, 0.06f), 0.92f };
		case EZombieType::Screamer: return { 50.f, 260.f, 5.f, 1.2f, FLinearColor(0.35f, 0.30f, 0.12f), 1.0f };
		// Brute: 450 hp, slow, charges; armored front 40%, head 100%, back weak spot 3x (GAME_DESIGN section 7).
		case EZombieType::Brute:    return { 450.f, 140.f, 25.f, 1.6f, FLinearColor(0.30f, 0.10f, 0.12f), 1.45f };
		// Subject Seven: health is set by the GameMode (30x Walker x difficulty).
		case EZombieType::Boss:     return { 2250.f, 260.f, 20.f, 1.5f, FLinearColor(0.42f, 0.40f, 0.46f), 2.4f };
		// Grabber: fast, frail (3 rifle body shots), pale; its damage comes from the pin.
		case EZombieType::Grabber:  return { 90.f, 400.f, 5.f, 1.2f, FLinearColor(0.42f, 0.38f, 0.32f), 0.95f };
		default:                    return { 60.f, 170.f, 10.f, 1.3f, FLinearColor(0.12f, 0.16f, 0.11f), 1.0f };
		}
	}
	constexpr float HeadshotMultiplier = 3.f;
	constexpr float AttackRange = 170.f;
	constexpr float ScreamRange = 2000.f;
	// A pin does 8 damage a second and lets go after 8 s, so a solo player is never stuck forever.
	constexpr float PinDps = 8.f;
	constexpr float PinMaxSeconds = 8.f;
	constexpr float PinCooldown = 9.f;
	// A zombie that has not got 50 cm closer to anyone in this long, while far away, is stuck.
	constexpr float StuckSeconds = 15.f;
	constexpr float StuckMinDistance = 1500.f;
	// Below this the zombie fell through the level.
	constexpr float FellOutZ = -1500.f;
	// Brute: the armor stops most of a frontal shot. 25% made a Brute soak 2.5 full rifle mags from the front,
	// so it read as a bug ("they don't die"); 40% keeps flanking worth it without making the front hopeless.
	constexpr float BruteFrontScale = 0.4f;
	constexpr float BruteBackScale = 3.f;
	constexpr float BruteWindup = 0.6f;

	// The Fab zombie (UE5 mannequin skeleton) and the animation packs made compatible with it by
	// Tools/setup_zombie_anims.py. Each slot lists clips to pick from at random, so a crowd does not move in step.
	#define ZAP(N) TEXT("/Game/ZombieAnimationPack/Animations/Mannequin_UE5/" N "." N)
	#define INF(D, N) TEXT("/Game/InfectedNPCSampler/Animations/" D "/" N "." N)
	const TCHAR* ZombieBody = TEXT("/Game/ZombieMale_AAB/Meshes/SKM_ZombieM_Male_WholeBody.SKM_ZombieM_Male_WholeBody");
	const TCHAR* ZombieShirt = TEXT("/Game/ZombieMale_AAB/Meshes/Clothes/SKM_ZombieM_Male_Shirt_Open.SKM_ZombieM_Male_Shirt_Open");
	const TCHAR* ZombieTrousers = TEXT("/Game/ZombieMale_AAB/Meshes/Clothes/SKM_ZombieM_Male_Trousers.SKM_ZombieM_Male_Trousers");
	const TArray<const TCHAR*> AnimIdle = { ZAP("anim_Idle_A"), ZAP("anim_Idle_B"), INF("RootMotion", "A_Infected_Idle_Sway"), INF("RootMotion", "A_Infected_Idle_Sniff") };
	const TArray<const TCHAR*> AnimWalk = { ZAP("anim_Walk_A"), ZAP("anim_Walk_B"), ZAP("anim_Walk_C"), INF("InPlace", "A_Infected_Walk_Shamble_InPlace") };
	const TArray<const TCHAR*> AnimRun = { ZAP("anim_Run_A") };
	const TArray<const TCHAR*> AnimAttack = { ZAP("anim_Attack_A"), ZAP("anim_Attack_B"), ZAP("anim_Attack_C"), ZAP("anim_Attack_D"), INF("RootMotion", "A_Infected_Attack_Swipe_R") };
	const TArray<const TCHAR*> AnimScream = { INF("RootMotion", "A_Infected_Scream") };
	constexpr float WalkClipSpeed = 110.f; // cm/s the walk clips cover at play rate 1
	#undef ZAP
	#undef INF
	// Held strongly: unreferenced clips were garbage-collected between waves and reloaded synchronously mid-fight (hitches).
	template <class T> T* LoadOpt(const TCHAR* Path)
	{
		if (!Path) { return nullptr; }
		static TMap<FString, TStrongObjectPtr<UObject>> Cache;
		if (TStrongObjectPtr<UObject>* Found = Cache.Find(Path)) { return Cast<T>(Found->Get()); }
		T* Obj = LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Cache.Add(Path, TStrongObjectPtr<UObject>(Obj));
		return Obj;
	}
	// Load every zombie asset once, up front, instead of the first time a random pick lands on it.
	void WarmZombieAssets()
	{
		static bool bWarm = false;
		if (bWarm) { return; }
		bWarm = true;
		for (const TCHAR* P : { ZombieBody, ZombieShirt, ZombieTrousers }) { LoadOpt<USkeletalMesh>(P); }
		for (const TArray<const TCHAR*>* Set : { &AnimIdle, &AnimWalk, &AnimRun, &AnimAttack, &AnimScream })
		{
			for (const TCHAR* P : *Set) { LoadOpt<UAnimSequenceBase>(P); }
		}
	}
	UAnimSequenceBase* PickAnim(const TArray<const TCHAR*>& Paths)
	{
		UAnimSequenceBase* Anim = Paths.Num() ? LoadOpt<UAnimSequenceBase>(Paths[FMath::RandHelper(Paths.Num())]) : nullptr;
		// Root-motion clips walk the body away from the capsule (and from the hit box); pin them in place.
		if (UAnimSequence* Seq = Cast<UAnimSequence>(Anim)) { Seq->bForceRootLock = true; }
		return Anim;
	}
	constexpr float BruteChargeTime = 1.2f;
	// Footsteps are only played within this distance of the local player.
	constexpr float StepHearRange = 2800.f;

	UStaticMeshComponent* MakePart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FRotator& Rot, const FVector& Scale)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetGenerateOverlapEvents(false);
		C->SetRelativeLocationAndRotation(Loc, Rot);
		C->SetRelativeScale3D(Scale);
		C->RegisterComponent();
		return C;
	}
}

ADawnRunZombie::ADawnRunZombie()
{
	GetCapsuleComponent()->InitCapsuleSize(36.f, 90.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);
	GetCharacterMovement()->MaxWalkSpeed = 170.f;
	// Crowds steer around each other instead of shoving: a pile of zombies pushing the front one
	// was one way they got squeezed through thin walls.
	GetCharacterMovement()->bUseRVOAvoidance = true;
	GetCharacterMovement()->AvoidanceConsiderationRadius = 300.f;
	GetCharacterMovement()->MaxDepenetrationWithPawn = 30.f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(GetCapsuleComponent());
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -15.f));
	BodyMesh->SetRelativeScale3D(FVector(0.62f, 0.5f, 1.5f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Tumbling corpse pieces must not keep rebuilding the dynamic navmesh.
	BodyMesh->SetCanEverAffectNavigation(false);
	if (Cylinder.Succeeded()) { BodyMesh->SetStaticMesh(Cylinder.Object); }

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(GetCapsuleComponent());
	HeadMesh->SetRelativeLocation(FVector(8.f, 0.f, 72.f));
	HeadMesh->SetRelativeScale3D(FVector(0.32f));
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadMesh->SetCanEverAffectNavigation(false);
	if (Sphere.Succeeded()) { HeadMesh->SetStaticMesh(Sphere.Object); }

	Puppet = CreateDefaultSubobject<UDawnRunPuppet>(TEXT("Puppet"));
	Puppet->SetupAttachment(GetCapsuleComponent());

	// Hits use the capsule (and the body's physics bodies once skinned); the body never blocks movement.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCanEverAffectNavigation(false);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	GetMesh()->bEnableUpdateRateOptimizations = true;
	// URO by mesh LOD (4 LODs from Tools/build_lods.py): LOD n evaluates the pose every n+1 frames, interpolated
	// between, so a far horde stops costing full anim ticks. Clothes follow the leader pose, so they skip too.
	GetMesh()->OnAnimUpdateRateParamsCreated.BindLambda([](FAnimUpdateRateParameters* P)
	{
		P->bShouldUseLodMap = true;
		P->bInterpolateSkippedFrames = true;
		P->LODToFrameSkipMap = { { 0, 0 }, { 1, 1 }, { 2, 2 }, { 3, 3 } };
	});
}

void ADawnRunZombie::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunZombie, Type);
	DOREPLIFETIME(ADawnRunZombie, BodyVariant);
	DOREPLIFETIME(ADawnRunZombie, MarkedUntil);
}

void ADawnRunZombie::BeginPlay()
{
	Super::BeginPlay();
	WarmZombieAssets();
	ApplyLook();
	if (GetNetMode() != NM_DedicatedServer)
	{
		GetWorldTimerManager().SetTimer(MoanTimer, this, &ADawnRunZombie::Moan, FMath::FRandRange(5.f, 9.f), true, FMath::FRandRange(0.5f, 6.f));
	}
	if (HasAuthority())
	{
		LastProgressTime = GetWorld()->GetTimeSeconds();
		// Stagger brains so 30 zombies don't all think on the same frame.
		GetWorldTimerManager().SetTimer(ThinkTimer, this, &ADawnRunZombie::Think, 0.25f, true, FMath::FRand() * 0.25f);
	}
}

void ADawnRunZombie::InitType(EZombieType InType)
{
	Type = InType;
	// shortcut: the nurse body (ZombieFemale) stays off: its cloth hit a UE 5.8 GPU-skin assert and crashed the
	// game in the aaa-pass build. Add it as a second body once the cloth is stripped or the engine is patched.
	BodyVariant = uint8(FMath::RandRange(0, 3));
	const FZombieStats S = StatsFor(Type);
	Health = S.Health;
	MaxHealth = S.Health;
	AttackDamage = S.Damage;
	AttackInterval = S.Interval;
	BaseSpeed = S.Speed * FMath::FRandRange(0.9f, 1.1f);
	GetCharacterMovement()->MaxWalkSpeed = BaseSpeed;
	ApplyLook();
}

float ADawnRunZombie::ScaleFor(EZombieType InType) { return StatsFor(InType).Scale; }

void ADawnRunZombie::OnRep_Type() { ApplyLook(); }

void ADawnRunZombie::ApplyLook()
{
	const FZombieStats S = StatsFor(Type);
	if (UMaterialInstanceDynamic* M = BodyMesh->CreateDynamicMaterialInstance(0)) { M->SetVectorParameterValue(TEXT("Color"), S.Body); }
	if (UMaterialInstanceDynamic* M = HeadMesh->CreateDynamicMaterialInstance(0)) { M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.45f, 0.42f, 0.36f)); }
	SetActorScale3D(FVector(S.Scale));

	// Animated body: rotting skin with a per-zombie variation, torn clothes in the type's colour.
	if (GetNetMode() != NM_DedicatedServer && ApplySkeletalBody())
	{
		BodyMesh->SetVisibility(false);
		HeadMesh->SetVisibility(false);
	}
	else if (GetNetMode() != NM_DedicatedServer)
	{
		using EStyle = UDawnRunPuppet::EStyle;
		const EStyle Style = Type == EZombieType::Runner ? EStyle::Runner
			: (Type == EZombieType::Brute || Type == EZombieType::Boss) ? EStyle::Brute
			: Type == EZombieType::Grabber ? EStyle::Grabber : EStyle::Walker;
		const float V = FMath::FRandRange(0.85f, 1.15f);
		const FLinearColor Skin = (Type == EZombieType::Grabber ? FLinearColor(0.42f, 0.4f, 0.36f) : FLinearColor(0.3f, 0.33f, 0.25f)) * V;
		Puppet->Build(Style, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), Skin, S.Body * 1.4f, FLinearColor(0.09f, 0.03f, 0.025f));
		Puppet->SetStyle(Style);
		BodyMesh->SetVisibility(false);
		HeadMesh->SetVisibility(false);
	}
	if (Type == EZombieType::Brute) { BuildBruteArmor(); }
	if (!bRoared && (Type == EZombieType::Brute || Type == EZombieType::Boss))
	{
		bRoared = true;
		DawnRunFX::Sound(GetWorld(), TEXT("S_Brute_Roar"), GetActorLocation(), 1.f, Type == EZombieType::Boss ? 0.65f : 0.85f);
	}
}

bool ADawnRunZombie::ApplySkeletalBody()
{
	if (bSkeletal) { return true; }
	USkeletalMesh* Body = LoadOpt<USkeletalMesh>(ZombieBody);
	if (!Body)
	{
		static bool bWarned = false;
		if (!bWarned) { bWarned = true; UE_LOG(LogTemp, Warning, TEXT("DawnRun: zombie body %s missing, using the puppet"), ZombieBody); }
		return false;
	}
	USkeletalMeshComponent* M = GetMesh();
	M->SetSkeletalMesh(Body);
	M->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	AnimLoops[0] = PickAnim(AnimIdle);
	AnimLoops[1] = PickAnim(AnimWalk);
	AnimLoops[2] = PickAnim(AnimRun);
	PlayingLoop = nullptr;
	// Shots hit the body you see (physics-asset bodies, so a head bone means a headshot), not just the capsule.
	M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	M->SetCollisionResponseToAllChannels(ECR_Ignore);
	M->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// Torn clothes ride the body's pose; brutes and the boss always wear both so they read as bigger.
	const bool bBig = Type == EZombieType::Brute || Type == EZombieType::Boss;
	const TCHAR* Wear[] = { (bBig || (BodyVariant & 1)) ? ZombieShirt : nullptr, (bBig || (BodyVariant & 2)) ? ZombieTrousers : nullptr };
	for (const TCHAR* Path : Wear)
	{
		USkeletalMesh* Cloth = LoadOpt<USkeletalMesh>(Path);
		if (!Cloth) { continue; }
		USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(this);
		C->SetupAttachment(M);
		C->SetSkeletalMesh(Cloth);
		C->SetLeaderPoseComponent(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->RegisterComponent();
		Clothes.Add(C);
	}
	ApplySkinLook();
	bSkeletal = true;
	return true;
}

void ADawnRunZombie::ApplySkinLook()
{
	// Same body for every zombie, so skin tone, wetness and grime vary instead: sallow, ashen, bruised and
	// blue-grey, picked from the replicated variant so every screen agrees. Skin gets a dark-red subsurface
	// (light bleeds through flesh, not plastic) and lower roughness: rain-soaked skin catches the lamps.
	static const FLinearColor Skins[] = {
		FLinearColor(0.86f, 0.84f, 0.70f), FLinearColor(0.72f, 0.74f, 0.70f),
		FLinearColor(0.80f, 0.68f, 0.70f), FLinearColor(0.66f, 0.72f, 0.78f) };
	const bool bBig = Type == EZombieType::Brute || Type == EZombieType::Boss;
	const FLinearColor Skin = Skins[BodyVariant % 4] * (bBig ? 0.8f : 1.f);
	USkeletalMeshComponent* M = GetMesh();
	for (int32 Slot : { 0, 1, 3 })   // head, head (second section), body; 2 is the eyes
	{
		if (Slot >= M->GetNumMaterials()) { continue; }
		if (UMaterialInstanceDynamic* MID = M->CreateDynamicMaterialInstance(Slot))
		{
			MID->SetVectorParameterValue(TEXT("Color"), Skin);
			MID->SetVectorParameterValue(TEXT("SSS_Color"), FLinearColor(0.32f, 0.04f, 0.03f));
			MID->SetScalarParameterValue(TEXT("SSS_Brightness"), 0.35f);
			MID->SetScalarParameterValue(TEXT("RoughnessFix"), -0.22f);
		}
	}
	// Clothes: darker with dirt and soaked through.
	const float Dirt = 0.55f + 0.1f * (BodyVariant % 3);
	for (USkeletalMeshComponent* C : Clothes)
	{
		for (int32 Slot = 0; Slot < C->GetNumMaterials(); ++Slot)
		{
			if (UMaterialInstanceDynamic* MID = C->CreateDynamicMaterialInstance(Slot))
			{
				MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(Dirt, Dirt * 0.95f, Dirt * 0.85f));
				MID->SetScalarParameterValue(TEXT("RoughnessFix"), -0.15f);
			}
		}
	}
}

void ADawnRunZombie::TickBodyAnim()
{
	if (!bSkeletal || GetWorld()->GetTimeSeconds() < AttackAnimUntil) { return; }
	const float Speed = GetVelocity().Size2D() / GetActorScale3D().X;
	const int32 Want = Speed < 20.f ? 0 : (Speed < 300.f || !AnimLoops[2] ? 1 : 2);
	UAnimSequenceBase* Anim = AnimLoops[Want] ? AnimLoops[Want].Get() : AnimLoops[0].Get();
	if (!Anim) { return; }
	if (Anim != PlayingLoop)
	{
		GetMesh()->PlayAnimation(Anim, true);
		// Start each zombie at a random point in the clip so a crowd does not march in step.
		GetMesh()->SetPosition(FMath::FRand() * Anim->GetPlayLength(), false);
		PlayingLoop = Anim;
	}
	// Match the feet to ground speed so walkers do not skate.
	GetMesh()->SetPlayRate(Want == 1 ? FMath::Clamp(Speed / WalkClipSpeed, 0.6f, 2.2f) : (Want == 2 ? FMath::Clamp(Speed / 500.f, 0.7f, 1.5f) : 1.f));
}

void ADawnRunZombie::PlayOneShot(UAnimSequenceBase* Anim, float Rate, float MaxSeconds)
{
	if (!Anim || bDead) { return; }
	GetMesh()->PlayAnimation(Anim, false);
	GetMesh()->SetPlayRate(Rate);
	// Long clips are cut short so the zombie goes back to chasing.
	AttackAnimUntil = GetWorld()->GetTimeSeconds() + FMath::Min(Anim->GetPlayLength() / Rate, MaxSeconds);
	PlayingLoop = nullptr;
}

void ADawnRunZombie::Moan()
{
	if (bDead) { GetWorldTimerManager().ClearTimer(MoanTimer); return; }
	if (FMath::FRand() < 0.5f) { return; } // half the zombies stay quiet each beat, so a crowd is not a choir
	const float Pitch = Type == EZombieType::Runner ? 1.2f : (Type == EZombieType::Brute || Type == EZombieType::Boss ? 0.7f : 1.f);
	DawnRunFX::Sound(GetWorld(), TEXT("S_Zombie_Moan"), GetActorLocation(), 0.8f, Pitch, 6);
}

void ADawnRunZombie::MulticastScream_Implementation()
{
	DawnRunFX::Sound(GetWorld(), TEXT("S_Scream"), GetActorLocation(), 1.f, 1.35f);
	if (bSkeletal) { PlayOneShot(PickAnim(AnimScream), 1.2f, 2.5f); }
}

ADawnRunCharacter* ADawnRunZombie::PickTarget() const
{
	ADawnRunCharacter* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->GetController() || It->IsDead()) { continue; }
		// Standing players first; downed ones only if nobody is standing. Runners hunt the cure carrier.
		float Score = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) + (It->IsDowned() ? 1e12f : 0.f);
		if (Type == EZombieType::Runner && It->HasCure()) { Score *= 0.25f; }
		if (Score < BestScore) { BestScore = Score; Best = *It; }
	}
	return Best;
}

bool ADawnRunZombie::CanReach(const AActor* Target) const
{
	if (!Target) { return false; }
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunZombieReach), false, this);
	Params.AddIgnoredActor(Target);
	// Static level geometry and dynamic blockers (rubble, ANVIL's wall). Other pawns do not count.
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	const FVector From = GetActorLocation() + FVector(0, 0, 40.f * GetActorScale3D().Z);
	const FVector To = Target->GetActorLocation() + FVector(0, 0, 30.f);
	// Object queries also report overlap-only things (pickup triggers): skip past those, only real blockers count.
	for (int32 Tries = 0; Tries < 4; ++Tries)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, To, Objects, Params)) { return true; }
		const UPrimitiveComponent* C = Hit.GetComponent();
		if (C && C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block) { return false; }
		Params.AddIgnoredComponent(C);
	}
	return true;
}

void ADawnRunZombie::Recycle(const TCHAR* Why)
{
	if (bDead || IsActorBeingDestroyed()) { return; }
	UE_LOG(LogTemp, Log, TEXT("DawnRun zombie recycled (%s) at %s"), Why, *GetActorLocation().ToCompactString());
	bDead = true;
	ReleasePin(0.f);
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnZombieRecycled(this); }
	Destroy();
}

float ADawnRunZombie::ZombieDamageScale() const
{
	const ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>();
	return GM ? GM->GetZombieDamageScale() : 1.f;
}

void ADawnRunZombie::Think()
{
	if (bDead) { return; }
	if (GetActorLocation().Z < FellOutZ) { Recycle(TEXT("fell out of the level")); return; }
	if (GetWorld()->GetTimeSeconds() < StunnedUntil) { return; }
	ADawnRunCharacter* Target = PickTarget();
	AAIController* AI = Cast<AAIController>(GetController());
	if (!Target || !AI) { return; }

	const float Now = GetWorld()->GetTimeSeconds();

	// Grabber holding someone: stay on them and hurt them until freed, downed or the pin times out.
	if (ADawnRunCharacter* Held = Pinned.Get())
	{
		if (Held->IsOut() || Now - PinStart > PinMaxSeconds) { ReleasePin(PinCooldown); }
		else
		{
			AI->StopMovement();
			FDamageEvent Event;
			Held->TakeDamage(PinDps * 0.25f * ZombieDamageScale(), Event, AI, this); // Think runs every 0.25 s
			if (FMath::FRand() < 0.08f) { MulticastAttack(); } // about one snarl every 3 s while holding
			return;
		}
	}

	const float Dist = FVector::Dist(Target->GetActorLocation(), GetActorLocation());

	// Stuck behind geometry (or wedged in it) far from everyone: free the slot for a zombie that can play.
	// Progress is getting closer OR covering ground: a detour round the yard fence first leads away from the target.
	if (Dist < ClosestDist - 50.f || FVector::DistSquared2D(GetActorLocation(), ProgressPos) > FMath::Square(400.f))
	{
		ClosestDist = FMath::Min(ClosestDist, Dist); LastProgressTime = Now; ProgressPos = GetActorLocation();
	}
	if (Now - LastProgressTime > StuckSeconds)
	{
		const bool bExempt = Type == EZombieType::Boss || bDropsKeycard;
		if (!bExempt && Dist > StuckMinDistance && !CanReach(Target))
		{
			const UPathFollowingComponent* PF = AI->GetPathFollowingComponent();
			const bool bPartial = PF && PF->GetPath().IsValid() && PF->GetPath()->IsPartial();
			UE_LOG(LogTemp, Log, TEXT("DawnRun stuck zombie at %s: target at %s, partial path %d"), *GetActorLocation().ToCompactString(), *Target->GetActorLocation().ToCompactString(), bPartial);
			Recycle(TEXT("stuck"));
			return;
		}
		ClosestDist = Dist;
		LastProgressTime = Now;
		ProgressPos = GetActorLocation();
	}

	// Brute charge: a short burst of speed when it gets in range.
	if (Type == EZombieType::Brute)
	{
		// It stops and roars first (MulticastChargeWindup), so players get a fair moment to dodge or turn.
		if (Dist < 900.f && Dist > 300.f && Now >= NextChargeTime && CanReach(Target))
		{
			ChargeStart = Now + BruteWindup;
			NextChargeTime = ChargeStart + 7.f;
			GetCharacterMovement()->MaxWalkSpeed = 30.f;
			MulticastChargeWindup();
		}
		else if (Now < ChargeStart)
		{
			GetCharacterMovement()->MaxWalkSpeed = 30.f;
		}
		else if (Now < ChargeStart + BruteChargeTime)
		{
			GetCharacterMovement()->MaxWalkSpeed = 620.f;
		}
		else
		{
			GetCharacterMovement()->MaxWalkSpeed = BaseSpeed;
		}
	}

	if (Type == EZombieType::Screamer && !bScreamed && Dist < ScreamRange)
	{
		bScreamed = true;
		MulticastScream();
		if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnScream(this); }
	}

	// Close enough AND nothing solid in between; otherwise keep walking the navmesh path round to them.
	if (Dist <= AttackRange && CanReach(Target))
	{
		AI->StopMovement();
		if (Type == EZombieType::Grabber && Now >= NextPinTime && !Target->IsOut() && !Target->IsPinned())
		{
			Pinned = Target;
			PinStart = Now;
			Target->SetPinnedBy(this);
			MulticastAttack();
			UE_LOG(LogTemp, Log, TEXT("DawnRun Grabber pinned %s"), Target->GetHeroInfo().Name);
			return;
		}
		if (Now - LastAttackTime >= AttackInterval && !Target->IsDowned())
		{
			LastAttackTime = Now;
			FDamageEvent Event;
			Target->TakeDamage(AttackDamage * ZombieDamageScale(), Event, AI, this);
			MulticastAttack();
		}
		return;
	}
	const EPathFollowingRequestResult::Type R = AI->MoveToActor(Target, AttackRange * 0.6f, true, true, true);
	if (R == EPathFollowingRequestResult::Failed && ++GDawnRunFailedMoves % 50 == 1)
	{
		// Sampled so a broken navmesh shows where it is broken without flooding the log.
		UE_LOG(LogTemp, Warning, TEXT("DawnRun move failed: zombie at %s, target at %s"), *GetActorLocation().ToCompactString(), *Target->GetActorLocation().ToCompactString());
	}
}

float ADawnRunZombie::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDead) { return 0.f; }

	// Radial damage (sticky bomb) gets its falloff from the engine.
	if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		DamageAmount = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	}

	bool bHeadshot = false;
	bool bBack = false;
	FVector HitDir = GetActorForwardVector() * -1.f;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		const float HeadZ = GetActorLocation().Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 30.f * GetActorScale3D().Z;
		const FString Bone = Point.HitInfo.BoneName.ToString();
		bHeadshot = Point.HitInfo.BoneName.IsNone() ? Point.HitInfo.ImpactPoint.Z >= HeadZ : (Bone.Contains(TEXT("head")) || Bone.Contains(TEXT("neck")));
		HitDir = Point.ShotDirection;
		// The shot travels the way the zombie faces = it hit the back.
		bBack = FVector::DotProduct(FVector(Point.ShotDirection).GetSafeNormal2D(), GetActorForwardVector().GetSafeNormal2D()) > 0.4f;
	}

	const bool bMarked = MarkedUntil > GetWorld()->GetTimeSeconds();
	const float Applied = DamageAmount * DamageScale(DamageEvent.IsOfType(FRadialDamageEvent::ClassID), bHeadshot, bBack, EventInstigator) * (bMarked ? 1.5f : 1.f);
	Health -= Applied;
	bLastHitHeadshot = bHeadshot;

	if (Health <= 0.f)
	{
		UE_LOG(LogTemp, Log, TEXT("DawnRun zombie killed by %s (causer %s, instigator %s, %.0f dmg)"),
			*GetNameSafe(DamageEvent.DamageTypeClass), *GetNameSafe(DamageCauser), *GetNameSafe(EventInstigator), Applied);
		Die(EventInstigator, HitDir, bHeadshot);
	}
	return Applied;
}

float ADawnRunZombie::DamageScale(bool bRadial, bool bHeadshot, bool bBack, AController*)
{
	if (Type == EZombieType::Brute)
	{
		if (bRadial || bHeadshot) { return 1.f; }   // bombs and the unarmored head do full damage
		return bBack ? BruteBackScale : BruteFrontScale;
	}
	return bHeadshot ? HeadshotMultiplier : 1.f;
}

void ADawnRunZombie::Die(AController* Killer, const FVector& HitDir, bool bHeadshot)
{
	if (bDead) { return; }
	bDead = true;
	Health = 0.f;
	ReleasePin(0.f);
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	if (AAIController* AI = Cast<AAIController>(GetController())) { AI->StopMovement(); }
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->DisableMovement();
	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnZombieKilled(this, Killer, bHeadshot); }
	MulticastDie(HitDir, bHeadshot);
	SetLifeSpan(6.f);
}

void ADawnRunZombie::Stun(float Seconds)
{
	if (bDead) { return; }
	StunnedUntil = FMath::Max(StunnedUntil, GetWorld()->GetTimeSeconds() + Seconds);
	ReleasePin(PinCooldown); // a teammate's shove knocks a Grabber off
	if (AAIController* AI = Cast<AAIController>(GetController())) { AI->StopMovement(); }
}

void ADawnRunZombie::Mark(float Seconds)
{
	if (!bDead) { MarkedUntil = GetWorld()->GetTimeSeconds() + Seconds; }
}

void ADawnRunZombie::Finish(AController* Killer, const FVector& Direction)
{
	bLastHitHeadshot = false;
	Die(Killer, Direction, false);
}

void ADawnRunZombie::MulticastDie_Implementation(FVector_NetQuantizeNormal HitDirection, bool bHeadshot)
{
	bDead = true; // clients too: stops moans, anim ticks and scan marks on corpses
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (UStaticMeshComponent* Part : ArmorParts) { if (Part) { Part->SetVisibility(false); } }
	if (BackSpot) { BackSpot->SetVisibility(false); }
	DawnRunFX::BloodPool(GetWorld(), GetActorLocation(), GetActorScale3D().X);
	if (bSkeletal)
	{
		// Skeletal ragdoll; the corpse must not stop shots meant for the zombie behind it.
		USkeletalMeshComponent* M = GetMesh();
		M->SetCollisionProfileName(TEXT("Ragdoll"));
		M->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		M->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		M->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		M->SetAllBodiesSimulatePhysics(true);
		M->WakeAllRigidBodies();
		M->AddImpulse(FVector(HitDirection) * 250.f + FVector(0, 0, 60.f), NAME_None, true);
		// Headshot gore: the head is gone.
		if (bHeadshot) { M->HideBoneByName(TEXT("head"), PBO_None); }
		else { M->AddImpulse(FVector(HitDirection) * 120.f, TEXT("spine_03"), true); }
	}
	const bool bPuppet = !bSkeletal && Puppet && Puppet->IsBuilt();
	if (bPuppet) { Puppet->Ragdoll(FVector(HitDirection), bHeadshot); }
	if (bHeadshot) { DawnRunFX::Blood(GetWorld(), GetActorLocation() + FVector(0, 0, 70.f) * GetActorScale3D().Z, FVector(HitDirection), 2.f); }
	for (UStaticMeshComponent* Piece : { BodyMesh.Get(), HeadMesh.Get() })
	{
		if (bPuppet || bSkeletal) { break; }   // the puppet's parts or the ragdoll fall instead
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		// Shots trace Visibility. The PhysicsActor profile blocks it, so for 6 s every corpse soaked up
		// bullets meant for the live zombies behind it (they seemed not to die). Let shots pass through.
		Piece->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Piece->SetSimulatePhysics(true);
	}
	if (Type == EZombieType::Brute || Type == EZombieType::Boss) { DawnRunFX::Sound(GetWorld(), TEXT("S_Brute_Roar"), GetActorLocation(), 1.f, 0.6f); }
	else { DawnRunFX::Sound(GetWorld(), TEXT("S_Zombie_Death"), GetActorLocation(), 0.9f, Type == EZombieType::Runner ? 1.15f : 1.f, 4); }
	const FVector Dir = FVector(HitDirection);
	if (bPuppet || bSkeletal) { return; }
	BodyMesh->AddImpulse(Dir * 300.f + FVector(0, 0, 80.f), NAME_None, true);
	// Limb pop: a headshot sends the head flying.
	HeadMesh->AddImpulse(Dir * (bHeadshot ? 900.f : 200.f) + FVector(0, 0, bHeadshot ? 500.f : 100.f), NAME_None, true);
}

void ADawnRunZombie::BuildBruteArmor()
{
	if (BackSpot) { return; }
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!Cube || !Sphere) { return; }
	// Armor rides on the animated torso when there is one, so it leans and sways with the body.
	USceneComponent* Root = (Puppet && Puppet->GetSpine()) ? Puppet->GetSpine() : static_cast<USceneComponent*>(GetCapsuleComponent());

	// Hunched: head low and forward, like it is leading with its shoulders.
	HeadMesh->SetRelativeLocation(FVector(18.f, 0.f, 58.f));

	// Riveted plates (dark metal) on the chest and both shoulders: the parts that shrug off bullets.
	const FLinearColor Plate(0.06f, 0.06f, 0.07f);
	ArmorParts.Add(MakePart(this, Root, Cube, FVector(24.f, 0.f, 18.f), FRotator(-8.f, 0.f, 0.f), FVector(0.12f, 0.62f, 0.7f)));
	ArmorParts.Add(MakePart(this, Root, Cube, FVector(22.f, 0.f, -28.f), FRotator(6.f, 0.f, 0.f), FVector(0.1f, 0.55f, 0.36f)));
	ArmorParts.Add(MakePart(this, Root, Cube, FVector(4.f, 34.f, 46.f), FRotator(0.f, 0.f, 22.f), FVector(0.5f, 0.24f, 0.14f)));
	ArmorParts.Add(MakePart(this, Root, Cube, FVector(4.f, -34.f, 46.f), FRotator(0.f, 0.f, -22.f), FVector(0.5f, 0.24f, 0.14f)));
	for (UStaticMeshComponent* Part : ArmorParts)
	{
		if (UMaterialInstanceDynamic* M = Part->CreateDynamicMaterialInstance(0)) { M->SetVectorParameterValue(TEXT("Color"), Plate); }
	}

	// The weak spot: an exposed, glowing growth between the shoulder blades. Hit it from behind for 3x.
	BackSpot = MakePart(this, Root, Sphere, FVector(-26.f, 0.f, 26.f), FRotator::ZeroRotator, FVector(0.34f, 0.42f, 0.42f));
	BackSpot->SetCastShadow(false);
	if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Emissive.M_Emissive")))
	{
		BackSpotMID = UMaterialInstanceDynamic::Create(Glow, this);
		BackSpot->SetMaterial(0, BackSpotMID);
	}
	else
	{
		BackSpotMID = BackSpot->CreateDynamicMaterialInstance(0);
	}
	if (BackSpotMID)
	{
		BackSpotMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.35f, 0.05f));
		BackSpotMID->SetScalarParameterValue(TEXT("Strength"), 6.f);
	}
}

void ADawnRunZombie::MulticastChargeWindup_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer) { return; }
	WindupGlowUntil = GetWorld()->GetTimeSeconds() + BruteWindup + BruteChargeTime;
	DawnRunFX::Sound(GetWorld(), TEXT("S_Brute_Roar"), GetActorLocation(), 1.f, 1.1f);
	DawnRunFeel::DustPuff(GetWorld(), GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 20.f), 180.f);
}

void ADawnRunZombie::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() == NM_DedicatedServer || bDead) { return; }
	TickFootsteps(DeltaSeconds);
	TickBodyAnim();

	if (BackSpotMID)
	{
		// A slow heartbeat glow; white hot while it winds up and charges.
		const float Now = GetWorld()->GetTimeSeconds();
		const bool bHot = Now < WindupGlowUntil;
		const float Beat = 0.5f + 0.5f * FMath::Sin(Now * (bHot ? 18.f : 3.f));
		BackSpotMID->SetScalarParameterValue(TEXT("Strength"), bHot ? 14.f + 10.f * Beat : 4.f + 4.f * Beat);
		BackSpotMID->SetVectorParameterValue(TEXT("Color"), bHot ? FLinearColor(1.f, 0.7f, 0.3f) : FLinearColor(1.f, 0.35f, 0.05f));
	}
}

void ADawnRunZombie::TickFootsteps(float DeltaSeconds)
{
	const FVector Pos = GetActorLocation();
	const FVector Moved = Pos - LastFootPos;
	LastFootPos = Pos;
	if (GetCharacterMovement()->IsFalling() || Moved.SizeSquared() > FMath::Square(300.f)) { return; }   // airborne, or a teleport/first frame
	StrideDistance += Moved.Size2D();

	const bool bHeavy = Type == EZombieType::Brute || Type == EZombieType::Boss;
	const float Stride = (bHeavy ? 95.f : 70.f) * GetActorScale3D().X;
	if (StrideDistance < Stride) { return; }
	StrideDistance = 0.f;

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	if (!Me) { return; }
	const float Dist = FVector::Dist(Me->GetActorLocation(), Pos);
	if (Dist > StepHearRange) { return; }

	const FVector Feet = Pos - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const DawnRunFeel::ESurface Surface = DawnRunFeel::SurfaceUnder(GetWorld(), Pos, this);
	if (bHeavy)
	{
		// Stomps you feel: a deep thud, a puff of dust, and the camera shakes when it is close.
		DawnRunFeel::Footstep(GetWorld(), Feet, Surface, 1.f, Type == EZombieType::Boss ? 0.5f : 0.62f);
		DawnRunFX::Sound(GetWorld(), TEXT("S_Stomp"), Feet, 0.9f, Type == EZombieType::Boss ? 0.8f : 1.f, 3);
		DawnRunFeel::DustPuff(GetWorld(), Feet + FVector(0, 0, 15.f), 70.f * GetActorScale3D().X);
		if (ADawnRunCharacter* Hero = Cast<ADawnRunCharacter>(Me))
		{
			Hero->AddShake(FMath::GetMappedRangeValueClamped(FVector2D(300.f, 1500.f), FVector2D(Type == EZombieType::Boss ? 0.5f : 0.3f, 0.f), Dist));
		}
	}
	else
	{
		// Shuffling, dragging steps: quieter and lower than a player's.
		DawnRunFeel::Footstep(GetWorld(), Feet, Surface, Type == EZombieType::Runner ? 0.45f : 0.3f, Type == EZombieType::Runner ? 1.05f : 0.85f);
	}
}

void ADawnRunZombie::MulticastAttack_Implementation()
{
	switch (Type)
	{
	case EZombieType::Brute:
	case EZombieType::Boss:    DawnRunFX::Sound(GetWorld(), TEXT("S_Brute_Attack"), GetActorLocation(), 1.f, Type == EZombieType::Boss ? 0.7f : 1.f); break;
	case EZombieType::Grabber: DawnRunFX::Sound(GetWorld(), TEXT("S_Grabber_Pin"), GetActorLocation(), 1.f, 1.1f); break;
	default:                   DawnRunFX::Sound(GetWorld(), TEXT("S_Zombie_Attack"), GetActorLocation(), 0.9f, 1.f, 4); break;
	}
	if (bSkeletal)
	{
		PlayOneShot(PickAnim(AnimAttack), 1.6f, 1.2f);
		return;
	}
	if (Puppet) { Puppet->Attack(); }
	// Lunge the head forward so a hit reads even without animation.
	HeadMesh->SetRelativeLocation(FVector(28.f, 0.f, 66.f));
	FTimerHandle Reset;
	GetWorldTimerManager().SetTimer(Reset, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!bDead && HeadMesh) { HeadMesh->SetRelativeLocation(Type == EZombieType::Brute ? FVector(18.f, 0.f, 58.f) : FVector(8.f, 0.f, 72.f)); }
	}), 0.2f, false);
}

void ADawnRunZombie::ReleasePin(float Cooldown)
{
	if (ADawnRunCharacter* Held = Pinned.Get())
	{
		Held->SetPinnedBy(nullptr);
		UE_LOG(LogTemp, Log, TEXT("DawnRun Grabber released %s (dead %d, held %.1fs)"), Held->GetHeroInfo().Name, bDead ? 1 : 0, GetWorld()->GetTimeSeconds() - PinStart);
	}
	Pinned = nullptr;
	NextPinTime = GetWorld()->GetTimeSeconds() + Cooldown;
}

void ADawnRunZombie::EndPlay(const EEndPlayReason::Type Reason)
{
	// Never leave a player frozen if a Grabber is removed some way other than Die().
	if (HasAuthority()) { ReleasePin(0.f); }
	Super::EndPlay(Reason);
}
