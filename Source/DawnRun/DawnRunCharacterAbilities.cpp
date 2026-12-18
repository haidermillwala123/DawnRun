// ADawnRunCharacter, part 2: hero abilities, shove and finisher, the cure, bleed-out and respawn.
#include "DawnRunCharacter.h"

#include "DawnRunAbilityActors.h"
#include "DawnRunFX.h"
#include "Kismet/GameplayStatics.h"
#include "DawnRunGameMode.h"
#include "DawnRunGameState.h"
#include "DawnRunPickup.h"
#include "Components/SpotLightComponent.h"
#include "DawnRunUI.h"
#include "DawnRunZombie.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "DawnRunAtmosphere.h"
#include "DawnRunVisuals.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ConfigCacheIni.h"
#include "TimerManager.h"

float ADawnRunCharacter::ServerNow() const
{
	const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return GS ? GS->GetServerWorldTimeSeconds() : (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
}

bool ADawnRunCharacter::IsSolAuraActive() const
{
	return !IsOut() && SolAuraUntil > ServerNow();
}

// ---------- Hero ----------

void ADawnRunCharacter::SetHero(EHero NewHero)
{
	Hero = NewHero;
	// Start with the hero's weapon and a machine pistol. Found guns can replace either slot.
	Weapon = GetHeroWeapon(Hero);
	OtherWeapon = EWeapon::MachinePistol;
	StashMag = ::GetWeaponInfo(OtherWeapon).MagSize;
	StashReserve = ::GetWeaponInfo(OtherWeapon).StartReserve;
	ActiveSlot = 0;
	bKnifeOut = false;
	ApplyWeaponStats();
	AmmoInMag = MagSize;
	AmmoReserve = GetWeaponInfo().StartReserve;
	OnRep_Hero();
}

void ADawnRunCharacter::OnRep_Hero()
{
	ApplyWeaponStats();
	ApplyHeroLook();
}

void ADawnRunCharacter::ApplyHeroLook()
{
	const FLinearColor C = GetHeroInfo().Color;
	if (UMaterialInstanceDynamic* M = BodyMesh->CreateDynamicMaterialInstance(0)) { M->SetVectorParameterValue(TEXT("Color"), C * 0.6f); }
	// Soldier body in the hero's colour: skin, uniform, dark gear.
	Puppet->Build(UDawnRunPuppet::EStyle::Hero, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(),
		FLinearColor(0.5f, 0.37f, 0.28f), C * 0.45f + FLinearColor(0.03f, 0.03f, 0.03f), FLinearColor(0.04f, 0.04f, 0.04f));
	BodyMesh->SetVisibility(false);
	DrawGunLook();
}

// ---------- Weapons ----------

void ADawnRunCharacter::ApplyWeaponStats()
{
	const FWeaponInfo& Info = GetWeaponInfo();
	FireInterval = Info.FireInterval;
	WeaponRange = Info.Range;
	MagSize = Info.MagSize;
	MaxReserve = Info.StartReserve * 2;
	ReloadSeconds = Info.ReloadSeconds;
}

void ADawnRunCharacter::DrawGunLook()
{
	// Each gun has its own tint and proportions: shotguns read chunky, sniper and marksman read long.
	const FWeaponInfo& Info = GetWeaponInfo();
	if (UMaterialInstanceDynamic* M = GunMesh->CreateDynamicMaterialInstance(0)) { M->SetVectorParameterValue(TEXT("Color"), Info.Color * 0.35f); }
	GunMesh->SetRelativeScale3D(Info.GunScale);
	GunRig->SetWeapon(Weapon, GetHeroInfo().Color);
	GunRig->SetKnife(bKnifeOut);
	Puppet->SetHeldGun(Weapon, GetHeroInfo().Color * 0.5f);
}

void ADawnRunCharacter::OnRep_Weapon()
{
	ApplyWeaponStats();
	DrawGunLook();
}

void ADawnRunCharacter::SelectSlot1() { PickSlot(0); }
void ADawnRunCharacter::SelectSlot2() { PickSlot(1); }

void ADawnRunCharacter::PickSlot(uint8 Slot)
{
	if (IsOut() || (Slot == ActiveSlot && !bKnifeOut)) { return; }
	if (Slot != ActiveSlot && OtherWeapon == EWeapon::None) { return; }   // nothing in that slot yet
	FireReleased();
	DawnRunFX::Sound2D(GetWorld(), ::GetWeaponInfo(Slot == ActiveSlot ? Weapon : OtherWeapon).ReloadSound, 0.35f, 1.4f);
	if (bKnifeOut) { ServerSetKnife(false); }
	if (Slot != ActiveSlot) { ServerSelectSlot(Slot); }
}

void ADawnRunCharacter::SelectKnife()
{
	if (IsOut() || bKnifeOut) { return; }
	FireReleased();
	DawnRunFX::Sound2D(GetWorld(), TEXT("S_Shove"), 0.3f, 1.8f);
	ServerSetKnife(true);
}

// Mouse wheel: gun 1 -> gun 2 -> knife -> gun 1 (an empty gun 2 slot is skipped).
void ADawnRunCharacter::CycleWeapon()
{
	if (IsOut()) { return; }
	if (bKnifeOut) { PickSlot(OtherWeapon != EWeapon::None ? 0 : ActiveSlot); return; }
	if (ActiveSlot == 0 && OtherWeapon != EWeapon::None) { PickSlot(1); return; }
	SelectKnife();
}

void ADawnRunCharacter::SwitchFromEmptyGun()
{
	if (OtherWeapon != EWeapon::None && StashMag + StashReserve > 0) { PickSlot(ActiveSlot == 0 ? 1 : 0); }
	else { SelectKnife(); }
}

void ADawnRunCharacter::ServerSetKnife_Implementation(bool bOut)
{
	if (IsOut() || bOut == bKnifeOut) { return; }
	GetWorldTimerManager().ClearTimer(ReloadTimer);
	bReloading = false;
	bKnifeOut = bOut;
	OnRep_Weapon();
}

void ADawnRunCharacter::KnifeSwing()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsOut() || IsPinned() || Now < KnifeReadyLocal) { return; }
	KnifeReadyLocal = Now + KnifeCooldown;
	GunRig->Slash();
	DawnRunFX::Sound2D(GetWorld(), TEXT("S_Shove"), 0.55f, 1.6f);
	const FVector Start = Camera->GetComponentLocation();
	const FVector Dir = GetControlRotation().Vector();
	// Local preview so the cut lands with blood at once; the server decides the damage.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunKnifePreview), false, this);
	if (GetWorld()->SweepSingleByChannel(Hit, Start, Start + Dir * KnifeRange, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(22.f), Q)
		&& Cast<ADawnRunZombie>(Hit.GetActor()))
	{
		DawnRunFX::Blood(GetWorld(), Hit.ImpactPoint, Dir);
		AddShake(0.12f);
	}
	ServerKnife(Start, Dir);
}

void ADawnRunCharacter::ServerKnife_Implementation(FVector_NetQuantize Start, FVector_NetQuantizeNormal Direction)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsOut() || IsPinned() || !bKnifeOut || Now < KnifeReadyServer) { return; }
	if (FVector::DistSquared(Start, Camera->GetComponentLocation()) > FMath::Square(350.f)) { return; }
	KnifeReadyServer = Now + KnifeCooldown * 0.85f;   // a little slack for bunched packets

	// The first zombie along the cut (a fat sweep, so a slash forgives a little aim) ...
	const FVector Dir(Direction);
	FHitResult Hit;
	bool bFound = false;
	TArray<FHitResult> Hits;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DawnRunKnife), false, this);
	GetWorld()->SweepMultiByChannel(Hits, Start, Start + Dir * KnifeRange, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(22.f), Q);
	for (const FHitResult& H : Hits)
	{
		const ADawnRunZombie* Z = Cast<ADawnRunZombie>(H.GetActor());
		if (Z && !Z->IsDead()) { Hit = H; bFound = true; break; }
		if (H.bBlockingHit && !Z) { break; }   // a wall in the way
	}
	// ... or, failing that, the nearest one right in front (the sweep can slip past thin limbs).
	if (!bFound)
	{
		float Best = KnifeRange + 40.f;
		for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
		{
			if (It->IsDead()) { continue; }
			const FVector To = It->GetActorLocation() - GetActorLocation();
			const float D = To.Size2D();
			if (D < Best && FVector::DotProduct(To.GetSafeNormal2D(), Dir.GetSafeNormal2D()) > 0.7f)
			{
				Best = D;
				Hit = FHitResult(*It, nullptr, Start + Dir * D, -Dir);
				bFound = true;
			}
		}
	}
	if (!bFound) { return; }

	ADawnRunZombie* Z = Cast<ADawnRunZombie>(Hit.GetActor());
	const float Done = UGameplayStatics::ApplyPointDamage(Z, KnifeDamage, Dir, Hit, GetController(), this, UDamageType::StaticClass());
	ClientConfirmHit(Z->IsDead(), Z->WasLastHitHeadshot());
	if (Done >= 0.5f) { ClientDamageNumber(Hit.ImpactPoint, FMath::RoundToInt(Done), Z->WasLastHitHeadshot(), Z->IsDead()); }
	if (!Z->IsDead()) { Z->Stun(0.25f); }   // a short flinch, not a free escape
}

void ADawnRunCharacter::ServerSelectSlot_Implementation(uint8 Slot)
{
	if (Slot > 1 || Slot == ActiveSlot || OtherWeapon == EWeapon::None || IsOut()) { return; }
	GetWorldTimerManager().ClearTimer(ReloadTimer);
	bReloading = false;
	Swap(Weapon, OtherWeapon);
	Swap(AmmoInMag, StashMag);
	Swap(AmmoReserve, StashReserve);
	ActiveSlot = Slot;
	ShotCredit = 1.f;
	OnRep_Weapon();
}

ADawnRunWeaponPickup* ADawnRunCharacter::FindWeaponPickup() const
{
	ADawnRunWeaponPickup* Best = nullptr;
	float BestDistSq = FMath::Square(WeaponPickupRange);
	for (TActorIterator<ADawnRunWeaponPickup> It(GetWorld()); It; ++It)
	{
		if (It->IsActorBeingDestroyed()) { continue; }
		const float DistSq = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (DistSq <= BestDistSq) { Best = *It; BestDistSq = DistSq; }
	}
	return Best;
}

void ADawnRunCharacter::PickupPressed()
{
	if (IsOut() || !FindWeaponPickup()) { return; }
	FireReleased();
	DawnRunFX::Sound2D(GetWorld(), TEXT("S_Reload_Rifle"), 0.6f, 1.2f);
	ServerPickupWeapon();
}

void ADawnRunCharacter::ServerPickupWeapon_Implementation()
{
	if (IsOut()) { return; }
	ADawnRunWeaponPickup* Pickup = FindWeaponPickup();
	if (!Pickup) { return; }
	const EWeapon Found = Pickup->GetWeapon();
	const int32 Mag = Pickup->GetMag();
	const int32 Reserve = Pickup->GetReserve();
	Pickup->Destroy();
	GiveWeapon(Found, Mag, Reserve);
	UE_LOG(LogTemp, Log, TEXT("DawnRun %s picked up %s"), GetHeroInfo().Name, ::GetWeaponInfo(Found).Name);
}

void ADawnRunCharacter::GiveWeapon(EWeapon NewWeapon, int32 Mag, int32 Reserve)
{
	if (!HasAuthority() || NewWeapon == EWeapon::None) { return; }
	const FWeaponInfo& Info = ::GetWeaponInfo(NewWeapon);
	if (Mag < 0) { Mag = Info.MagSize; }
	if (Reserve < 0) { Reserve = Info.StartReserve; }

	// Already carrying this gun: just take the ammo.
	if (NewWeapon == Weapon) { AmmoReserve = FMath::Min(MaxReserve, AmmoReserve + Mag + Reserve); return; }
	if (NewWeapon == OtherWeapon) { StashReserve = FMath::Min(Info.StartReserve * 2, StashReserve + Mag + Reserve); return; }

	GetWorldTimerManager().ClearTimer(ReloadTimer);
	bReloading = false;
	bKnifeOut = false;   // a new gun goes straight into your hands
	if (OtherWeapon == EWeapon::None)
	{
		// Free slot: the current gun goes on your back, the new one into your hands.
		OtherWeapon = Weapon;
		StashMag = AmmoInMag;
		StashReserve = AmmoReserve;
		ActiveSlot = ActiveSlot == 0 ? 1 : 0;
	}
	else
	{
		// Both slots full: drop the gun in your hands (with its ammo) where you stand.
		const FVector Drop = GetActorLocation() + GetActorForwardVector() * 70.f - FVector(0.f, 0.f, 50.f);
		ADawnRunWeaponPickup::SpawnWeapon(GetWorld(), Weapon, Drop, AmmoInMag, AmmoReserve);
	}
	Weapon = NewWeapon;
	ApplyWeaponStats();
	AmmoInMag = FMath::Min(Mag, MagSize);
	AmmoReserve = FMath::Min(Reserve, MaxReserve);
	ShotCredit = 1.f;
	OnRep_Weapon();
}

void ADawnRunCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Other players' cameras have no controller here: aim their beam with the replicated view pitch.
	if (!IsLocallyControlled()) { Flashlight->SetWorldRotation(GetBaseAimRotation()); }
	Flashlight->SetVisibility(!IsOut());
	TickFeel(DeltaSeconds);
	if (HasAuthority() && !IsOut() && ShoveCharges < 3.f)
	{
		ShoveCharges = FMath::Min(3.f, ShoveCharges + DeltaSeconds / 2.5f);   // one shove back every 2.5 s
	}

	// Keep checkpoint briefs available every run. A returning teammate must not skip a new player’s briefing.
	const ADawnRunGameState* GS = GetWorld()->GetGameState<ADawnRunGameState>();
	if (IsLocallyControlled() && GS && GS->CutsceneId != LastCutsceneSeen)
	{
		LastCutsceneSeen = GS->CutsceneId;
		if (!LastCutsceneSeen.IsNone() && !LastCutsceneSeen.ToString().StartsWith(TEXT("CSS")))
		{
			bool bSeen = false;
			GConfig->GetBool(TEXT("DawnRun.SeenCutscenes"), *LastCutsceneSeen.ToString(), bSeen, GGameUserSettingsIni);
			if (bSeen) { ServerVoteSkip(); }
			GConfig->SetBool(TEXT("DawnRun.SeenCutscenes"), *LastCutsceneSeen.ToString(), true, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
}

// ---------- Input ----------

void ADawnRunCharacter::AbilityPressed() { if (!IsOut() && !IsPinned()) { ServerAbility(); } }
void ADawnRunCharacter::ShovePressed()
{
	if (!IsOut() && !IsPinned() && ShoveCharges >= 1.f)
	{
		DawnRunFX::Sound2D(GetWorld(), TEXT("S_Shove"), 0.8f);
		ServerShove();
	}
}

// ---------- Ultimates ----------

void ADawnRunCharacter::UltPressed()
{
	if (!IsOut() && !IsPinned() && UltCharge >= 1.f)
	{
		DawnRunFX::Sound2D(GetWorld(), TEXT("S_Ult"), 0.8f);
		ServerUlt();
	}
}

void ADawnRunCharacter::MulticastBoom_Implementation(FVector_NetQuantize Where)
{
	DawnRunFX::Sound(GetWorld(), TEXT("S_Explosion"), Where, 1.f, 0.85f, 2);
}

void ADawnRunCharacter::ServerUlt_Implementation()
{
	if (IsOut() || IsPinned() || UltCharge < 1.f) { return; }
	UltCharge = 0.f;
	UE_LOG(LogTemp, Log, TEXT("DawnRun %s fired %s"), GetHeroInfo().Name, GetUltName(Hero));

	switch (Hero)
	{
	case EHero::Cinder:
	{
		// Airstrike: a warning ring where Cinder aims, then a big blast 1 s later.
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunUlt), false, this);
		const FVector Start = Camera->GetComponentLocation();
		const FVector End = Start + GetControlRotation().Vector() * 6000.f;
		const FVector Where = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) ? Hit.ImpactPoint : End;
		MulticastRing(Where, 700.f, FColor(255, 90, 30));
		FTimerHandle T;
		GetWorldTimerManager().SetTimer(T, FTimerDelegate::CreateWeakLambda(this, [this, Where]() { Airstrike(Where); }), 1.f, false);
		break;
	}
	case EHero::Sol:
	{
		// Last Light: every downed teammate gets up at half health; everyone standing is healed to full.
		for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead()) { continue; }
			if (It->IsDowned())
			{
				It->Health = It->MaxHealth * 0.5f;
				It->OnRep_Health();
				It->SetDowned(false);
			}
			else { It->Heal(It->MaxHealth); }
			MulticastRing(It->GetActorLocation(), 150.f, FColor(60, 220, 130));
		}
		break;
	}
	case EHero::Anvil:
	{
		// Iron Line: everything within 10 m is stunned for 4 s and thrown back (the boss only staggers).
		for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
		{
			const FVector To = It->GetActorLocation() - GetActorLocation();
			if (It->IsDead() || To.Size() > 1000.f) { continue; }
			const bool bBoss = It->GetZombieType() == EZombieType::Boss;
			It->Stun(bBoss ? 1.f : 4.f);
			if (!bBoss) { It->LaunchCharacter(To.GetSafeNormal2D() * 900.f + FVector(0, 0, 250.f), true, true); }
		}
		MulticastRing(GetActorLocation(), 1000.f, FColor(230, 235, 245));
		break;
	}
	case EHero::Kite:
	{
		// Deadeye: every zombie within 60 m is marked for 10 s, and Kite's magazine is refilled.
		for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
		{
			if (FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= 6000.f) { It->Mark(10.f); }
		}
		AmmoInMag = MagSize;
		MulticastRing(GetActorLocation(), 6000.f, FColor(90, 170, 255));
		break;
	}
	}
}

void ADawnRunCharacter::DevFireUlt() { UltCharge = 1.f; ServerUlt_Implementation(); }

void ADawnRunCharacter::Airstrike(FVector Where)
{
	// Players are never hurt by it, friendly fire or not.
	TArray<AActor*> Ignore;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It) { Ignore.Add(*It); }
	UGameplayStatics::ApplyRadialDamage(this, 400.f, Where, 700.f, UDamageType::StaticClass(), Ignore, this, GetController(), true);
	MulticastBoom(Where);
	MulticastRing(Where, 700.f, FColor(255, 200, 60));
}

// ---------- Pings and pins (GAME_DESIGN Part B stretch goals 1 and 2) ----------

void ADawnRunCharacter::PingPressed()
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DawnRunPing), false, this);
	const FVector Start = Camera->GetComponentLocation();
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + GetControlRotation().Vector() * 8000.f, ECC_Visibility, Params))
	{
		ServerPing(Hit.ImpactPoint, Cast<ADawnRunZombie>(Hit.GetActor()) != nullptr);
	}
}

void ADawnRunCharacter::ServerPing_Implementation(FVector_NetQuantize Where, bool bZombie)
{
	const float Now = ServerNow();
	if (Now - PingAt < 1.f) { return; } // spam guard
	PingSpot = Where;
	PingAt = Now;
	bPingZombie = bZombie;
}

void ADawnRunCharacter::SetPinnedBy(ADawnRunZombie* Zombie)
{
	if (!HasAuthority() || PinnedBy == Zombie) { return; }
	PinnedBy = Zombie;
	if (Zombie)
	{
		FireReleased();
		GetCharacterMovement()->DisableMovement();
	}
	else if (!bDead)
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}
void ADawnRunCharacter::CurePulsePressed() { if (bHasCure && !IsOut()) { ServerCurePulse(); } }
void ADawnRunCharacter::PassCurePressed() { if (bHasCure && !IsOut()) { ServerPassCure(); } }

void ADawnRunCharacter::MulticastRing_Implementation(FVector_NetQuantize Where, float Radius, FColor Color)
{
	// Two expanding shockwave rings on the floor (real meshes, so they show in Shipping builds too).
	DawnRunFeel::Ring(GetWorld(), FVector(Where), Radius, Color, 0.6f, false);
	DawnRunFeel::Ring(GetWorld(), FVector(Where), Radius * 0.6f, Color, 0.4f, false);
}

// ---------- Abilities (GAME_DESIGN section 6) ----------

void ADawnRunCharacter::ServerAbility_Implementation()
{
	if (IsOut() || IsPinned()) { return; }
	const float Now = ServerNow();

	// CINDER's second press blows the live bomb, at any time.
	if (Hero == EHero::Cinder && ActiveBomb.IsValid())
	{
		ActiveBomb->Detonate();
		ActiveBomb.Reset();
		return;
	}
	if (Now < AbilityReadyTime) { return; }
	AbilityReadyTime = Now + GetHeroInfo().AbilityCooldown;

	switch (Hero)
	{
	case EHero::Sol:
	{
		// Heal aura: +30% health to everyone standing within 6 m, and faster revives for 6 s.
		SolAuraUntil = Now + 6.f;
		for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsOut() && FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= 600.f)
			{
				It->Heal(It->GetMaxHealth() * 0.3f);
			}
		}
		MulticastRing(GetActorLocation(), 600.f, FColor(60, 220, 130));
		break;
	}
	case EHero::Anvil:
	{
		// Shield wall 2.5 m ahead, facing where Anvil looks, for 6 s.
		const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
		const FVector Where = GetActorLocation() + Yaw.Vector() * 250.f + FVector(0, 0, 18.f);
		FActorSpawnParameters P;
		P.Owner = this;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<ADawnRunShield>(Where, Yaw, P);
		break;
	}
	case EHero::Cinder:
	{
		FActorSpawnParameters P;
		P.Owner = this;
		P.Instigator = this;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FRotator Aim = GetControlRotation();
		ActiveBomb = GetWorld()->SpawnActor<ADawnRunBomb>(Camera->GetComponentLocation() + Aim.Vector() * 60.f, Aim, P);
		break;
	}
	case EHero::Kite:
	{
		// Scan pulse: zombies within 30 m are marked for 6 s (+50% damage, visible through walls).
		for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
		{
			if (FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= 3000.f) { It->Mark(6.f); }
		}
		MulticastRing(GetActorLocation(), 3000.f, FColor(90, 170, 255));
		break;
	}
	}
}

// ---------- Shove and finisher (GAME_DESIGN section 4a) ----------

void ADawnRunCharacter::ServerShove_Implementation()
{
	if (IsOut() || IsPinned() || ShoveCharges < 1.f) { return; }
	ShoveCharges -= 1.f;

	const FVector Forward = FRotator(0.f, GetControlRotation().Yaw, 0.f).Vector();
	bool bFinisher = false;
	for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
	{
		ADawnRunZombie* Z = *It;
		if (Z->IsDead()) { continue; }
		const FVector To = Z->GetActorLocation() - GetActorLocation();
		if (To.Size2D() > ShoveRange || FVector::DotProduct(To.GetSafeNormal2D(), Forward) < 0.35f) { continue; }

		if (Z->GetHealthPct() < 0.2f)
		{
			// Finisher: instant kill, 1 bullet back, 1 s off cooldowns.
			Z->Finish(GetController(), Forward);
			AmmoInMag = FMath::Min(MagSize, AmmoInMag + 1);
			ReduceCooldowns(1.f);
			bFinisher = true;
		}
		else
		{
			Z->Stun(0.9f);
			Z->LaunchCharacter(To.GetSafeNormal2D() * 700.f + FVector(0, 0, 180.f), true, true);
		}
	}
	if (bFinisher) { ClientConfirmHit(true, false); }
	MulticastRing(GetActorLocation() + Forward * ShoveRange * 0.5f, ShoveRange * 0.5f, FColor(240, 240, 240));
}

// ---------- The cure (GAME_DESIGN section 4) ----------

void ADawnRunCharacter::ServerCurePulse_Implementation()
{
	const float Now = ServerNow();
	if (!bHasCure || IsOut() || Now < CurePulseReadyTime) { return; }
	CurePulseReadyTime = Now + CurePulseCooldown;
	for (TActorIterator<ADawnRunZombie> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= CurePulseRadius) { It->Stun(3.f); }
	}
	MulticastRing(GetActorLocation(), CurePulseRadius, FColor(130, 240, 255));
}

void ADawnRunCharacter::ServerPassCure_Implementation()
{
	if (!bHasCure || IsOut()) { return; }
	ADawnRunCharacter* Best = nullptr;
	float BestDist = 350.f;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsOut() || !It->GetController()) { continue; }
		const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (D < BestDist) { BestDist = D; Best = *It; }
	}
	if (!Best) { return; }
	SetHasCure(false);
	Best->SetHasCure(true);
	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnCurePassed(Best); }
}

// ---------- Bleed-out and respawn (GAME_DESIGN section 5) ----------

void ADawnRunCharacter::BleedOut()
{
	if (!HasAuthority() || !bDowned || bDead) { return; }
	CancelRevive();
	bDead = true;
	RespawnTime = ServerNow() + 45.f;
	OnRep_Downed();
	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnPlayerDied(this); }
}

void ADawnRunCharacter::Respawn(const FVector& Where)
{
	if (!HasAuthority()) { return; }
	TeleportTo(Where, GetActorRotation());
	bDead = false;
	DownCount = 0;
	Health = MaxHealth * 0.5f;
	OnRep_Health();
	SetDowned(false);
	OnRep_Downed();
	AmmoInMag = MagSize;
	AmmoReserve = FMath::Max(AmmoReserve, MagSize * 2);
}

void ADawnRunCharacter::DevExercise()
{
	ServerAbility_Implementation();
	ServerShove_Implementation();
	if (bHasCure) { ServerCurePulse_Implementation(); ServerPassCure_Implementation(); }
}

// ---------- Cutscenes and Ask Vale ----------

void ADawnRunCharacter::SkipPressed() { ServerVoteSkip(); }
void ADawnRunCharacter::AskValePressed()
{
	// Opens the Ask Vale panel: four quick questions or 120 characters of free text.
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		DawnRunUI::OpenAskVale(PC, [WeakThis = TWeakObjectPtr<ADawnRunCharacter>(this)](const FString& Q)
		{
			if (WeakThis.IsValid()) { WeakThis->ServerAskVale(Q.Left(120)); }
		});
	}
}

void ADawnRunCharacter::ServerVoteSkip_Implementation()
{
	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnSkipVote(this); }
}

void ADawnRunCharacter::ServerAskVale_Implementation(const FString& Question)
{
	if (ADawnRunGameMode* GM = GetWorld()->GetAuthGameMode<ADawnRunGameMode>()) { GM->OnAskVale(this, Question.Left(120)); }
}

// ---------- Sprint, footsteps and camera feel ----------

void ADawnRunCharacter::SprintPressed()
{
	bWantsSprint = true;
	if (!HasAuthority()) { ServerSetSprint(true); }
}

void ADawnRunCharacter::SprintReleased()
{
	bWantsSprint = false;
	if (!HasAuthority()) { ServerSetSprint(false); }
}

void ADawnRunCharacter::ServerSetSprint_Implementation(bool bWants) { bWantsSprint = bWants; }

void ADawnRunCharacter::UpdateSprint()
{
	// Server and owner both decide, from the same inputs, so the owner's movement prediction agrees.
	if (!HasAuthority() && !IsLocallyControlled()) { return; }
	if (IsOut()) { bSprinting = false; return; }   // OnRep_Downed owns the speed while downed or dead
	const FVector V = GetVelocity().GetSafeNormal2D();
	const bool bForward = (V | GetActorForwardVector()) > 0.55f && GetVelocity().Size2D() > 150.f;
	// Holding Shift starts it from a standstill too: speed builds up, then the forward check applies.
	const bool bStarting = bWantsSprint && GetVelocity().Size2D() <= 150.f;
	bSprinting = bWantsSprint && !IsPinned() && !bReloading && (bForward || bStarting);
	GetCharacterMovement()->MaxWalkSpeed = DefaultWalkSpeed * (bSprinting ? 1.45f : 1.f);
}

void ADawnRunCharacter::TickFeel(float DeltaSeconds)
{
	UpdateSprint();
	if (GetNetMode() == NM_DedicatedServer) { return; }

	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bFalling = Move->IsFalling();
	if (bFalling) { FallSpeed = FMath::Max(FallSpeed, -GetVelocity().Z); }

	// Footsteps: one per stride walked on the ground. Longer strides when sprinting.
	const FVector Pos = GetActorLocation();
	const FVector Moved = Pos - LastFeelPos;
	LastFeelPos = Pos;
	const float Speed = GetVelocity().Size2D();
	const float Stride = bSprinting ? 185.f : 150.f;
	if (!bFalling && !IsOut() && Moved.SizeSquared() < FMath::Square(400.f))
	{
		StepDistance += Moved.Size2D();
		if (StepDistance >= Stride && Speed > 60.f)
		{
			StepDistance = 0.f;
			bLeftFoot = !bLeftFoot;
			const FVector Feet = Pos - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const DawnRunFeel::ESurface Surface = DawnRunFeel::SurfaceUnder(GetWorld(), Pos, this);
			const bool bMine = IsLocallyControlled();
			const float Volume = (bSprinting ? 0.8f : 0.5f) * (bMine ? 0.8f : 1.f);
			DawnRunFeel::Footstep(GetWorld(), Feet, Surface, Volume, (bLeftFoot ? 0.97f : 1.03f) * (bSprinting ? 0.95f : 1.f));
			if (bSprinting)
			{
				// Sprinting kicks dust up behind you.
				const FVector Side = GetActorRightVector() * (bLeftFoot ? -14.f : 14.f);
				DawnRunFeel::DustPuff(GetWorld(), Feet + Side + FVector(0, 0, 8.f), FMath::FRandRange(28.f, 45.f), -GetVelocity() * 0.15f + FVector(0, 0, 25.f));
			}
		}
	}
	else if (bFalling)
	{
		StepDistance = Stride * 0.6f;   // the first step after landing comes quickly
	}

	if (!IsLocallyControlled()) { return; }

	// First-person gun: movement state, and the reload animation on the replicated reload flag.
	GunRig->SetState(Speed, bSprinting, !bFalling);
	if (bReloading && !bWasReloading) { GunRig->StartReload(ReloadSeconds); }
	if (!bReloading && bWasReloading) { GunRig->CancelReload(); }
	bWasReloading = bReloading;

	// Head bob: the view dips on each footfall and sways side to side, more when sprinting.
	const float WantBob = (bFalling || IsOut() || Speed < 60.f) ? 0.f : (bSprinting ? 2.6f : 1.2f);
	BobAmount = FMath::FInterpTo(BobAmount, WantBob, DeltaSeconds, 6.f);
	const float Frac = FMath::Clamp(StepDistance / Stride, 0.f, 1.f);
	const float Lift = FMath::Sin(Frac * PI);
	const float BobZ = -BobAmount * (1.f - Lift);
	const float BobY = BobAmount * 0.5f * Lift * (bLeftFoot ? 1.f : -1.f);

	// Shake: random jitter that dies away over about half a second.
	ShakeAmount = FMath::Max(0.f, ShakeAmount - DeltaSeconds * 2.2f);
	const float S = ShakeAmount * ShakeAmount * 7.f;
	const FVector Shake(0.f, FMath::FRandRange(-S, S), FMath::FRandRange(-S, S));

	const float BaseZ = bDowned ? -40.f : 64.f;
	Camera->SetRelativeLocation(FVector(0.f, BobY, BaseZ + BobZ) + Shake);
	if (ShakeAmount > 0.05f)
	{
		AddControllerPitchInput(FMath::FRandRange(-0.15f, 0.15f) * ShakeAmount);
		AddControllerYawInput(FMath::FRandRange(-0.15f, 0.15f) * ShakeAmount);
	}

	// A slightly wider view while sprinting sells the speed.
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, bSprinting ? 98.f : 90.f, DeltaSeconds, 8.f));
}

void ADawnRunCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float Impact = FMath::Max(FallSpeed, -GetVelocity().Z);
	FallSpeed = 0.f;
	if (GetNetMode() == NM_DedicatedServer || Impact < 350.f) { return; }

	// A thud for the landing, louder for a longer fall, with a puff of dust and a dip of the camera.
	const float K = FMath::GetMappedRangeValueClamped(FVector2D(350.f, 1200.f), FVector2D(0.3f, 1.f), Impact);
	const FVector Feet = Hit.ImpactPoint;
	const DawnRunFeel::ESurface Surface = DawnRunFeel::SurfaceUnder(GetWorld(), GetActorLocation(), this);
	DawnRunFeel::Footstep(GetWorld(), Feet, Surface, 0.6f + 0.5f * K, 0.8f);
	DawnRunFeel::Footstep(GetWorld(), Feet, Surface, 0.4f + 0.4f * K, 0.7f);
	DawnRunFeel::DustPuff(GetWorld(), Feet + FVector(0, 0, 10.f), 60.f + 80.f * K);
	if (IsLocallyControlled()) { AddShake(0.25f * K); }
}
