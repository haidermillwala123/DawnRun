#include "DawnRunAI.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameMode.h"
#include "DawnRunGameState.h"
#include "DawnRunMarker.h"
#include "DawnRunZombie.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogDawnRunAI, Log, All);

namespace
{
	const TCHAR* PhaseName(ERunPhase P)
	{
		switch (P)
		{
		case ERunPhase::CrashSite: return TEXT("M1 hold the crash site");
		case ERunPhase::Keycard:   return TEXT("M2 find the keycard");
		case ERunPhase::SafeRoom1:
		case ERunPhase::SafeRoom2: return TEXT("safe room");
		case ERunPhase::Lab:       return TEXT("M3 seal the cure in the lab");
		case ERunPhase::Roof:      return TEXT("M4 carry the cure to the roof");
		case ERunPhase::Boss:      return TEXT("M5 fight Subject Seven on the roof");
		case ERunPhase::Escape:    return TEXT("M5 board the helicopter");
		default:                   return TEXT("over");
		}
	}

	// Pre-written Vale hints per mission (Ask Vale fallback).
	FString HintFor(ERunPhase P, bool bVersionB)
	{
		switch (P)
		{
		case ERunPhase::CrashSite: return bVersionB ? TEXT("Doors are east of the wreck. Don't stop moving.") : TEXT("Stay on the wreck. I need sixty seconds to patch through.");
		case ERunPhase::Keycard:   return bVersionB ? TEXT("Dorsey turned. Shoot him in the back, his front is armor.") : TEXT("Dorsey was in one of the side rooms. Follow the marker.");
		case ERunPhase::Lab:       return bVersionB ? TEXT("Get the power back first. Hold F at the switch.") : TEXT("Hold the lab. The cooler needs ninety seconds.");
		case ERunPhase::Roof:      return TEXT("East doors, then up. One route is blocked. Keep the carrier in the middle.");
		case ERunPhase::Boss:      return TEXT("Bombs and shotgun break its armor. Then hit the glowing back.");
		case ERunPhase::Escape:    return TEXT("The bird is down. Everyone on the pad, now!");
		default:                   return TEXT("Breathe. Reload. Heal. Then move.");
		}
	}
}

void UDawnRunAI::Init(ADawnRunGameMode* InGM)
{
	GM = InGM;
	Url = TEXT("http://127.0.0.1:8787");
	FParse::Value(FCommandLine::Get(), TEXT("AIServer="), Url);

	// The shared secret: environment first, then DawnRun/.env (host only, git-ignored). Never logged.
	Secret = FPlatformMisc::GetEnvironmentVariable(TEXT("DAWNRUN_AI_SECRET"));
	FString Env;
	if (Secret.IsEmpty() && FFileHelper::LoadFileToString(Env, *FPaths::Combine(FPaths::ProjectDir(), TEXT(".env"))))
	{
		TArray<FString> Lines;
		Env.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines)
		{
			if (L.StartsWith(TEXT("DAWNRUN_AI_SECRET="))) { Secret = L.Mid(18).TrimStartAndEnd().TrimQuotes(); }
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("NoAI"))) { Secret.Reset(); }
	UE_LOG(LogDawnRunAI, Log, TEXT("AI server %s (%s)"), *Url, Secret.IsEmpty() ? TEXT("off: no secret, rules only") : TEXT("on"));

	LoadMemory();
	// Warm-up call, so the first real call is not the slow one.
	Post(TEXT("warmup"), MakeShared<FJsonObject>(), [](TSharedPtr<FJsonObject>) {});
	GM->GetWorldTimerManager().SetTimer(WaveTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { PlanWave(); }), 20.f, true, 20.f);
}

// ---------- HTTP ----------

void UDawnRunAI::Post(const FString& Endpoint, const TSharedRef<FJsonObject>& Body, FDone OnDone)
{
	if (Secret.IsEmpty()) { OnDone(nullptr); return; }

	FString Payload;
	FJsonSerializer::Serialize(Body, TJsonWriterFactory<>::Create(&Payload));
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Url / Endpoint);
	Req->SetVerb(TEXT("POST"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Req->SetHeader(TEXT("x-dawnrun-secret"), Secret);
	Req->SetContentAsString(Payload);
	Req->SetTimeout(3.f);
	const double Started = FPlatformTime::Seconds();
	Req->OnProcessRequestComplete().BindWeakLambda(this, [Endpoint, OnDone, Started](FHttpRequestPtr, FHttpResponsePtr Res, bool bOk)
	{
		TSharedPtr<FJsonObject> Json;
		if (bOk && Res.IsValid() && Res->GetResponseCode() == 200)
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Res->GetContentAsString()), Json);
		}
		UE_LOG(LogDawnRunAI, Log, TEXT("AI %s %s in %.0f ms"), *Endpoint, Json.IsValid() ? TEXT("ok") : TEXT("failed, using rules"), (FPlatformTime::Seconds() - Started) * 1000.0);
		OnDone(Json);
	});
	Req->ProcessRequest();
}

void UDawnRunAI::SetWaiting(int32 Delta)
{
	Waiting = FMath::Max(0, Waiting + Delta);
	if (GM.IsValid()) { GM->RunState()->bValeWaiting = Waiting > 0; }
}

TSharedRef<FJsonObject> UDawnRunAI::GameStateJson() const
{
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	const ADawnRunGameState* GS = GM->RunState();
	TArray<ADawnRunCharacter*> Players;
	GM->GetPlayers(Players);
	float Health = 0.f;
	int32 Downed = 0;
	FString Carrier;
	for (ADawnRunCharacter* P : Players)
	{
		Health += P->GetHealth() / P->GetMaxHealth();
		Downed += P->IsOut() ? 1 : 0;
		if (P->HasCure()) { Carrier = P->GetHeroInfo().Name; }
	}
	J->SetStringField(TEXT("mission"), PhaseName(GS->Phase));
	J->SetStringField(TEXT("objective"), GS->GetObjectiveText());
	J->SetNumberField(TEXT("clock"), FMath::RoundToInt(GS->SecondsToSunrise));
	J->SetNumberField(TEXT("health"), FMath::RoundToInt(100.f * Health / FMath::Max(1, Players.Num())));
	J->SetNumberField(TEXT("downed"), Downed);
	J->SetStringField(TEXT("carrier"), Carrier);
	J->SetNumberField(TEXT("alive"), GS->ZombiesAlive);
	return J;
}

void UDawnRunAI::AddMemory(TSharedRef<FJsonObject>& Body) const
{
	TArray<TSharedPtr<FJsonValue>> Arr;
	for (int32 i = FMath::Max(0, Memory.Num() - 5); i < Memory.Num(); ++i) { Arr.Add(MakeShared<FJsonValueString>(Memory[i])); }
	Body->SetArrayField(TEXT("memory"), Arr);
}

// ---------- AI1 briefing ----------

void UDawnRunAI::OnPhase(ERunPhase Phase)
{
	if (Phase != ERunPhase::CrashSite || bBriefed || !GM.IsValid()) { return; }
	bBriefed = true;
	const ADawnRunGameMode* G = GM.Get();
	const FDifficultyInfo& DI = GetDifficultyInfo(G->Difficulty);

	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("difficulty"), DI.Name);
	TArray<TSharedPtr<FJsonValue>> Heroes;
	TArray<ADawnRunCharacter*> Players;
	G->GetPlayers(Players);
	for (ADawnRunCharacter* P : Players) { Heroes.Add(MakeShared<FJsonValueString>(P->GetHeroInfo().Name)); }
	Body->SetArrayField(TEXT("heroes"), Heroes);
	Body->SetStringField(TEXT("missions"), FString::Printf(TEXT("M1 %s, M2 %s, M3 %s"),
		G->Versions[0] ? TEXT("fight to the doors") : TEXT("hold the wreck"),
		G->Versions[1] ? TEXT("Dorsey turned into a Brute") : TEXT("search for Dorsey's body"),
		G->Versions[2] ? TEXT("restore power first") : TEXT("hold the lab")));
	Body->SetStringField(TEXT("route"), G->bStairsBlocked ? TEXT("stairs blocked, lift open") : TEXT("lift dead, stairs open"));
	Body->SetStringField(TEXT("mix"), TEXT("walkers, runners, screamers, rare brutes"));
	AddMemory(Body);

	SetWaiting(1);
	const bool bWreck = G->Versions[0] == 0;
	Post(TEXT("briefing"), Body, [this, bWreck](TSharedPtr<FJsonObject> J)
	{
		SetWaiting(-1);
		if (!GM.IsValid()) { return; }
		FString Line;
		if (!J.IsValid() || !J->TryGetStringField(TEXT("line"), Line))
		{
			Line = Memory.Num() > 0
				? FString::Printf(TEXT("Vale here. You made it back. %s Do better than last time."), bWreck ? TEXT("Hold the wreck till I patch through.") : TEXT("Get to the hospital doors."))
				: FString::Printf(TEXT("Vale here. Your bird went down by my hospital. %s Sunrise kills us all."), bWreck ? TEXT("Hold the wreck till I patch through.") : TEXT("Get to the doors."));
		}
		GM->ValeSay(Line);
	});
}

// ---------- AI2 horde planner ----------

FString UDawnRunAI::RuleRecipe() const
{
	const ADawnRunGameState* GS = GM->RunState();
	TArray<ADawnRunCharacter*> Players;
	GM->GetPlayers(Players);
	float Health = 0.f;
	int32 Downed = 0;
	for (ADawnRunCharacter* P : Players) { Health += P->GetHealth() / P->GetMaxHealth(); Downed += P->IsOut() ? 1 : 0; }
	Health /= FMath::Max(1, Players.Num());
	if (Downed > 0 || Health < 0.4f) { return TEXT("walker_flood"); }
	if (GM->CureCarrier() && FMath::FRand() < 0.35f) { return TEXT("carrier_flank"); }
	const float R = FMath::FRand();
	if (GM->RunTime > 120.f && R < 0.15f) { return TEXT("brute_push"); }
	if (R < 0.45f) { return TEXT("runner_rush"); }
	if (R < 0.6f) { return TEXT("screamer_ambush"); }
	return GS->Phase == ERunPhase::Lab ? TEXT("runner_rush") : TEXT("walker_flood");
}

void UDawnRunAI::PlanWave()
{
	if (!GM.IsValid()) { return; }
	const ADawnRunGameState* GS = GM->RunState();
	if (GS->IsRunOver() || GS->IsRest()) { return; }

	TSharedRef<FJsonObject> Body = GameStateJson();
	Body->SetStringField(TEXT("lastRecipe"), LastRecipe);
	Post(TEXT("horde"), Body, [this](TSharedPtr<FJsonObject> J)
	{
		if (!GM.IsValid()) { return; }
		FString Recipe, Warning;
		const bool bAI = J.IsValid() && J->TryGetStringField(TEXT("recipe"), Recipe);
		if (!bAI) { Recipe = RuleRecipe(); }
		// Never the same wave twice running unless the squad is bleeding (walker_flood is the ease-off wave).
		if (Recipe == LastRecipe && Recipe != TEXT("walker_flood")) { Recipe = RuleRecipe(); }
		// The server already checks the shape; the game checks again before acting on it.
		if (Recipe == TEXT("brute_push") && GM->RunTime < 120.f) { Recipe = TEXT("walker_flood"); }
		if (Recipe == TEXT("carrier_flank") && !GM->CureCarrier()) { Recipe = TEXT("runner_rush"); }
		ApplyRecipe(Recipe);
		if (bAI && J->TryGetStringField(TEXT("warning"), Warning) && FMath::FRand() < 0.5f) { GM->ValeSay(Warning); }
	});
}

void UDawnRunAI::ApplyRecipe(const FString& Recipe)
{
	struct FRecipe { const TCHAR* Name; float W, R, S, B, Intensity; };
	static const FRecipe Recipes[] = {
		{ TEXT("walker_flood"),    1.f, 0.1f, 0.05f, 0.f,  1.3f },
		{ TEXT("runner_rush"),     0.3f, 1.f, 0.05f, 0.f,  1.1f },
		{ TEXT("screamer_ambush"), 0.6f, 0.3f, 0.6f, 0.f,  1.0f },
		{ TEXT("brute_push"),      0.8f, 0.2f, 0.1f, 0.6f, 0.9f },
		{ TEXT("carrier_flank"),   0.5f, 1.f, 0.1f, 0.f,  1.2f },
	};
	for (const FRecipe& R : Recipes)
	{
		if (Recipe != R.Name) { continue; }
		GM->Mix[0] = R.W; GM->Mix[1] = R.R; GM->Mix[2] = R.S; GM->Mix[3] = R.B;
		GM->Intensity = R.Intensity;
		LastRecipe = Recipe;
		if (Recipe == TEXT("carrier_flank"))
		{
			if (ADawnRunCharacter* C = GM->CureCarrier())
			{
				for (int32 i = 0; i < 3; ++i) { GM->SpawnZombie(C->GetActorLocation(), EZombieType::Runner); }
			}
		}
		UE_LOG(LogDawnRunAI, Log, TEXT("Wave: %s"), *Recipe);
		return;
	}
}

// ---------- AI3 Ask Vale ----------

FVector UDawnRunAI::PingLocation(const FString& Ping, const ADawnRunCharacter* Who) const
{
	const auto At = [](const TWeakObjectPtr<ADawnRunMarker>& M) { return M.IsValid() ? FVector(M->GetActorLocation()) : FVector::ZeroVector; };
	if (Ping == TEXT("search_area")) { return At(GM->KeySpot); }
	if (Ping == TEXT("lab")) { return At(GM->Lab); }
	if (Ping == TEXT("roof")) { return At(GM->Roof); }
	if (Ping == TEXT("helipad")) { return At(GM->Helipad); }
	if (Ping == TEXT("supply") && Who)
	{
		const ADawnRunMarker* M = GM->NearestMarker(EMarkerKind::PickupSpot, Who->GetActorLocation());
		return M ? M->GetActorLocation() : FVector::ZeroVector;
	}
	return FVector::ZeroVector;
}

void UDawnRunAI::Ask(ADawnRunCharacter* Who, const FString& Question)
{
	if (!GM.IsValid()) { return; }
	// Control characters out, 120 characters max. The text is sent to the server, never logged.
	FString Clean;
	for (const TCHAR C : Question) { if (C >= 32 && C != 127) { Clean.AppendChar(C); } }
	Clean = Clean.Left(120).TrimStartAndEnd();
	if (Clean.IsEmpty()) { Clean = TEXT("What do we do now?"); }

	TSharedRef<FJsonObject> Body = GameStateJson();
	Body->SetStringField(TEXT("hero"), Who ? Who->GetHeroInfo().Name : TEXT(""));
	Body->SetStringField(TEXT("question"), Clean);
	AddMemory(Body);

	SetWaiting(1);
	TWeakObjectPtr<ADawnRunCharacter> WeakWho = Who;
	Post(TEXT("ask"), Body, [this, WeakWho](TSharedPtr<FJsonObject> J)
	{
		SetWaiting(-1);
		if (!GM.IsValid()) { return; }
		ADawnRunGameState* GS = GM->RunState();
		FString Answer, Ping;
		if (!J.IsValid() || !J->TryGetStringField(TEXT("answer"), Answer))
		{
			Answer = HintFor(GS->Phase, GS->MissionVersion == 1);
			Ping = TEXT("none");
		}
		else
		{
			J->TryGetStringField(TEXT("ping"), Ping);
		}
		GM->ValeSay(Answer);
		const FVector Where = PingLocation(Ping, WeakWho.Get());
		if (!Where.IsZero())
		{
			GS->PingLocation = Where;
			GS->PingTime = GS->GetServerWorldTimeSeconds();
		}
	});
}

// ---------- AI4 news, AI5 Squad Memory ----------

void UDawnRunAI::OnRunEnd(bool bWon, const FString& Why)
{
	if (!GM.IsValid()) { return; }
	GM->GetWorldTimerManager().ClearTimer(WaveTimer);
	const ADawnRunGameMode* G = GM.Get();
	ADawnRunGameState* GS = GM->RunState();
	const int32 Left = FMath::RoundToInt(GS->SecondsToSunrise);

	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("won"), bWon);
	Body->SetStringField(TEXT("reason"), Why);
	Body->SetNumberField(TEXT("timeLeft"), Left);
	Body->SetNumberField(TEXT("kills"), GS->Kills);
	Body->SetNumberField(TEXT("downs"), G->Downs);
	Body->SetNumberField(TEXT("revives"), G->Revives);
	Body->SetStringField(TEXT("difficulty"), GetDifficultyInfo(G->Difficulty).Name);
	TArray<TSharedPtr<FJsonValue>> Heroes;
	TArray<ADawnRunCharacter*> Players;
	G->GetPlayers(Players);
	for (ADawnRunCharacter* P : Players)
	{
		const int32 H = int32(P->GetHero());
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), P->GetHeroInfo().Name);
		O->SetNumberField(TEXT("kills"), G->KillsByHero[H]);
		O->SetNumberField(TEXT("downs"), G->DownsByHero[H]);
		Heroes.Add(MakeShared<FJsonValueObject>(O));
	}
	Body->SetArrayField(TEXT("heroes"), Heroes);
	AddMemory(Body);

	// Rules version first, so the end screen is never empty.
	GS->NewsReport = bWon
		? FString::Printf(TEXT("SQUAD ESCAPES HARBOR CITY HOSPITAL. A helicopter lifted off the roof at dawn with %d minutes to spare and %d infected behind it."), Left / 60, GS->Kills)
		: FString::Printf(TEXT("SILENCE AT HARBOR CITY HOSPITAL. %s %d infected fell before the end."), *Why, GS->Kills);
	GS->Awards.Reset();
	for (ADawnRunCharacter* P : Players)
	{
		const int32 H = int32(P->GetHero());
		const FString Title = G->DownsByHero[H] >= 2 ? FString::Printf(TEXT("Floor inspector (%d downs)"), G->DownsByHero[H])
			: FString::Printf(TEXT("Cleanup crew (%d kills)"), G->KillsByHero[H]);
		GS->Awards.Add(FString::Printf(TEXT("%s: %s"), P->GetHeroInfo().Name, *Title));
	}

	// Squad Memory: a short rules-made summary, length-checked before saving.
	int32 WorstHero = 0;
	for (int32 i = 1; i < 4; ++i) { if (G->DownsByHero[i] > G->DownsByHero[WorstHero]) { WorstHero = i; } }
	FString Summary = FString::Printf(TEXT("Run %d on %s: %s%s. %d kills, %d downs%s."), Memory.Num() + 1, GetDifficultyInfo(G->Difficulty).Name,
		bWon ? TEXT("escaped") : TEXT("lost"), bWon ? *FString::Printf(TEXT(" with %d:%02d left"), Left / 60, Left % 60) : TEXT(""),
		GS->Kills, G->Downs, G->DownsByHero[WorstHero] > 0 ? *FString::Printf(TEXT(", %s went down most"), GetHeroInfo(EHero(WorstHero)).Name) : TEXT(""));
	SaveMemory(Summary.Left(200));

	Post(TEXT("news"), Body, [this](TSharedPtr<FJsonObject> J)
	{
		if (!GM.IsValid() || !J.IsValid()) { return; }
		ADawnRunGameState* GS = GM->RunState();
		FString Headline, Report;
		if (!J->TryGetStringField(TEXT("headline"), Headline) || !J->TryGetStringField(TEXT("report"), Report)) { return; }
		GS->NewsReport = Headline.ToUpper() + TEXT(". ") + Report;
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (J->TryGetArrayField(TEXT("awards"), Arr) && Arr->Num() > 0)
		{
			GS->Awards.Reset();
			for (const TSharedPtr<FJsonValue>& V : *Arr)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				FString Hero, Title;
				if (V->TryGetObject(O) && (*O)->TryGetStringField(TEXT("hero"), Hero) && (*O)->TryGetStringField(TEXT("title"), Title))
				{
					GS->Awards.Add(FString::Printf(TEXT("%s: %s"), *Hero, *Title));
				}
			}
		}
	});
}

void UDawnRunAI::LoadMemory()
{
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SquadMemory.txt"))))
	{
		Text.ParseIntoArrayLines(Memory);
	}
}

void UDawnRunAI::SaveMemory(const FString& Summary)
{
	if (Summary.IsEmpty() || Summary.Len() > 200) { return; }
	Memory.Add(Summary);
	while (Memory.Num() > 10) { Memory.RemoveAt(0); }
	FFileHelper::SaveStringToFile(FString::Join(Memory, TEXT("\n")), *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SquadMemory.txt")));
}
