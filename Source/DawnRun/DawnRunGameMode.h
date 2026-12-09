#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DawnRunGameMode.generated.h"

class ADawnRunCharacter;

// Server-only rules for a run: who spawns, and when the run is lost.
UCLASS()
class DAWNRUN_API ADawnRunGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADawnRunGameMode();

	// Called by a character on the server whenever it goes down or is revived.
	void OnPlayerDownedChanged(ADawnRunCharacter* Character);

	UPROPERTY(EditDefaultsOnly, Category = "DawnRun")
	float RestartDelaySeconds = 5.f;

private:
	void RestartRun();

	FTimerHandle RestartTimer;
};
