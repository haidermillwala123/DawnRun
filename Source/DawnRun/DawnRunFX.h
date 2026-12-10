#pragma once

#include "CoreMinimal.h"

class UWorld;

// Cosmetic, client-side effects built from code (no Niagara assets): tracers, blood droplets and blood decals.
// Every machine calls these itself from the shot or death it already receives; nothing here replicates.
namespace DawnRunFX
{
	// A short-lived glowing streak from Start to End.
	void Tracer(UWorld* World, const FVector& Start, const FVector& End);
	// Blood burst at Point, travelling along Dir: a few droplets plus a splat on the nearest surface behind.
	void Blood(UWorld* World, const FVector& Point, const FVector& Dir, float Scale = 1.f);
	// A blood pool on the floor under Point (deaths).
	void BloodPool(UWorld* World, const FVector& Point, float Scale = 1.f);
}
