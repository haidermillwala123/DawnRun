#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "DawnRunTypes.h"
#include "DawnRunGameState.generated.h"

// Everything every player needs to see about the run. Written by the GameMode, read by the HUD and menus.
UCLASS()
class DAWNRUN_API ADawnRunGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	ERunPhase Phase = ERunPhase::CrashSite;

	// Which of the two versions of the current mission was rolled (0 = A, 1 = B).
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	uint8 MissionVersion = 0;

	// One roof route is blocked per run. Replicated for the mission map and checkpoint brief.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	bool bRoofRouteUsesLift = false;

	// M3 version B: the power is on.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	bool bPowerOn = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	EDifficulty Difficulty = EDifficulty::Normal;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float SecondsToSunrise = 0.f;

	// Generic 0..1 progress for hold-outs and timed beats (M1 hold, M3 seal, safe-room rest).
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float HoldProgress = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FVector_NetQuantize ObjectiveLocation = FVector::ZeroVector;

	// Radius (cm) of the zone players must stand in for the current objective; 0 = a point to reach.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float ObjectiveRadius = 0.f;

	// Standing players inside the objective zone, and standing players in all (for "IN ZONE 2/3").
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 InZoneCount = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 StandingPlayers = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 Kills = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 ZombiesAlive = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 Score = 0;

	// Short banner text (Vale lines, Screamer alerts, phase changes) and the server time it was set.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FString Alert;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float AlertTime = -100.f;

	// Radio subtitle from Dr. Vale (briefing, Ask Vale, horde warnings).
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FString ValeLine;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float ValeLineTime = -100.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FString ResultText;

	// End-of-run news report and awards (AI4, with a rules fallback).
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FString NewsReport;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	TArray<FString> Awards;

	// The cure cooler on the floor after its carrier went down: where, and the server time it is lost.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	bool bCureDropped = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float CureDropDeadline = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FVector_NetQuantize CureLocation = FVector::ZeroVector;

	// Subject Seven's health for the boss bar (0..1), and its phase (1..3).
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float BossHealthPct = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	uint8 BossPhase = 0;

	// Cutscene being shown (empty = none) and the server time it ends.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FName CutsceneId;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float CutsceneEnd = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	int32 SkipVotes = 0;

	// AI call in flight: the HUD shows "Vale is on the radio..." static.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	bool bValeWaiting = false;

	// Map ping from Ask Vale (a search area or supply point) and the server time it was set.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	FVector_NetQuantize PingLocation = FVector::ZeroVector;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float PingTime = -100.f;

	// Ask Vale team cooldown (server time it is ready again).
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DawnRun")
	float AskValeReadyTime = 0.f;

	bool IsRunOver() const { return Phase == ERunPhase::Won || Phase == ERunPhase::Lost; }
	bool IsRest() const { return Phase == ERunPhase::SafeRoom1 || Phase == ERunPhase::SafeRoom2; }
	int32 MissionNumber() const;
	FString GetMissionTitle() const;
	FString GetObjectiveText() const;
	FString GetObjectiveLabel() const;
	// Mission steps for the HUD tracker: M1..M5 done / current / ahead.
	static constexpr int32 NumMissions = 5;
};
