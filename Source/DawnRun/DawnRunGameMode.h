#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DawnRunGameMode.generated.h"

// Server-only rules for a run. Day 2 adds players, downs, revives and the run timer.
UCLASS()
class DAWNRUN_API ADawnRunGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADawnRunGameMode();
};
