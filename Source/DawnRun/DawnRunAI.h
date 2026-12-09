#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "DawnRunTypes.h"
#include "DawnRunAI.generated.h"

class ADawnRunGameMode;
class ADawnRunCharacter;
class FJsonObject;

// Host-only bridge to the AI server (AIServer/server.mjs, GAME_DESIGN section 10).
// AI1 briefing, AI2 horde planner (every 20 s), AI3 Ask Vale, AI4 news and awards, AI5 Squad Memory.
// Every call has a 3 s timeout and a rules fallback, so a run plays start to finish with the server off.
UCLASS()
class DAWNRUN_API UDawnRunAI : public UObject
{
	GENERATED_BODY()

public:
	void Init(ADawnRunGameMode* InGM);
	void OnPhase(ERunPhase Phase);
	void OnRunEnd(bool bWon, const FString& Why);
	void Ask(ADawnRunCharacter* Who, const FString& Question);

private:
	using FDone = TFunction<void(TSharedPtr<FJsonObject>)>;
	// OnDone gets null on any failure (server off, timeout, bad shape).
	void Post(const FString& Endpoint, const TSharedRef<FJsonObject>& Body, FDone OnDone);
	TSharedRef<FJsonObject> GameStateJson() const;
	void AddMemory(TSharedRef<FJsonObject>& Body) const;
	void PlanWave();
	void ApplyRecipe(const FString& Recipe);
	FString RuleRecipe() const;
	FVector PingLocation(const FString& Ping, const ADawnRunCharacter* Who) const;
	void SetWaiting(int32 Delta);
	void LoadMemory();
	void SaveMemory(const FString& Summary);

	TWeakObjectPtr<ADawnRunGameMode> GM;
	FString Url;
	FString Secret;
	TArray<FString> Memory;
	FString LastRecipe;
	FTimerHandle WaveTimer;
	int32 Waiting = 0;
	bool bBriefed = false;
};
