#include "DawnRunCharacter.h"


#include "DawnRunGameMode.h"
#include "DawnRunZombie.h"
#include "DawnRunGameState.h"
#include "DawnRunHUD.h"
#include "DawnRunPickup.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "DawnRunFX.h"
#include "DawnRunVisuals.h"
#include "DawnRunAtmosphere.h"
#include "Engine/OverlapResult.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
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
#include "HAL/IConsoleManager.h"

// Dev auto-shoot only: the bot fights with the knife instead of its guns (melee test).
static TAutoConsoleVariable<int32> CVarDevKnife(TEXT("dawnrun.DevKnife"), 0, TEXT("1 = the dev auto-shoot bot uses the knife"));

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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cooler(TEXT("/Game/Meshes/AAA/SM_AAA_CureCooler.SM_AAA_CureCooler"));
	CarriedCure = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CarriedCure"));
	CarriedCure->SetupAttachment(GetCapsuleComponent());
	CarriedCure->SetRelativeLocation(FVector(-35.f, 0.f, 9.f));
	CarriedCure->SetRelativeRotation(FRotator(8.f, 90.f, 0.f));
	CarriedCure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CarriedCure->SetCanEverAffectNavigation(false);
	CarriedCure->SetOwnerNoSee(true); // no obstruction in the first-person camera
	CarriedCure->SetVisibility(false);
	if (Cooler.Succeeded()) { CarriedCure->SetStaticMesh(Cooler.Object); }

	GunMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GunMesh"));
	GunMesh->SetupAttachment(Camera);
	GunMesh->SetRelativeLocation(FVector(40.f, 18.f, -18.f));
	GunMesh->SetRelativeScale3D(FVector(0.5f, 0.06f, 0.08f));
	GunMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GunMesh->SetOnlyOwnerSee(true);
	GunMesh->CastShadow = false;
	if (Cube.Succeeded()) { GunMesh->SetStaticMesh(Cube.Object); }
	// GunMesh stays as the (server-known) shot origin; what the player sees is the GunRig model.
	GunMesh->SetVisibility(false);

	GunRig = CreateDefaultSubobject<UDawnRunGunRig>(TEXT("GunRig"));
	GunRig->SetupAttachment(Camera);

	Puppet = CreateDefaultSubobject<UDawnRunPuppet>(TEXT("Puppet"));
	Puppet->SetupAttachment(GetCapsuleComponent());
	Puppet->bHideFromOwner = true;

	Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	Flashlight->SetupAttachment(Camera);
	Flashlight->SetRelativeLocation(FVector(72.f, 18.f, -12.f)); // ahead of the gun, so the beam does not light the gun itself
	Flashlight->SetIntensity(9000.f);
	Flashlight->SetAttenuationRadius(2600.f);
	Flashlight->SetInnerConeAngle(12.f);
	Flashlight->SetOuterConeAngle(26.f);
	Flashlight->SetLightColor(FLinearColor(1.f, 0.95f, 0.85f));
	Flashlight->SetCastShadows(false);
	// The beam shows in the volumetric fog (a visible cone of light, with dust in it: see ADawnRunAtmosphere).
	Flashlight->SetVolumetricScatteringIntensity(2.5f);

	MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
	MuzzleLight->SetupAttachment(Camera);
	MuzzleLight->SetRelativeLocation(FVector(70.f, 18.f, -14.f));
	MuzzleLight->SetIntensity(0.f);
	MuzzleLight->SetAttenuationRadius(900.f);
	MuzzleLight->SetLightColor(FLinearColor(1.f, 0.7f, 0.35f));
	MuzzleLight->SetCastShadows(false);

	PrimaryActorTick.bCanEverTick = true;
	DefaultWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	Health = MaxHealth;
}

void ADawnRunCharacter::SetHasCure(bool bNew)
{
	if (bHasCure == bNew) { return; }
	bHasCure = bNew;
	OnRep_HasCure();
}

void ADawnRunCharacter::OnRep_HasCure()
{
	CarriedCure->SetVisibility(bHasCure && CarriedCure->GetStaticMesh() != nullptr);
	if (bHasCure && CarriedCure->GetStaticMesh()) { UE_LOG(LogTemp, Display, TEXT("AAA cure cooler equipped")); }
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
	DOREPLIFETIME(ADawnRunCharacter, Hero);
	DOREPLIFETIME(ADawnRunCharacter, Weapon);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, OtherWeapon, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, StashMag, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, StashReserve, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, ActiveSlot, COND_OwnerOnly);
	DOREPLIFETIME(ADawnRunCharacter, bKnifeOut);
	DOREPLIFETIME(ADawnRunCharacter, bDead);
	DOREPLIFETIME(ADawnRunCharacter, bHasCure);
	DOREPLIFETIME(ADawnRunCharacter, SolAuraUntil);
	DOREPLIFETIME(ADawnRunCharacter, BleedOutTime);
	DOREPLIFETIME(ADawnRunCharacter, RespawnTime);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, AbilityReadyTime, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, CurePulseReadyTime, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, ShoveCharges, COND_OwnerOnly);
	DOREPLIFETIME(ADawnRunCharacter, PinnedBy);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, UltCharge, COND_OwnerOnly);
	DOREPLIFETIME(ADawnRunCharacter, PingSpot);
	DOREPLIFETIME(ADawnRunCharacter, PingAt);
	DOREPLIFETIME(ADawnRunCharacter, bPingZombie);
	DOREPLIFETIME_CONDITION(ADawnRunCharacter, bSprinting, COND_SkipOwner);   // the owner decides its own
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
	AbilityAction = NewObject<UInputAction>(this, TEXT("IA_Ability"));
	ShoveAction = NewObject<UInputAction>(this, TEXT("IA_Shove"));
	CurePulseAction = NewObject<UInputAction>(this, TEXT("IA_CurePulse"));
	PassCureAction = NewObject<UInputAction>(this, TEXT("IA_PassCure"));
	SkipAction = NewObject<UInputAction>(this, TEXT("IA_Skip"));
	AskAction = NewObject<UInputAction>(this, TEXT("IA_AskVale"));
	MissionMapAction = NewObject<UInputAction>(this, TEXT("IA_MissionMap"));
	PingAction = NewObject<UInputAction>(this, TEXT("IA_Ping"));
	UltAction = NewObject<UInputAction>(this, TEXT("IA_Ultimate"));
	Slot1Action = NewObject<UInputAction>(this, TEXT("IA_Slot1"));
	Slot2Action = NewObject<UInputAction>(this, TEXT("IA_Slot2"));
	Slot3Action = NewObject<UInputAction>(this, TEXT("IA_Slot3"));
	CycleAction = NewObject<UInputAction>(this, TEXT("IA_CycleWeapon"));
	PickupAction = NewObject<UInputAction>(this, TEXT("IA_PickupWeapon"));
	SprintAction = NewObject<UInputAction>(this, TEXT("IA_Sprint"));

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
	MappingContext->MapKey(AbilityAction, EKeys::Q);
	MappingContext->MapKey(ShoveAction, EKeys::V);
	MappingContext->MapKey(ShoveAction, EKeys::RightMouseButton);
	MappingContext->MapKey(CurePulseAction, EKeys::G);
	MappingContext->MapKey(PassCureAction, EKeys::T);
	MappingContext->MapKey(SkipAction, EKeys::Enter);
	MappingContext->MapKey(AskAction, EKeys::H);
	MappingContext->MapKey(MissionMapAction, EKeys::M);
	MappingContext->MapKey(PingAction, EKeys::Z);
	MappingContext->MapKey(PingAction, EKeys::MiddleMouseButton);
	MappingContext->MapKey(UltAction, EKeys::X);
	MappingContext->MapKey(Slot1Action, EKeys::One);
	MappingContext->MapKey(Slot2Action, EKeys::Two);
	MappingContext->MapKey(Slot3Action, EKeys::Three);
	MappingContext->MapKey(CycleAction, EKeys::MouseScrollUp);
	MappingContext->MapKey(CycleAction, EKeys::MouseScrollDown);
	MappingContext->MapKey(PickupAction, EKeys::E);
	MappingContext->MapKey(SprintAction, EKeys::LeftShift);
}

void ADawnRunCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	APlayerController* PC = Cast<APlayerController>(Controller);
	if (!PC || !PC->IsLocalController()) { return; }

	Flashlight->SetCastShadows(true);
	if (!AmbienceLoop) { AmbienceLoop = DawnRunFX::Loop2D(GetWorld(), TEXT("S_Amb_Night"), 0.6f); }

	// The menu leaves UI-only input on the viewport; take it back for play.
	PC->SetInputMode(FInputModeGameOnly());
	PC->bShowMouseCursor = false;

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
	Input->BindAction(AbilityAction, ETriggerEvent::Started, this, &ADawnRunCharacter::AbilityPressed);
	Input->BindAction(ShoveAction, ETriggerEvent::Started, this, &ADawnRunCharacter::ShovePressed);
	Input->BindAction(CurePulseAction, ETriggerEvent::Started, this, &ADawnRunCharacter::CurePulsePressed);
	Input->BindAction(PassCureAction, ETriggerEvent::Started, this, &ADawnRunCharacter::PassCurePressed);
	Input->BindAction(InteractAction, ETriggerEvent::Started, this, &ADawnRunCharacter::InteractPressed);
	Input->BindAction(InteractAction, ETriggerEvent::Completed, this, &ADawnRunCharacter::InteractReleased);
	Input->BindAction(SkipAction, ETriggerEvent::Started, this, &ADawnRunCharacter::SkipPressed);
	Input->BindAction(AskAction, ETriggerEvent::Started, this, &ADawnRunCharacter::AskValePressed);
	Input->BindAction(MissionMapAction, ETriggerEvent::Started, this, &ADawnRunCharacter::MissionMapPressed);
	Input->BindAction(PingAction, ETriggerEvent::Started, this, &ADawnRunCharacter::PingPressed);
	Input->BindAction(UltAction, ETriggerEvent::Started, this, &ADawnRunCharacter::UltPressed);
	Input->BindAction(Slot1Action, ETriggerEvent::Started, this, &ADawnRunCharacter::SelectSlot1);
	Input->BindAction(Slot2Action, ETriggerEvent::Started, this, &ADawnRunCharacter::SelectSlot2);
	Input->BindAction(Slot3Action, ETriggerEvent::Started, this, &ADawnRunCharacter::SelectKnife);
	Input->BindAction(CycleAction, ETriggerEvent::Started, this, &ADawnRunCharacter::CycleWeapon);
	Input->BindAction(PickupAction, ETriggerEvent::Started, this, &ADawnRunCharacter::PickupPressed);
	Input->BindAction(SprintAction, ETriggerEvent::Started, this, &ADawnRunCharacter::SprintPressed);
	Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &ADawnRunCharacter::SprintReleased);
}

void ADawnRunCharacter::MissionMapPressed()
{
	if (APlayerController* PC = Cast<APlayerController>(Controller); PC && PC->IsLocalController())
	{
		if (ADawnRunHUD* HUD = Cast<ADawnRunHUD>(PC->GetHUD())) { HUD->ToggleMissionMap(); }
	}
}

void ADawnRunCharacter::Move(const FInputActionValue& Value)
{
	if (IsPinned()) { return; }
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
	// No shooting through a cutscene: the horde is frozen and the camera is elsewhere.
	if (const ADawnRunGameState* GS = GetWorld()->GetGameState<ADawnRunGameState>())
	{
		if (!GS->CutsceneId.IsNone() && !GS->IsRunOver()) { return; }
	}
	// Full auto while held.
	FireOnce();
	// Holding the button with the knife keeps slashing at its own pace.
	GetWorldTimerManager().SetTimer(AutoFireTimer, this, &ADawnRunCharacter::FireOnce, bKnifeOut ? KnifeCooldown : FireInterval, true);
}

void ADawnRunCharacter::FireReleased()
{
	GetWorldTimerManager().ClearTimer(AutoFireTimer);
}

void ADawnRunCharacter::FireOnce()
{
	if (bKnifeOut) { KnifeSwing(); return; }
	if (IsOut() || bReloading || IsPinned()) { return; }
	if (AmmoInMag <= 0)
	{
		FireReleased();
		if (AmmoReserve > 0) { ReloadPressed(); } else { SwitchFromEmptyGun(); }
		return;
	}

	const FVector Start = Camera->GetComponentLocation();
	const FVector Direction = GetControlRotation().Vector();

	// Instant local tracer so the shooter never waits on the server to see their shot.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunFirePreview), true, this);
	const FVector End = Start + Direction * WeaponRange;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	DrawShot(GunRig->GetMuzzle(), bHit ? Hit.ImpactPoint : End, bHit && Cast<ADawnRunCharacter>(Hit.GetActor()) != nullptr);
	// The gun kicks, the flash pops and a hot casing flies out of the ejection port.
	GunRig->Kick(GetWeaponInfo().Recoil * 0.8f + 0.3f);
	DawnRunFeel::Shell(GetWorld(), GunRig->GetEjectPort(), Camera->GetRightVector(), IsShotgun(Weapon));

	ServerFire(Start, Direction);

	// Recoil kick: small, mostly vertical, a little random sideways.
	const float Kick = GetWeaponInfo().Recoil;
	AddControllerPitchInput(-Kick);
	AddControllerYawInput(FMath::FRandRange(-0.35f, 0.35f) * Kick);
}

void ADawnRunCharacter::DevShootAt(const FVector& Target)
{
	const FVector Start = Camera->GetComponentLocation();
	// Dry guns: the dev bot fights on with the knife, so the melee path gets exercised too.
	const bool bDevKnife = CVarDevKnife.GetValueOnGameThread() != 0;
	if ((bDevKnife || (AmmoInMag <= 0 && AmmoReserve <= 0)) && !bKnifeOut) { ServerSetKnife_Implementation(true); }
	if (bKnifeOut)
	{
		if (!bDevKnife && AmmoInMag + AmmoReserve > 0) { ServerSetKnife_Implementation(false); return; }
		ServerKnife_Implementation(Start, (Target - Start).GetSafeNormal());
		return;
	}
	if (AmmoInMag <= 0) { ServerReload_Implementation(); return; }
	ServerFire_Implementation(Start, (Target - Start).GetSafeNormal());
}

void ADawnRunCharacter::ReloadPressed()
{
	if (!bDowned && !bKnifeOut && !bReloading && AmmoInMag < MagSize && AmmoReserve > 0)
	{
		DawnRunFX::Sound2D(GetWorld(), GetWeaponInfo().ReloadSound, 0.7f);
		ServerReload();
	}
}

void ADawnRunCharacter::ServerReload_Implementation()
{
	if (bDowned || bKnifeOut || bReloading || AmmoInMag >= MagSize || AmmoReserve <= 0) { return; }
	bReloading = true;
	// The cure carrier reloads at half speed (GAME_DESIGN section 4).
	GetWorldTimerManager().SetTimer(ReloadTimer, this, &ADawnRunCharacter::FinishReload, GetWeaponInfo().ReloadSeconds * (bHasCure ? 2.f : 1.f), false);
}

void ADawnRunCharacter::FinishReload()
{
	const int32 Moved = FMath::Min(MagSize - AmmoInMag, AmmoReserve);
	AmmoInMag += Moved;
	AmmoReserve -= Moved;
	bReloading = false;
}

bool ADawnRunCharacter::AddReserveAmmo(int32 Mags)
{
	// Mags for the gun in hands, one mag for the gun in the other slot.
	bool bUsed = false;
	if (AmmoReserve < MaxReserve)
	{
		AmmoReserve = FMath::Min(MaxReserve, AmmoReserve + Mags * MagSize);
		bUsed = true;
	}
	if (OtherWeapon != EWeapon::None)
	{
		const FWeaponInfo& Other = ::GetWeaponInfo(OtherWeapon);
		if (StashReserve < Other.StartReserve * 2)
		{
			StashReserve = FMath::Min(Other.StartReserve * 2, StashReserve + Other.MagSize);
			bUsed = true;
		}
	}
	return bUsed;
}

bool ADawnRunCharacter::Heal(float Amount)
{
	if (bDowned || Health >= MaxHealth) { return false; }
	Health = FMath::Min(MaxHealth, Health + Amount);
	OnRep_Health();
	return true;
}

void ADawnRunCharacter::ClientDamageNumber_Implementation(FVector_NetQuantize Where, int32 Amount, bool bHead, bool bKill)
{
	const float Now = GetWorld()->GetTimeSeconds();
	DamagePops.RemoveAll([Now](const FDawnRunDamagePop& P) { return Now - P.Time > 1.f; });
	DamagePops.Add({ FVector(Where) + FMath::VRand() * 8.f, Amount, bHead, bKill, Now });
}

void ADawnRunCharacter::ClientHurtFrom_Implementation(FVector_NetQuantize From)
{
	const float Now = GetWorld()->GetTimeSeconds();
	Hurts.RemoveAll([Now](const FDawnRunHurt& H) { return Now - H.Time > 1.5f; });
	Hurts.Add({ FVector(From), Now });
	AddShake(0.25f);
}

void ADawnRunCharacter::ClientConfirmHit_Implementation(bool bKill, bool bHeadshot)
{
	LastHitMarkerTime = GetWorld()->GetTimeSeconds();
	DawnRunFX::Sound2D(GetWorld(), bKill ? TEXT("S_UI_Kill") : (bHeadshot ? TEXT("S_UI_HitHead") : TEXT("S_UI_Hit")));
	bLastHitKill = bKill;
	bLastHitHeadshot = bHeadshot;
	// Kill kick: a small camera punch stands in for hit-stop (time dilation would slow every player).
	if (bKill) { AddControllerPitchInput(-0.25f); }
}

void ADawnRunCharacter::ServerFire_Implementation(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsOut() || IsPinned() || bReloading || bKnifeOut || AmmoInMag <= 0) { return; }

	// Fire-rate guard as a small bucket (up to 2 shots banked) instead of a hard minimum gap:
	// the client's timer is steady, but packets arrive bunched, and a hard gap dropped real shots.
	ShotCredit = FMath::Min(2.f, ShotCredit + (Now - ShotCreditTime) / (FireInterval * 0.95f));
	ShotCreditTime = Now;
	if (ShotCredit < 1.f) { return; }

	// Reject shots that claim to start far from where this player actually is (allowing for lag).
	if (FVector::DistSquared(Start, Camera->GetComponentLocation()) > FMath::Square(350.f)) { return; }
	ShotCredit -= 1.f;
	LastFireTime = Now;
	--AmmoInMag;

	const FWeaponInfo& Info = GetWeaponInfo();
	ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>();
	bool bAnyZombie = false, bAnyKill = false, bAnyHead = false, bCenterHitChar = false;
	struct FDealt { float Damage = 0.f; FVector Where = FVector::ZeroVector; bool bHead = false; bool bKill = false; };
	TMap<TWeakObjectPtr<ADawnRunZombie>, FDealt> Dealt;
	FVector CenterEnd = Start + FVector(Direction) * Info.Range;

	// Each pellet gets its own spread cone (shotguns fire several, rifles one).
	for (int32 i = 0; i < Info.Pellets; ++i)
	{
		const FVector Dir = Info.SpreadDeg > 0.f ? FMath::VRandCone(FVector(Direction), FMath::DegreesToRadians(Info.SpreadDeg)) : FVector(Direction);
		const FVector End = Start + Dir * Info.Range;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunFire), true, this);

		// Penetrating guns (marksman, magnum, sniper) carry on through zombies, up to Penetration of them.
		for (int32 Pierce = 0; Pierce < FMath::Max(1, Info.Penetration); ++Pierce)
		{
			FHitResult Hit;
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
			if (i == 0 && Pierce == 0) { CenterEnd = bHit ? FVector(Hit.ImpactPoint) : End; }
			if (!bHit || !Hit.GetActor()) { break; }

			const bool bHitCharacter = Cast<ADawnRunCharacter>(Hit.GetActor()) != nullptr;
			if (i == 0 && Pierce == 0) { bCenterHitChar = bHitCharacter; }
			const bool bFriendly = bHitCharacter && !(GM && GM->IsFriendlyFireOn());
			if (!bFriendly)
			{
				const float Done = UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Info.Damage, Dir, Hit, GetController(), this, UDamageType::StaticClass());
				if (ADawnRunZombie* Z = Cast<ADawnRunZombie>(Hit.GetActor()))
				{
					FDealt& D = Dealt.FindOrAdd(Z);
					D.Damage += Done;
					D.Where = Hit.ImpactPoint;
					D.bHead |= Z->WasLastHitHeadshot();
					D.bKill |= Z->IsDead();
				}
			}
			ADawnRunZombie* Zombie = Cast<ADawnRunZombie>(Hit.GetActor());
			if (!Zombie) { break; }   // walls and players stop the bullet
			bAnyZombie = true;
			bAnyKill |= Zombie->IsDead();
			bAnyHead |= Zombie->WasLastHitHeadshot();
			Params.AddIgnoredActor(Zombie);
		}
	}
	if (bAnyZombie) { ClientConfirmHit(bAnyKill, bAnyHead); }
	for (const TPair<TWeakObjectPtr<ADawnRunZombie>, FDealt>& D : Dealt)
	{
		if (D.Value.Damage >= 0.5f) { ClientDamageNumber(D.Value.Where, FMath::RoundToInt(D.Value.Damage), D.Value.bHead, D.Value.bKill); }
	}
	MulticastFireFX(GunMesh->GetComponentLocation(), CenterEnd, bCenterHitChar);
}

void ADawnRunCharacter::MulticastFireFX_Implementation(FVector_NetQuantize Start, FVector_NetQuantize End, bool bHitCharacter)
{
	if (IsLocallyControlled()) { return; } // already drawn when fired
	DrawShot(Start, End, bHitCharacter);
}

void ADawnRunCharacter::DrawShot(const FVector& Start, const FVector& End, bool bHitCharacter)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer) { return; }
	DawnRunFX::Tracer(World, Start, End);
	const FWeaponInfo& Gun = GetWeaponInfo();
	DawnRunFX::Sound(World, Gun.FireSound, Start, IsLocallyControlled() ? 0.8f : 1.f, Gun.FirePitch);

	MuzzleLight->SetIntensity(14000.f);
	GetWorldTimerManager().SetTimer(MuzzleTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { MuzzleLight->SetIntensity(0.f); }), 0.04f, false);

	// Where it struck the world: sparks, chips, dust and a bullet hole.
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunImpact), false, this);
		const FVector Dir = (End - Start).GetSafeNormal();
		if (World->LineTraceSingleByChannel(Hit, End - Dir * 30.f, End + Dir * 30.f, ECC_Visibility, Q) && !Cast<APawn>(Hit.GetActor()))
		{
			DawnRunFeel::Impact(World, Hit, Dir);
		}
	}

	// Blood when the shot ended on a zombie or a player.
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(25.f));
	for (const FOverlapResult& O : Overlaps)
	{
		if (O.GetActor() && O.GetActor() != this && Cast<APawn>(O.GetActor()))
		{
			DawnRunFX::Blood(World, End, End - Start);
			break;
		}
	}
}

// ---------- Health, downed ----------

float ADawnRunCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || IsOut() || DamageAmount <= 0.f) { return 0.f; }
	// Checkpoint cameras take control away, so a hazard cannot down a player during the briefing.
	if (const ADawnRunGameState* GS = GetWorld()->GetGameState<ADawnRunGameState>(); GS
		&& !GS->IsRunOver() && !GS->CutsceneId.IsNone()) { return 0.f; }

	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Clamp(Health - Applied, 0.f, MaxHealth);
	OnRep_Health();
	if (DamageCauser && DamageCauser != this) { ClientHurtFrom(DamageCauser->GetActorLocation()); }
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
		// Not revived in time = dead until the squad brings you back (GAME_DESIGN section 5).
		BleedOutTime = ServerNow() + BleedOutSeconds;
		GetWorldTimerManager().SetTimer(BleedTimer, this, &ADawnRunCharacter::BleedOut, BleedOutSeconds, false);
		bInteracting = false;
		++DownCount;
	}
	else
	{
		GetWorldTimerManager().ClearTimer(BleedTimer);
	}
	OnRep_Downed();

	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>())
	{
		GM->OnPlayerDownedChanged(this);
		// Out of revives on this difficulty: this down is fatal.
		const int32 Allowed = GM->RevivesAllowed();
		if (bDowned && Allowed >= 0 && DownCount > Allowed) { BleedOut(); }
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
	GetCharacterMovement()->MaxWalkSpeed = bDead ? 0.f : (bDowned ? 120.f : DefaultWalkSpeed);
	BodyMesh->SetVisibility(false);   // the animated Puppet is the body now
	Puppet->SetVisibility(!bDead, true);
	Puppet->SetDowned(bDowned);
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
		if (Other == this || !Other->IsDowned() || Other->IsDead()) { continue; }
		const float DistSq = FVector::DistSquared(Other->GetActorLocation(), GetActorLocation());
		if (DistSq <= BestDistSq) { Best = Other; BestDistSq = DistSq; }
	}
	return Best;
}

void ADawnRunCharacter::InteractPressed() { ServerStartRevive(); }
void ADawnRunCharacter::InteractReleased() { ServerStopRevive(); }

void ADawnRunCharacter::ServerStartRevive_Implementation()
{
	if (IsOut() || ReviveTarget.IsValid()) { return; }
	ADawnRunCharacter* Target = FindReviveTarget();
	// Nobody to revive: F works switches instead.
	bInteracting = Target == nullptr;
	if (!Target) { return; }

	ReviveTarget = Target;
	ReviveProgress = 0.f;
	GetWorldTimerManager().SetTimer(ReviveTimer, this, &ADawnRunCharacter::TickRevive, 0.1f, true);
}

void ADawnRunCharacter::ServerStopRevive_Implementation()
{
	bInteracting = false;
	CancelRevive();
}

void ADawnRunCharacter::TickRevive()
{
	ADawnRunCharacter* Target = ReviveTarget.Get();
	const bool bStillValid = Target && Target->IsDowned() && !Target->IsDead() && !IsOut()
		&& FVector::DistSquared(Target->GetActorLocation(), GetActorLocation()) <= FMath::Square(ReviveRange * 1.25f);
	if (!bStillValid) { CancelRevive(); return; }

	// Inside SOL's heal aura a revive takes 2 s instead of 4 s.
	bool bAura = false;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsSolAuraActive() && FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= 600.f) { bAura = true; break; }
	}
	ReviveProgress = FMath::Min(1.f, ReviveProgress + 0.1f / ReviveSeconds * (bAura ? 2.f : 1.f));
	if (ReviveProgress >= 1.f)
	{
		Target->Health = ReviveHealth;
		Target->OnRep_Health();
		Target->SetDowned(false);
		AddUltCharge(0.15f);
		CancelRevive();
	}
}

void ADawnRunCharacter::CancelRevive()
{
	GetWorldTimerManager().ClearTimer(ReviveTimer);
	ReviveTarget.Reset();
	ReviveProgress = 0.f;
}
