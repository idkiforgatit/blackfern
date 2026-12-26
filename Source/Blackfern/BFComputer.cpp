#include "BFComputer.h"
#include "BFAssets.h"
#include "BFCharacter.h"
#include "BFGameMode.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "Blackfern"

ABFComputer::ABFComputer()
{
	Item = EBFItem::Computer; HoldTime = 1.2f; UseRadius = 190.f;
	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen")); Screen->SetupAttachment(Mesh);
	Screen->SetWidgetSpace(EWidgetSpace::World); Screen->SetDrawSize(FVector2D(640.f, 480.f)); Screen->SetTwoSided(false); Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// The monitor faces +Y; SM_Computer_Screen gives the glass its curve and reflections just in front.
	Screen->SetRelativeLocationAndRotation(FVector(-12.f, 13.3f, 22.5f), FRotator(0.f, 90.f, 0.f)); Screen->SetRelativeScale3D(FVector(0.047f));
}

void ABFComputer::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Phosphor(0.42f, 1.f, 0.56f);
	Screen->SetSlateWidget(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox")).BorderBackgroundColor(FLinearColor(0.004f, 0.012f, 0.006f)).Padding(26.f)[SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Mono", 17)).ColorAndOpacity(Phosphor).AutoWrapText(true).Text_Lambda([this]() { return FText::FromString(Shown + (FMath::Frac(ScreenClock * 1.6f) < 0.5f && Pc != EPc::Off ? TEXT("\u2588") : TEXT(""))); })]);
	Light->SetLightColor(Phosphor); Light->SetAttenuationRadius(420.f); Light->SetRelativeLocation(FVector(-12.f, 34.f, 24.f));
}

bool ABFComputer::Powered() const { const ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>(); return G && G->GetMission().Stage >= BFCore::EStage::BootComputer; }
bool ABFComputer::CanUse() const { return Pc == EPc::Off || Pc == EPc::Ready; }

FText ABFComputer::Prompt() const
{
	if (!Powered()) { return LOCTEXT("PcDead", "Terminal. No power"); }
	return Pc == EPc::Off ? LOCTEXT("PcBoot", "Hold to boot the terminal") : LOCTEXT("PcCall", "Hold to call the recovery car");
}

void ABFComputer::Use(ABFCharacter*)
{
	ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>();
	if (!G || !CanUse()) { return; }
	if (!Powered()) { BFAssets::PlayAt(this, TEXT("ComputerDeny"), GetActorLocation(), 0.8f, 1.f, 1200.f); G->Say(LOCTEXT("PcNoPower", "Dead. It's fed from the mast. The relay has to be running first."), 4.f); return; }
	if (Pc == EPc::Off)
	{
		Pc = EPc::Booting; Shown.Reset(); Typed = 0.f; BFAssets::PlayAt(this, TEXT("ComputerBoot"), GetActorLocation(), 1.f, 1.f, 2500.f);
		Script = TEXT("BLACKFERN DISTRICT  FIELD TERMINAL 7\nMEMORY 4096K ........ OK\nLINE FROM MAST ...... 11.8 V\nLAST SHUTDOWN ....... 01:52 NOT CLEAN\n\nLOADING RECOVERY DISPATCH\n~~~UNIT R4 ............ READY\nROAD .................. NORTH BARRIER CLOSED\nHEAT IN AREA .......... 14 PERSONS\nHEAT IN AREA .......... 0 PERSONS\n\nCALL UNIT R4 TO STATION?  ");
	}
	else
	{
		Pc = EPc::Calling; Script += TEXT("YES\n~~UNIT R4 MOVING\nSOMETHING ELSE IS MOVING"); BFAssets::PlayAt(this, TEXT("KeyType"), GetActorLocation(), 1.f, 1.f, 1500.f, 4);
	}
}

void ABFComputer::Tick(float Dt)
{
	Super::Tick(Dt);
	ScreenClock += Dt;
	const float Glow = Pc == EPc::Off ? 0.f : 1.6f + 0.25f * BFCore::Noise1(ScreenClock * 9.f, 5); Light->SetIntensity(Glow);
	if (Pc != EPc::Booting && Pc != EPc::Calling) { return; }
	Pause -= Dt; if (Pause > 0.f) { return; }
	Typed += Dt * 62.f;
	while (Typed >= 1.f && Shown.Len() < Script.Len())
	{
		Typed -= 1.f; const TCHAR C = Script[Shown.Len()];
		if (C == TEXT('~')) { Script.RemoveAt(Shown.Len()); Pause = 0.45f; return; }
		Shown.AppendChar(C); if (C == TEXT('\n')) { Pause = 0.10f; return; }
	}
	if (Shown.Len() >= Script.Len())
	{
		if (Pc == EPc::Booting) { Pc = EPc::Ready; }
		else { Pc = EPc::Done; if (ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>()) { G->CarCalled(); } }
	}
}
#undef LOCTEXT_NAMESPACE
