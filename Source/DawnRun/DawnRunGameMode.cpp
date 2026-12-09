#include "DawnRunGameMode.h"

#include "DawnRunCharacter.h"
#include "DawnRunHUD.h"
#include "EngineUtils.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogDawnRun, Log, All);

ADawnRunGameMode::ADawnRunGameMode()
{
	DefaultPawnClass = ADawnRunCharacter::StaticClass();
	HUDClass = ADawnRunHUD::StaticClass();
	// shortcut: no TransitionMap yet, so hard travel on restart; turn seamless on when the lobby map exists
	bUseSeamlessTravel = false;
}

void ADawnRunGameMode::OnPlayerDownedChanged(ADawnRunCharacter* Character)
{
	int32 Players = 0;
	int32 Downed = 0;
	for (TActorIterator<ADawnRunCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->GetController()) { continue; }
		++Players;
		if (It->IsDowned()) { ++Downed; }
	}

	UE_LOG(LogDawnRun, Log, TEXT("%s %s: %d of %d players down"), *GetNameSafe(Character),
		Character && Character->IsDowned() ? TEXT("went down") : TEXT("was revived"), Downed, Players);

	if (Players > 0 && Downed == Players && !GetWorldTimerManager().IsTimerActive(RestartTimer))
	{
		UE_LOG(LogDawnRun, Warning, TEXT("Whole squad is down: run lost. Restarting in %.0f s"), RestartDelaySeconds);
		GetWorldTimerManager().SetTimer(RestartTimer, this, &ADawnRunGameMode::RestartRun, RestartDelaySeconds, false);
	}
}

void ADawnRunGameMode::RestartRun()
{
	GetWorld()->ServerTravel(TEXT("?Restart"), false);
}
