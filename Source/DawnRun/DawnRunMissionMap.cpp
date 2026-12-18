#include "DawnRunMissionMap.h"

#include "DawnRunCharacter.h"
#include "DawnRunGameState.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/HUD.h"

namespace DawnRunMissionMap
{
void Draw(AHUD& HUD, UCanvas& Canvas, const ADawnRunGameState& GS, const ADawnRunCharacter& Player)
{
	if (!GEngine || Canvas.ClipX <= 0.f || Canvas.ClipY <= 0.f) { return; }
	const float Fit = FMath::Min(Canvas.ClipX / 1240.f, Canvas.ClipY / 690.f);
	const FVector2D Origin((Canvas.ClipX - 1160.f * Fit) * .5f, (Canvas.ClipY - 620.f * Fit) * .5f);
	const FLinearColor White(.91f,.95f,.92f), Muted(.57f,.69f,.71f), Ink(.10f,.17f,.20f);
	const FLinearColor Mint(.47f,.93f,.80f), Gold(1.f,.74f,.35f), Roof(.66f,.72f,1.f);
	UFont* Font = GEngine->GetLargeFont();
	auto Rect = [&](double X, double Y, double W, double H, FLinearColor C)
	{
		HUD.DrawRect(C, Origin.X + X * Fit, Origin.Y + Y * Fit, W * Fit, H * Fit);
	};
	auto Text = [&](const FString& S, double X, double Y, FLinearColor C, float Scale, bool bCentered = false)
	{
		float W = 0.f, H = 0.f;
		if (bCentered) { HUD.GetTextSize(S, W, H, Font, Scale * Fit); }
		HUD.DrawText(S, C, Origin.X + X * Fit - (bCentered ? W * .5f : 0.f), Origin.Y + Y * Fit, Font, Scale * Fit);
	};
	auto Line = [&](FVector2D A, FVector2D B, FLinearColor C, float Thickness = 1.f)
	{
		A = Origin + A * Fit; B = Origin + B * Fit;
		HUD.DrawLine(A.X, A.Y, B.X, B.Y, C, Thickness * Fit);
	};
	// Tools/build_greybox.py: world X points east, Y points north, coordinates below in metres.
	constexpr double Metre = 4.68;
	auto Map = [&](double East, double North) -> FVector2D
	{
		return FVector2D(51. + (East + 120.) * Metre, 359. - North * Metre);
	};
	auto Box = [&](double West, double East, double South, double North, FLinearColor C, FLinearColor Edge)
	{
		const FVector2D A = Map(West,North), B = Map(East,South);
		Rect(A.X,A.Y,B.X-A.X,B.Y-A.Y,C);
		Line(A,{B.X,A.Y},Edge); Line({B.X,A.Y},B,Edge); Line(B,{A.X,B.Y},Edge); Line({A.X,B.Y},A,Edge);
	};
	auto Label = [&](const TCHAR* S, double X, double Y, FLinearColor C, float Size = .90f)
	{
		const auto P = Map(X,Y); Text(S,P.X,P.Y,C,Size,true);
	};
	auto Stroke = [&](double X1, double Y1, double X2, double Y2, FLinearColor C, float Width = 1.f)
	{
		Line(Map(X1,Y1),Map(X2,Y2),C,Width);
	};
	HUD.DrawRect(FLinearColor(.011f,.019f,.023f,.86f),0,0,Canvas.ClipX,Canvas.ClipY);
	Rect(0,0,1160,620,FLinearColor(.039f,.067f,.080f,.985f));
	Rect(0,0,1160,3,Mint);
	Text(TEXT("DAWN RUN  /  FIELD NAVIGATION"),38,18,Mint,.9f);
	Text(TEXT("Hospital escape route"),38,39,White,1.9f);
	Text(TEXT("[M] CLOSE MAP  /  LIVE GAME"),997,41,Muted,.97f,true);
	Rect(37,86,1086,2,Ink);
	Box(-120,84,-45,45,FLinearColor(.054f,.087f,.10f),Ink);
	for (int X=-120; X<=80; X+=20) { Stroke(X,-45,X,45,Ink); }
	for (int Y=-40; Y<=40; Y+=20) { Stroke(-120,Y,84,Y,Ink); }
	Box(-76,-40,-20,20,FLinearColor(.13f,.11f,.083f),FLinearColor(.33f,.29f,.20f));
	Label(TEXT("CRASH YARD"),-58,13,Gold);
	Box(-40,40,-25,25,FLinearColor(.086f,.142f,.16f),Muted);
	Box(-40,40,-3,3,FLinearColor(.15f,.24f,.26f),Muted);
	Stroke(-40,0,40,0,Mint,.8f);
	Label(TEXT("ADMISSIONS"),-32,3,Mint,.7f);
	for (int Side : {-1,1})
	{
		const TCHAR* Names[] = {Side>0?TEXT("WARD 01"):TEXT("WARD 02"),Side>0?TEXT("RECORDS"):TEXT("PHARMACY"),
			Side>0?TEXT("LAB B3 N"):TEXT("LAB B3 S"),TEXT("SERVICE")};
		for(int I=0; I<4; ++I)
		{
			const double W=-40.+20.*I;
			Box(W,W+20,Side>0?3.:-25.,Side>0?25.:-3.,
				I==2?FLinearColor(.11f,.27f,.23f):FLinearColor(.085f,.155f,.176f),Ink);
			Label(Names[I],W+10,Side*13.,I==2?Mint:White);
			// Gaps in each inner wall mark the real corridor entrances.
			Stroke(W+8.5,Side*3.,W+11.5,Side*3.,Muted,2.f);
		}
	}
	const bool bRouteKnown = GS.Phase == ERunPhase::Roof || GS.Phase == ERunPhase::SafeRoom2 ||
		GS.Phase == ERunPhase::Boss || GS.Phase == ERunPhase::Escape;
	const bool bLift = GS.bRoofRouteUsesLift;
	const auto LiftInk = bRouteKnown ? (bLift ? Gold : Muted) : Roof;
	const auto StairInk = bRouteKnown ? (bLift ? Muted : Gold) : Roof;
	Box(40,57,13.5,16.5,Ink,LiftInk);
	Box(40,57,-16.5,-13.5,Ink,StairInk);
	Label(!bRouteKnown ? TEXT("LIFT") : bLift ? TEXT("LIFT / OPEN") : TEXT("LIFT / CLOSED"),48.5,22,LiftInk,.69f);
	Label(!bRouteKnown ? TEXT("STAIRS") : bLift ? TEXT("STAIRS / CLOSED") : TEXT("STAIRS / OPEN"),48.5,-18,StairInk,.69f);
	if (bRouteKnown)
	{
		const double Y = bLift ? 15. : -15.;
		Stroke(35., Y, 60., Y, Gold, 2.f);
	}
	Box(57,80,-20,20,FLinearColor(.16f,.17f,.28f),Roof);
	Box(68,76,-4,4,FLinearColor(.23f,.25f,.39f),Roof);
	Label(TEXT("ROOFTOP"),68.5,14,Roof);
	Label(TEXT("H"),72,1.5,White,1.f);
	Label(TEXT("HELIPAD"),72,-9,Roof,.65f);
	Stroke(-103,28,-103,39,Muted,1.5f);
	Stroke(-104,37,-103,39,Muted,1.5f); Stroke(-102,37,-103,39,Muted,1.5f);
	Label(TEXT("N"),-103,44,White);
	const FVector P = Player.GetActorLocation();
	const FVector O = GS.bCureDropped ? FVector(GS.CureLocation) : FVector(GS.ObjectiveLocation);
	const auto Project = [&](const FVector& V)
	{
		return Map(FMath::Clamp(V.X/100.,-120.,84.),FMath::Clamp(V.Y/100.,-45.,45.));
	};
	const auto Elevation = [](const FVector& V) -> const TCHAR*
	{
		if (V.Z >= 425.f) { return TEXT("ROOFTOP"); }
		if (V.Z >= 175.f) { return TEXT("UPPER ACCESS"); }
		return TEXT("GROUND");
	};
	const bool bHasGoal = !GS.IsRunOver() && !O.IsNearlyZero() && !GS.GetObjectiveLabel().IsEmpty();
	if (bHasGoal)
	{
		const auto Q = Project(O);
		const FVector2D Top(0,-9), Right(9,0), Bottom(0,9), Left(-9,0);
		Line(Q+Top,Q+Right,Gold,2.3f); Line(Q+Right,Q+Bottom,Gold,2.3f);
		Line(Q+Bottom,Q+Left,Gold,2.3f); Line(Q+Left,Q+Top,Gold,2.3f);
		Rect(Q.X-2,Q.Y-2,4,4,Gold);
	}
	const auto Q=Project(P);
	const FVector Heading=Player.GetActorForwardVector();
	const FVector2D F=FVector2D(Heading.X,-Heading.Y).GetSafeNormal();
	const FVector2D S(-F.Y,F.X);
	const auto Tip=Q+F*10., RearA=Q-F*6.+S*6., RearB=Q-F*6.-S*6.;
	Line(Tip,RearA,Mint,2.3f); Line(RearA,RearB,Mint,2.3f); Line(RearB,Tip,Mint,2.3f);
	Rect(Q.X-2,Q.Y-2,4,4,Mint);
	Rect(36,578,1088,1,Ink);
	Text(TEXT("TRIANGLE  YOU"),52,590,Mint,.91f);
	Text(TEXT("DIAMOND  ACTIVE OBJECTIVE"),210,590,Gold,.91f);
	Text(TEXT("VIOLET  ROOFTOP / VERTICAL ACCESS"),442,590,Roof,.91f);
	Rect(72,94,1016,54,FLinearColor(.072f,.112f,.129f,.98f));
	Text(GS.GetMissionTitle(),88,97,White,1.24f);
	Text(GS.GetObjectiveText(),88,120,White,1.00f);
	FString Summary = FString::Printf(TEXT("YOU  /  %s"), Elevation(P));
	if (bHasGoal)
	{
		Summary += FString::Printf(TEXT("       NEXT  /  %s  /  %s  /  %d m"),
			*GS.GetObjectiveLabel(), Elevation(O), FMath::RoundToInt(FVector::Distance(P,O)/100.f));
	}
	float SummaryWidth = 0.f, SummaryHeight = 0.f;
	HUD.GetTextSize(Summary, SummaryWidth, SummaryHeight, Font, .82f * Fit);
	Text(Summary,1120. - SummaryWidth / Fit,590,bHasGoal?Gold:Muted,.82f);
}
}
