#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "DawnRunTypes.h"
#include "DawnRunGameState.generated.h"

// Everything every player needs to see about the run. Written by the GameMode, read by the HUD.
UCLASS()
class DAWNRUN_API ADawnRunGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	ERunPhase Phase = ERunPhase::FindKeycard;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float SecondsToSunrise = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float HoldProgress = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FVector_NetQuantize ObjectiveLocation = FVector::ZeroVector;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 Kills = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 ZombiesAlive = 0;

	// Short banner text (Screamer alerts, phase changes) and the server time it was set.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FString Alert;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float AlertTime = -100.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FString ResultText;

	// The cure cooler on the floor after its carrier went down: where, and the server time it is lost.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	bool bCureDropped = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float CureDropDeadline = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FVector_NetQuantize CureLocation = FVector::ZeroVector;

	FString GetObjectiveText() const;
	FString GetObjectiveLabel() const;
};
