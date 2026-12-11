#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "DawnRunHUD.generated.h"

// shortcut: Canvas HUD for the greybox; a styled UMG HUD from the mockup can replace it later
UCLASS()
class DAWNRUN_API ADawnRunHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void Text(const FString& S, float X, float Y, const FLinearColor& Color, float Scale, bool bCenter);
	void Diamond(const FVector& World, const FString& Label, const FLinearColor& Color, float W, float H);
	void Bar(float CX, float Y, float Width, float Pct, const FLinearColor& Color, const FString& Label);
	// Returns true when a full-screen card (cutscene or end screen) was drawn.
	bool DrawCards(class ADawnRunGameState* GS, float W, float H);

	// Objective marker: a pulsing diamond on screen, or an arrow on the screen edge pointing at it.
	void ObjectiveMarker(const FVector& World, const FString& Label, const FLinearColor& Color, float W, float H, bool bInZone);
	// Top panel: clock, M1-M5 tracker, mission, objective and a live status line. Returns its bottom edge.
	float DrawObjectivePanel(class ADawnRunGameState* GS, class ADawnRunCharacter* Me, float W);
	FString StatusLine(class ADawnRunGameState* GS, class ADawnRunCharacter* Me, FLinearColor& OutColor) const;
	// Centre card for a few seconds when the objective changes ("M1 COMPLETE  /  NEW OBJECTIVE").
	void DrawObjectiveChange(class ADawnRunGameState* GS, float W, float H);
	// Floating tags on nearby pickups and guns, and the E prompt.
	void DrawPickupTags(class ADawnRunCharacter* Me, float W, float H);
	void UpdateBeacon(class ADawnRunGameState* GS, class ADawnRunCharacter* Me);
	// Floating damage numbers and red markers pointing at whatever hit you.
	void DrawDamagePops(class ADawnRunCharacter* Me);
	void DrawHurtMarkers(class ADawnRunCharacter* Me, float CX, float CY);
	TWeakObjectPtr<class ADawnRunProps> Props;

	// Last Vale line and ping already heard, so each plays its sound once.
	float HeardValeTime = -1.f;
	float HeardPingTime = -1.f;

	// Objective change tracking (local, per screen).
	FString SeenObjective;
	int32 SeenMission = 0;
	int32 CompletedMission = 0;
	uint8 SeenPhase = 255;
	float ObjectiveChangedAt = -100.f;

	TWeakObjectPtr<class ADawnRunBeacon> Beacon;
	// Local lighting, fog, grade, dust and wind (see ADawnRunAtmosphere), made once the run is on screen.
	TWeakObjectPtr<class ADawnRunAtmosphere> Atmosphere;
};
