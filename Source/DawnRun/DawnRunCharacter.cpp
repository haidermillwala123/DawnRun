#include "DawnRunCharacter.h"

#include "DawnRunGameMode.h"
#include "DawnRunZombie.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ADawnRunCharacter::ADawnRunCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f);
	// Shots trace the Visibility channel, so players must block it to be hit.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	bUseControllerRotationYaw = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
	Camera->bUsePawnControlRotation = true;

	// shortcut: engine basic shapes stand in for the hero mesh and gun until the Sketchfab/Mixamo import (day 3)
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(GetCapsuleComponent());
	BodyMesh->SetRelativeScale3D(FVector(0.8f, 0.8f, 1.84f));
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetOwnerNoSee(true);
	BodyMesh->SetCanEverAffectNavigation(false);
	if (Cylinder.Succeeded()) { BodyMesh->SetStaticMesh(Cylinder.Object); }

	GunMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GunMesh"));
	GunMesh->SetupAttachment(Camera);
	GunMesh->SetRelativeLocation(FVector(40.f, 18.f, -18.f));
	GunMesh->SetRelativeScale3D(FVector(0.5f, 0.06f, 0.08f));
	GunMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GunMesh->SetOnlyOwnerSee(true);
	GunMesh->CastShadow = false;
	if (Cube.Succeeded()) { GunMesh->SetStaticMesh(Cube.Object); }

	DefaultWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	Health = MaxHealth;
}

void ADawnRunCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADawnRunCharacter, Health);
	DOREPLIFETIME(ADawnRunCharacter, bDowned);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, ReviveProgress, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, AmmoInMag, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, AmmoReserve, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, bReloading, COND_OwnerOnly);
}

// ---------- Input (built in code: no .uasset files to lock or merge) ----------

void ADawnRunCharacter::BuildInput()
{
	if (MappingContext) { return; }

	MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;
	LookAction = NewObject<UInputAction>(this, TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;
	JumpAction = NewObject<UInputAction>(this, TEXT("IA_Jump"));
	FireAction = NewObject<UInputAction>(this, TEXT("IA_Fire"));
	InteractAction = NewObject<UInputAction>(this, TEXT("IA_Interact"));
	ReloadAction = NewObject<UInputAction>(this, TEXT("IA_Reload"));

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Default"));

	// WASD to a 2D axis: X = right, Y = forward.
	auto AddSwizzle = [this](FEnhancedActionKeyMapping& Mapping)
	{
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(this);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
	};
	AddSwizzle(MappingContext->MapKey(MoveAction, EKeys::W));
	{
		FEnhancedActionKeyMapping& S = MappingContext->MapKey(MoveAction, EKeys::S);
		AddSwizzle(S);
		S.Modifiers.Add(NewObject<UInputModifierNegate>(this));
	}
	MappingContext->MapKey(MoveAction, EKeys::A).Modifiers.Add(NewObject<UInputModifierNegate>(this));
	MappingContext->MapKey(MoveAction, EKeys::D);

	MappingContext->MapKey(LookAction, EKeys::Mouse2D);
	MappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	MappingContext->MapKey(FireAction, EKeys::LeftMouseButton);
	MappingContext->MapKey(InteractAction, EKeys::F);
	MappingContext->MapKey(ReloadAction, EKeys::R);
}

void ADawnRunCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	APlayerController* PC = Cast<APlayerController>(Controller);
	if (!PC || !PC->IsLocalController()) { return; }

	BuildInput();
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(MappingContext, 0);
	}
}

void ADawnRunCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	BuildInput();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input) { return; }

	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ADawnRunCharacter::Move);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ADawnRunCharacter::Look);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	Input->BindAction(FireAction, ETriggerEvent::Started, this, &ADawnRunCharacter::FirePressed);
	Input->BindAction(FireAction, ETriggerEvent::Completed, this, &ADawnRunCharacter::FireReleased);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &ADawnRunCharacter::ReloadPressed);
	Input->BindAction(InteractAction, ETriggerEvent::Started, this, &ADawnRunCharacter::InteractPressed);
	Input->BindAction(InteractAction, ETriggerEvent::Completed, this, &ADawnRunCharacter::InteractReleased);
}

void ADawnRunCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void ADawnRunCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(-Axis.Y);
}

// ---------- Shooting ----------

void ADawnRunCharacter::FirePressed()
{
	// Full auto while held.
	FireOnce();
	GetWorldTimerManager().SetTimer(AutoFireTimer, this, &ADawnRunCharacter::FireOnce, FireInterval, true);
}

void ADawnRunCharacter::FireReleased()
{
	GetWorldTimerManager().ClearTimer(AutoFireTimer);
}

void ADawnRunCharacter::FireOnce()
{
	if (bDowned || bReloading) { return; }
	if (AmmoInMag <= 0) { FireReleased(); ReloadPressed(); return; }

	const FVector Start = Camera->GetComponentLocation();
	const FVector Direction = GetControlRotation().Vector();

	// Instant local tracer so the shooter never waits on the server to see their shot.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunFirePreview), true, this);
	const FVector End = Start + Direction * WeaponRange;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	DrawShot(GunMesh->GetComponentLocation(), bHit ? Hit.ImpactPoint : End, bHit && Cast<ADawnRunCharacter>(Hit.GetActor()) != nullptr);

	ServerFire(Start, Direction);

	// Recoil kick: small, mostly vertical, a little random sideways.
	AddControllerPitchInput(-0.35f);
	AddControllerYawInput(FMath::FRandRange(-0.12f, 0.12f));
}

void ADawnRunCharacter::DevShootAt(const FVector& Target)
{
	if (AmmoInMag <= 0) { ServerReload_Implementation(); return; }
	const FVector Start = Camera->GetComponentLocation();
	ServerFire_Implementation(Start, (Target - Start).GetSafeNormal());
}

void ADawnRunCharacter::ReloadPressed()
{
	if (!bDowned && !bReloading && AmmoInMag < MagSize && AmmoReserve > 0) { ServerReload(); }
}

void ADawnRunCharacter::ServerReload_Implementation()
{
	if (bDowned || bReloading || AmmoInMag >= MagSize || AmmoReserve <= 0) { return; }
	bReloading = true;
	GetWorldTimerManager().SetTimer(ReloadTimer, this, &ADawnRunCharacter::FinishReload, ReloadSeconds, false);
}

void ADawnRunCharacter::FinishReload()
{
	const int32 Moved = FMath::Min(MagSize - AmmoInMag, AmmoReserve);
	AmmoInMag += Moved;
	AmmoReserve -= Moved;
	bReloading = false;
}

bool ADawnRunCharacter::AddReserveAmmo(int32 Amount)
{
	if (AmmoReserve >= MaxReserve) { return false; }
	AmmoReserve = FMath::Min(MaxReserve, AmmoReserve + Amount);
	return true;
}

bool ADawnRunCharacter::Heal(float Amount)
{
	if (bDowned || Health >= MaxHealth) { return false; }
	Health = FMath::Min(MaxHealth, Health + Amount);
	OnRep_Health();
	return true;
}

void ADawnRunCharacter::ClientConfirmHit_Implementation(bool bKill)
{
	LastHitMarkerTime = GetWorld()->GetTimeSeconds();
	bLastHitKill = bKill;
}

void ADawnRunCharacter::ServerFire_Implementation(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (bDowned || bReloading || AmmoInMag <= 0 || Now - LastFireTime < FireInterval * 0.9f) { return; }
	// Reject shots that claim to start far from where this player actually is.
	if (FVector::DistSquared(Start, Camera->GetComponentLocation()) > FMath::Square(200.f)) { return; }
	LastFireTime = Now;
	--AmmoInMag;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunFire), true, this);
	const FVector End = Start + FVector(Direction) * WeaponRange;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);

	bool bHitCharacter = false;
	if (bHit && Hit.GetActor())
	{
		bHitCharacter = Cast<ADawnRunCharacter>(Hit.GetActor()) != nullptr;
		ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>();
		const bool bFriendly = bHitCharacter && !(GM && GM->IsFriendlyFireOn());
		if (!bFriendly)
		{
			UGameplayStatics::ApplyPointDamage(Hit.GetActor(), WeaponDamage, FVector(Direction), Hit, GetController(), this, UDamageType::StaticClass());
		}
		if (ADawnRunZombie* Zombie = Cast<ADawnRunZombie>(Hit.GetActor()))
		{
			ClientConfirmHit(Zombie->IsDead());
		}
	}
	MulticastFireFX(GunMesh->GetComponentLocation(), bHit ? FVector(Hit.ImpactPoint) : End, bHitCharacter);
}

void ADawnRunCharacter::MulticastFireFX_Implementation(FVector_NetQuantize Start, FVector_NetQuantize End, bool bHitCharacter)
{
	if (IsLocallyControlled()) { return; } // already drawn when fired
	DrawShot(Start, End, bHitCharacter);
}

void ADawnRunCharacter::DrawShot(const FVector& Start, const FVector& End, bool bHitCharacter) const
{
	// shortcut: debug lines as tracers, replaced by Niagara in the feel pack (day 3)
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer) { return; }
	DrawDebugLine(World, Start, End, FColor(255, 200, 120), false, 0.06f, 0, 1.2f);
	DrawDebugPoint(World, End, 10.f, bHitCharacter ? FColor::Red : FColor::White, false, 0.3f);
}

// ---------- Health, downed ----------

float ADawnRunCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDowned || DamageAmount <= 0.f) { return 0.f; }

	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Clamp(Health - Applied, 0.f, MaxHealth);
	OnRep_Health();
	if (Health <= 0.f) { SetDowned(true); }
	return Applied;
}

void ADawnRunCharacter::SetDowned(bool bNewDowned)
{
	if (!HasAuthority() || bDowned == bNewDowned) { return; }
	bDowned = bNewDowned;
	if (bDowned)
	{
		CancelRevive();
		GetWorldTimerManager().ClearTimer(ReloadTimer);
		bReloading = false;
	}
	OnRep_Downed();

	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>())
	{
		GM->OnPlayerDownedChanged(this);
	}
}

void ADawnRunCharacter::OnRep_Health()
{
	// Drives the HUD's red damage flash on the owning screen.
	if (Health < LastSeenHealth && GetWorld()) { LastDamagedTime = GetWorld()->GetTimeSeconds(); }
	LastSeenHealth = Health;
}

void ADawnRunCharacter::OnRep_Downed()
{
	GetCharacterMovement()->MaxWalkSpeed = bDowned ? 120.f : DefaultWalkSpeed;
	// Lay the stand-in body on its side so everyone can read "downed" at a glance.
	BodyMesh->SetRelativeRotation(bDowned ? FRotator(90.f, 0.f, 0.f) : FRotator::ZeroRotator);
	BodyMesh->SetRelativeLocation(bDowned ? FVector(0.f, 0.f, -60.f) : FVector::ZeroVector);
	Camera->SetRelativeLocation(FVector(0.f, 0.f, bDowned ? -40.f : 64.f));
}

// ---------- Revive ----------

ADawnRunCharacter* ADawnRunCharacter::FindReviveTarget() const
{
	ADawnRunCharacter* Best = nullptr;
	float BestDistSq = FMath::Square(ReviveRange);
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		ADawnRunCharacter* Other = *It;
		if (Other == this || !Other->IsDowned()) { continue; }
		const float DistSq = FVector::DistSquared(Other->GetActorLocation(), GetActorLocation());
		if (DistSq <= BestDistSq) { Best = Other; BestDistSq = DistSq; }
	}
	return Best;
}

void ADawnRunCharacter::InteractPressed() { ServerStartRevive(); }
void ADawnRunCharacter::InteractReleased() { ServerStopRevive(); }

void ADawnRunCharacter::ServerStartRevive_Implementation()
{
	if (bDowned || ReviveTarget.IsValid()) { return; }
	ADawnRunCharacter* Target = FindReviveTarget();
	if (!Target) { return; }

	ReviveTarget = Target;
	ReviveProgress = 0.f;
	GetWorldTimerManager().SetTimer(ReviveTimer, this, &ADawnRunCharacter::TickRevive, 0.1f, true);
}

void ADawnRunCharacter::ServerStopRevive_Implementation()
{
	CancelRevive();
}

void ADawnRunCharacter::TickRevive()
{
	ADawnRunCharacter* Target = ReviveTarget.Get();
	const bool bStillValid = Target && Target->IsDowned() && !bDowned
		&& FVector::DistSquared(Target->GetActorLocation(), GetActorLocation()) <= FMath::Square(ReviveRange * 1.25f);
	if (!bStillValid) { CancelRevive(); return; }

	ReviveProgress = FMath::Min(1.f, ReviveProgress + 0.1f / ReviveSeconds);
	if (ReviveProgress >= 1.f)
	{
		Target->Health = ReviveHealth;
		Target->OnRep_Health();
		Target->SetDowned(false);
		CancelRevive();
	}
}

void ADawnRunCharacter::CancelRevive()
{
	GetWorldTimerManager().ClearTimer(ReviveTimer);
	ReviveTarget.Reset();
	ReviveProgress = 0.f;
}
