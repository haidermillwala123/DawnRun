#include "DawnRunUI.h"

#include "DawnRunTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/SpectatorPawn.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor Amber(0.91f, 0.63f, 0.35f);
	const FLinearColor OffWhite(0.95f, 0.93f, 0.90f);
	const FLinearColor Panel(0.f, 0.f, 0.f, 0.72f);

	FSlateFontInfo Font(int32 Size, const char* Weight = "Bold") { return FCoreStyle::GetDefaultFontStyle(Weight, Size); }

	TSharedRef<SWidget> Label(const FString& S, int32 Size, const FLinearColor& C = OffWhite)
	{
		return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size)).ColorAndOpacity(C);
	}

	TSharedRef<SButton> Button(const FString& S, TFunction<void()> OnClick, TFunction<bool()> IsSelected = nullptr)
	{
		return SNew(SButton)
			.ButtonColorAndOpacity_Lambda([IsSelected]() { return IsSelected && IsSelected() ? Amber : FLinearColor(0.12f, 0.12f, 0.13f, 0.9f); })
			.ContentPadding(FMargin(16.f, 8.f))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(FText::FromString(S)).Font(Font(16)).ColorAndOpacity(OffWhite)
			];
	}

	// Only characters an IP or host name can hold, so the travel URL can't carry extra options.
	FString CleanAddress(const FString& In)
	{
		FString Out;
		for (const TCHAR C : In.TrimStartAndEnd()) { if (FChar::IsAlnum(C) || C == '.' || C == ':' || C == '-') { Out.AppendChar(C); } }
		return Out.Left(64);
	}

	// A slate brush that keeps the key art texture alive.
	FSlateBrush* KeyArtBrush()
	{
		static FSlateBrush Brush;
		if (UTexture2D* T = DawnRunUI::KeyArt())
		{
			Brush.SetResourceObject(T);
			Brush.ImageSize = FVector2D(1920.f, 1080.f);
		}
		return &Brush;
	}
}

FString& DawnRunUI::LastError()
{
	static FString Error;
	return Error;
}

UTexture2D* DawnRunUI::KeyArt()
{
	static TWeakObjectPtr<UTexture2D> Cached;
	if (!Cached.IsValid())
	{
		UTexture2D* T = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/T_KeyArt.T_KeyArt"));
		if (T) { T->AddToRoot(); }
		Cached = T;
	}
	return Cached.Get();
}

void DawnRunUI::CutsceneText(FName Id, FString& OutTitle, FString& OutBody)
{
	const FString S = Id.ToString();
	if (S == TEXT("CSSIntroHold") || S == TEXT("CSSIntroDoors"))
	{
		OutTitle = TEXT("01 / THE CRASH");
		OutBody = S == TEXT("CSSIntroHold")
			? TEXT("PROJECT TIDEWATER: A trial in Lab B3 started the outbreak.\nHarbor City General has the only cure sample. Get it out before sunrise.\nNEXT: Stay in the ring by the wreck until Dr. Vale makes radio contact.")
			: TEXT("PROJECT TIDEWATER: A trial in Lab B3 started the outbreak.\nHarbor City General has the only cure sample. Get it out before sunrise.\nNEXT: Bring the whole standing squad to the marked hospital entrance.");
	}
	else if (S == TEXT("CSSKeySearch") || S == TEXT("CSSKeyDorsey"))
	{
		OutTitle = TEXT("02 / VALE'S CALL");
		OutBody = S == TEXT("CSSKeyDorsey")
			? TEXT("VALE: Dorsey turned, and he's still carrying the keycard that opens Lab B3.\nNEXT: Follow his marker, then collect the card he drops.")
			: TEXT("VALE: Dorsey's card opens Lab B3. I marked the last place I saw him.\nNEXT: Go to the search marker and pick up the keycard.");
	}
	else if (S == TEXT("CSSLabSeal") || S == TEXT("CSSLabPower"))
	{
		OutTitle = TEXT("03 / LAB B3");
		OutBody = S == TEXT("CSSLabPower")
			? TEXT("The keycard got you in, but the cooler can't seal without power.\nNEXT: Hold F at the marked switch for three seconds, then go to Lab B3.")
			: TEXT("The keycard got you in. The cooler needs time to seal the only cure sample.\nNEXT: Enter the marked zone in Lab B3 and stay inside until sealing finishes.");
	}
	else if (S == TEXT("CSSRoofLift") || S == TEXT("CSSRoofStairs"))
	{
		OutTitle = TEXT("04 / GET THE CURE OUT");
		OutBody = S == TEXT("CSSRoofLift")
			? TEXT("The cure is sealed. A helicopter is circling, but the stairs have collapsed.\nNEXT: Take the service lift with the cure carrier and reach the roof marker.")
			: TEXT("The cure is sealed. A helicopter is circling, but the service lift is dead.\nNEXT: Take the exterior stairs with the cure carrier and reach the roof marker.");
	}
	else if (S == TEXT("CSSBoss"))
	{
		OutTitle = TEXT("05 / SUBJECT SEVEN");
		OutBody = TEXT("PILOT: I can't land with Subject Seven on the pad. Clear it and I'll come down.\nNEXT: Break its armor, then target the exposed glowing back.");
	}
	else if (S == TEXT("CSSEscape"))
	{
		OutTitle = TEXT("06 / EXTRACTION");
		OutBody = TEXT("PILOT: The roof is clear. I'm coming down. Don't leave the sample behind.\nNEXT: Get the squad and the cure inside the marked helipad ring.");
	}
	else if (S == TEXT("CS01"))
	{
		OutTitle = TEXT("PROJECT TIDEWATER");
		OutBody = TEXT("Harbor City General, Lab B3. A secret trial.\nSubject Seven was the first to take the serum.\nBy morning, the city was screaming.");
	}
	else if (S == TEXT("CS02"))
	{
		OutTitle = TEXT("CLEAN SLATE");
		OutBody = TEXT("At dawn the military firebombs the city.\nYour squad flies in to bring out the only cure sample.\nThe helicopter never lands. It falls.");
	}
	else if (S == TEXT("CS03"))
	{
		OutTitle = TEXT("VALE'S CALL");
		OutBody = TEXT("\"This is Dr. Mira Vale. I ran the trial. I can get you to the cure.\nThe lab keycard was on Dorsey, my security chief.\nAnd if you get lost - press H. Ask me anything.\"");
	}
	else if (S == TEXT("CS04"))
	{
		OutTitle = TEXT("LAB B3");
		OutBody = TEXT("A video log loops on a cracked screen.\n\"The cure is incomplete. It needs a sample from Patient Zero: E.V.\"\nVale goes quiet on the radio.");
	}
	else if (S == TEXT("E1"))
	{
		OutTitle = TEXT("SUNRISE");
		OutBody = TEXT("The helicopter clears the roof as the first bombs fall.\nThe cure is safe.\n...but who is E.V.?");
	}
	else
	{
		OutTitle = TEXT("CLEAN SLATE");
		OutBody = TEXT("The sun comes up over Harbor City.\nThe bombers come in low.\nThere is nothing left to save.");
	}
}

// ---------- Ask Vale ----------

void DawnRunUI::OpenAskVale(APlayerController* PC, TFunction<void(const FString&)> OnAsk)
{
	// Each local player's own window (multi-window PIE has one per player).
	UGameViewportClient* VC = PC && PC->GetLocalPlayer() ? PC->GetLocalPlayer()->ViewportClient.Get() : nullptr;
	if (!VC) { return; }
	static TSharedPtr<SWidget> Open;
	if (Open.IsValid()) { return; }

	TWeakObjectPtr<APlayerController> WeakPC = PC;
	TWeakObjectPtr<UGameViewportClient> WeakVC = VC;
	TSharedPtr<SEditableTextBox> Box;
	auto Close = [WeakPC, WeakVC]()
	{
		if (Open.IsValid() && WeakVC.IsValid()) { WeakVC->RemoveViewportWidgetContent(Open.ToSharedRef()); }
		Open.Reset();
		if (WeakPC.IsValid())
		{
			WeakPC->SetInputMode(FInputModeGameOnly());
			WeakPC->bShowMouseCursor = false;
		}
	};
	auto Send = [OnAsk, Close](const FString& Q) { if (!Q.TrimStartAndEnd().IsEmpty()) { OnAsk(Q); } Close(); };

	const TCHAR* Quick[] = { TEXT("Where do we search?"), TEXT("What's coming?"), TEXT("Any supplies near us?"), TEXT("What is Subject Seven?") };
	TSharedRef<SVerticalBox> Buttons = SNew(SVerticalBox);
	for (const TCHAR* Q : Quick)
	{
		const FString QS = Q;
		Buttons->AddSlot().AutoHeight().Padding(0, 3)[Button(QS, [Send, QS]() { Send(QS); })];
	}

	Open = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBorder).BorderBackgroundColor(Panel).Padding(20.f)
		[
			SNew(SBox).WidthOverride(520.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Label(TEXT("ASK DR. VALE"), 22, Amber)]
				+ SVerticalBox::Slot().AutoHeight()[Buttons]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 4)[Label(TEXT("Or type a question (120 characters), Enter to send, Esc to close"), 11)]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(Box, SEditableTextBox)
					.Font(Font(16, "Regular"))
					.HintText(FText::FromString(TEXT("Where is the keycard?")))
					.OnTextChanged_Lambda([](const FText&) {})
					.OnTextCommitted_Lambda([Send, Close](const FText& T, ETextCommit::Type How)
					{
						if (How == ETextCommit::OnEnter) { Send(T.ToString().Left(120)); }
						else if (How == ETextCommit::OnCleared) { Close(); }
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Button(TEXT("CLOSE"), [Close]() { Close(); })]
			]
		]
	];
	VC->AddViewportWidgetContent(Open.ToSharedRef(), 50);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Box);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
}

// ---------- Main menu ----------

ADawnRunMenuGameMode::ADawnRunMenuGameMode()
{
	PlayerControllerClass = ADawnRunMenuPC::StaticClass();
	DefaultPawnClass = ASpectatorPawn::StaticClass();
}

void ADawnRunMenuPC::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport) { return; }

	struct FChoice { int32 Hero = 3; int32 Difficulty = 1; };
	TSharedRef<FChoice> Pick = MakeShared<FChoice>();
	TWeakObjectPtr<ADawnRunMenuPC> WeakThis = this;
	TSharedPtr<SEditableTextBox> IpBox;

	auto Travel = [WeakThis, Pick](const FString& Where)
	{
		if (!WeakThis.IsValid()) { return; }
		DawnRunUI::LastError().Reset();
		WeakThis->ConsoleCommand(FString::Printf(TEXT("open %s?hero=%s"), *Where, GetHeroInfo(EHero(Pick->Hero)).Name));
	};

	TSharedRef<SHorizontalBox> Heroes = SNew(SHorizontalBox);
	for (int32 i = 0; i < 4; ++i)
	{
		const FHeroInfo& H = GetHeroInfo(EHero(i));
		Heroes->AddSlot().AutoWidth().Padding(4, 0)
		[
			Button(FString::Printf(TEXT("%s\n%s / %s"), H.Name, H.Role, H.Ability), [Pick, i]() { Pick->Hero = i; }, [Pick, i]() { return Pick->Hero == i; })
		];
	}
	TSharedRef<SHorizontalBox> Diffs = SNew(SHorizontalBox);
	for (int32 i = 0; i < 3; ++i)
	{
		Diffs->AddSlot().AutoWidth().Padding(4, 0)
		[
			Button(GetDifficultyInfo(EDifficulty(i)).Name, [Pick, i]() { Pick->Difficulty = i; }, [Pick, i]() { return Pick->Difficulty == i; })
		];
	}

	Menu = SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[SNew(SImage).Image(KeyArtBrush())]]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(60.f)
		[
			SNew(SBorder).BorderBackgroundColor(Panel).Padding(28.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Label(TEXT("DAWN RUN"), 48, Amber)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)[Label(TEXT("Get the cure to the roof before sunrise."), 14)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Label(TEXT("HERO"), 14, Amber)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Heroes]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 4)[Label(TEXT("DIFFICULTY (HOST)"), 14, Amber)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Diffs]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 18, 0, 4)
				[
					Button(TEXT("HOST A RUN"), [Travel, Pick]()
					{
						Travel(FString::Printf(TEXT("/Game/Maps/L_Greybox?listen?difficulty=%s"), *FString(GetDifficultyInfo(EDifficulty(Pick->Difficulty)).Name).ToLower()));
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 4)[Label(TEXT("JOIN BY IP"), 14, Amber)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SAssignNew(IpBox, SEditableTextBox).Font(Font(16, "Regular")).HintText(FText::FromString(TEXT("192.168.1.20")))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
					[
						Button(TEXT("JOIN"), [Travel, WeakBox = TWeakPtr<SEditableTextBox>(IpBox)]()
						{
							const TSharedPtr<SEditableTextBox> B = WeakBox.Pin();
							const FString Addr = B.IsValid() ? CleanAddress(B->GetText().ToString()) : FString();
							if (!Addr.IsEmpty()) { Travel(Addr); }
						})
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
				[
					SNew(STextBlock).Font(Font(12)).ColorAndOpacity(FLinearColor(1.f, 0.35f, 0.3f))
					.Text_Lambda([]() { return FText::FromString(DawnRunUI::LastError()); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[Button(TEXT("QUIT"), [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ConsoleCommand(TEXT("quit")); } })]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(16.f)
		[
			SNew(STextBlock).Font(Font(10, "Regular")).ColorAndOpacity(FLinearColor(1, 1, 1, 0.6f))
			.Text(FText::FromString(TEXT("Key art models: \"Soldier Full Tactical Gear\" by 1799danly (CC BY), \"S.W.A.T. Operator - Remastered\" by jeandiz, concrete by Poly Haven (CC0).")))
		];

	GEngine->GameViewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(IpBox);
	SetInputMode(Mode);
	bShowMouseCursor = true;

	// A refused join or a lost host lands back here with the reason.
	static bool bHooked = false;
	if (!bHooked)
	{
		bHooked = true;
		GEngine->OnNetworkFailure().AddLambda([](UWorld*, UNetDriver*, ENetworkFailure::Type, const FString& Error) { DawnRunUI::LastError() = Error; });
		GEngine->OnTravelFailure().AddLambda([](UWorld*, ETravelFailure::Type, const FString& Error) { DawnRunUI::LastError() = Error; });
	}
}

void ADawnRunMenuPC::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Menu.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(Menu.ToSharedRef()); }
	Menu.Reset();
	Super::EndPlay(Reason);
}
