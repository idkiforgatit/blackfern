#include "BFScreens.h"
#include "BFAssets.h"
#include "BFCharacter.h"
#include "BFGameMode.h"
#include "BFInteractable.h"
#include "BFSettings.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "Blackfern"

namespace
{
	const FLinearColor BFInk(0.80f, 0.82f, 0.80f), BFInkDim(0.42f, 0.45f, 0.44f), BFInkSignal(0.90f, 0.25f, 0.05f);
	const FSlateBrush* BFWhite() { static const FSlateColorBrush B(FLinearColor::White); return &B; }
	FSlateFontInfo BFFont(const TCHAR* Face, int32 Size, int32 Spacing = 0) { FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Face, Size); F.LetterSpacing = Spacing; return F; }
}

// ---------------------------------------------------------------------------- overlay
ABFGameMode* SBFHud::Game() const { return Owner.IsValid() && Owner->GetWorld() ? Owner->GetWorld()->GetAuthGameMode<ABFGameMode>() : nullptr; }
ABFCharacter* SBFHud::Player() const { return Owner.IsValid() ? Cast<ABFCharacter>(Owner->GetPawn()) : nullptr; }
EVisibility SBFHud::InPlay() const { return Owner.IsValid() && Owner->InMission() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }

FText SBFHud::Stamp() const
{
	const ABFGameMode* G = Game();
	const int32 T = 4 * 3600 + 41 * 60 + 7 + (G ? int32(G->GetMission().Elapsed) : 0);
	return FText::FromString(FString::Printf(TEXT("2026-08-29  %02d:%02d:%02dZ"), T / 3600, (T / 60) % 60, T % 60));
}
FText SBFHud::Heading() const
{
	// The unit's GPS writes a bearing into the stamp. Unreal's +X is east and +Y is south on this map.
	static const TCHAR* N[] = {TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW")};
	const ABFCharacter* P = Player(); if (!P) { return FText::GetEmpty(); }
	const float H = FMath::Fmod(float(P->GetActorRotation().Yaw) + 450.f, 360.f); return FText::FromString(FString::Printf(TEXT("HDG %03d %s"), int32(H), N[int32(H / 45.f + 0.5f) % 8]));
}
FText SBFHud::AmmoText() const { const ABFCharacter* P = Player(); return P ? FText::FromString(FString::Printf(TEXT("%d / %d"), P->GetPistol().Loaded(), P->GetPistol().Reserve)) : FText::GetEmpty(); }
FSlateColor SBFHud::AmmoColor() const { const ABFCharacter* P = Player(); const float A = P ? FMath::Clamp(P->AmmoShown, 0.f, 1.f) : 0.f; const bool bLow = P && P->GetPistol().Loaded() <= 3; return FSlateColor((bLow ? BFInkSignal : BFInk).CopyWithNewOpacity(A)); }
FSlateColor SBFHud::Fade() const { const ABFGameMode* G = Game(); return FSlateColor(FLinearColor(0.f, 0.f, 0.f, G ? FMath::Square(G->EndFade()) * 0.86f : 0.f)); }
FText SBFHud::PromptText() const
{
	const ABFCharacter* P = Player(); const ABFInteractable* I = P ? P->GetFocus() : nullptr;
	return I ? FText::Format(LOCTEXT("PromptFmt", "[E]  {0}"), I->Prompt()) : FText::GetEmpty();
}

void SBFHud::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner; Start = FApp::GetCurrentTime();
	SetVisibility(EVisibility::HitTestInvisible);
	const FVector2D Sh(1.f, 1.f); const FLinearColor ShC(0.f, 0.f, 0.f, 0.75f);
	ChildSlot
	[
		SNew(SOverlay).Visibility(this, &SBFHud::InPlay)
		+ SOverlay::Slot()[SNew(SImage).Image(BFWhite()).ColorAndOpacity(this, &SBFHud::Fade)]
		// device stamp, burned into the picture the way a recorder writes it
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 34.f, 44.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 15)).ColorAndOpacity(BFInk).ShadowOffset(Sh).ShadowColorAndOpacity(ShC).Text(this, &SBFHud::Stamp)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 15)).ColorAndOpacity(BFInk).ShadowOffset(Sh).ShadowColorAndOpacity(ShC).Text(LOCTEXT("Unit", "BLACKFERN SAR  CAM 04"))]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 13)).ColorAndOpacity(BFInkDim).ShadowOffset(Sh).ShadowColorAndOpacity(ShC).Text(this, &SBFHud::Heading)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 12)).ColorAndOpacity_Lambda([this]() { return FSlateColor(BFInkSignal.CopyWithNewOpacity(FMath::Frac(FApp::GetCurrentTime() - Start) < 0.55 ? 1.f : 0.25f)); }).Text(LOCTEXT("Rec", "REC"))]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(44.f, 34.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(430.f)[SNew(STextBlock).AutoWrapText(true).Font(BFFont(TEXT("Regular"), 13)).ColorAndOpacity(BFInkDim).ShadowOffset(Sh).ShadowColorAndOpacity(ShC).Text_Lambda([this]() { const ABFGameMode* G = Game(); return G ? G->Objective() : FText::GetEmpty(); })]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 92.f)
		[
			SNew(SBox).MaxDesiredWidth(820.f)[SNew(STextBlock).AutoWrapText(true).Justification(ETextJustify::Center).Font(BFFont(TEXT("Regular"), 17)).ColorAndOpacity(BFInk).ShadowOffset(FVector2D(1.5f, 1.5f)).ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f)).Text_Lambda([this]() { const ABFGameMode* G = Game(); return G && UBFSettings::Get()->bCaptions ? G->Caption() : FText::GetEmpty(); })]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 250.f, 0.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Font(BFFont(TEXT("Regular"), 15)).ColorAndOpacity(BFInk).ShadowOffset(Sh).ShadowColorAndOpacity(ShC).Text(this, &SBFHud::PromptText)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f)
			[
				SNew(SBox).HeightOverride(3.f).WidthOverride_Lambda([this]() { const ABFCharacter* P = Player(); return FOptionalSize(P ? 180.f * FMath::Clamp(P->GetHoldAlpha(), 0.f, 1.f) : 0.f); })[SNew(SImage).Image(BFWhite()).ColorAndOpacity(BFInkSignal)]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 48.f, 40.f)
		[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 18)).ColorAndOpacity(this, &SBFHud::AmmoColor).ShadowOffset(Sh).ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.f)).Text(this, &SBFHud::AmmoText)]
	];
}

// ---------------------------------------------------------------------------- menu
void SBFMenu::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(BFWhite()).ColorAndOpacity_Lambda([this]() { const bool bEnd = Current == EBFPage::Dead || Current == EBFPage::Won; return FSlateColor(FLinearColor(0.f, 0.f, 0.f, bEnd ? 0.70f : (Current == EBFPage::Main ? 0.18f : 0.62f))); })]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(110.f, 60.f, 0.f, 60.f)[SAssignNew(Holder, SBox)]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 48.f, 36.f)[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 11)).ColorAndOpacity(BFInkDim).Text(LOCTEXT("MenuStamp", "CAM 02  LAST SIGNAL 01:46:32"))]
	];
	Show(EBFPage::None);
}

void SBFMenu::Show(EBFPage Page)
{
	Current = Page;
	SetVisibility(Page == EBFPage::None ? EVisibility::Collapsed : EVisibility::Visible);
	if (Holder) { Holder->SetContent(Build(Page)); }
}

FReply SBFMenu::OnKeyDown(const FGeometry&, const FKeyEvent& Key)
{
	if (Key.GetKey() == EKeys::Escape && Owner.IsValid())
	{
		if (Current == EBFPage::Pause) { Owner->Resume(); return FReply::Handled(); }
		if (Current == EBFPage::Options || Current == EBFPage::Controls || Current == EBFPage::Briefing) { UBFSettings::Get()->Store(); Owner->Back(); return FReply::Handled(); }
	}
	return FReply::Unhandled();
}

TSharedRef<SWidget> SBFMenu::Title(const FText& Text, int32 Size) { return SNew(STextBlock).Font(BFFont(TEXT("Bold"), Size, Size > 40 ? 140 : 20)).ColorAndOpacity(BFInk).Text(Text); }
TSharedRef<SWidget> SBFMenu::Body(const FText& Text, float Width) { return SNew(SBox).WidthOverride(Width)[SNew(STextBlock).AutoWrapText(true).LineHeightPercentage(1.25f).Font(BFFont(TEXT("Regular"), 14)).ColorAndOpacity(FLinearColor(0.62f, 0.65f, 0.63f)).Text(Text)]; }

TSharedRef<SWidget> SBFMenu::Button(const FText& Text, FAction Action)
{
	TSharedRef<SButton> B = SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder").ContentPadding(FMargin(0.f, 7.f)).HAlign(HAlign_Left)
		.OnHovered_Lambda([this]() { if (Owner.IsValid()) { BFAssets::Play2D(Owner.Get(), TEXT("UiHover"), 0.25f); } })
		.OnClicked_Lambda([this, Action]() { if (ABFPlayerController* PC = Owner.Get()) { BFAssets::Play2D(PC, TEXT("UiClick"), 0.5f); Action(*PC); } return FReply::Handled(); });
	const TWeakPtr<SButton> W = B;
	auto Lit = [W]() { const TSharedPtr<SButton> P = W.Pin(); return P && (P->IsHovered() || P->HasKeyboardFocus()); };
	B->SetContent(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).HeightOverride(20.f).WidthOverride_Lambda([Lit]() { return FOptionalSize(Lit() ? 4.f : 0.f); })[SNew(SImage).Image(BFWhite()).ColorAndOpacity(BFInkSignal)]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Margin_Lambda([Lit]() { return FMargin(Lit() ? 14.f : 0.f, 0.f, 0.f, 0.f); }).Font(BFFont(TEXT("Regular"), 21)).ColorAndOpacity_Lambda([Lit]() { return FSlateColor(Lit() ? FLinearColor::White : FLinearColor(0.66f, 0.68f, 0.67f)); }).Text(Text)]);
	return B;
}

TSharedRef<SWidget> SBFMenu::Slider(const FText& Label, float Min, float Max, float* Value, const FText& Hint)
{
	auto Changed = [this, Min, Max, Value](float V) { *Value = FMath::Lerp(Min, Max, V); if (ABFPlayerController* PC = Owner.Get()) { UBFSettings::Get()->Apply(PC->GetWorld()); if (ABFCharacter* C = Cast<ABFCharacter>(PC->GetPawn())) { C->ApplyOptions(); } } };
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(230.f)[SNew(STextBlock).Font(BFFont(TEXT("Regular"), 15)).ColorAndOpacity(BFInk).Text(Label)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(260.f)[SNew(SSlider).Value((*Value - Min) / (Max - Min)).StepSize(0.02f).SliderBarColor(BFInkDim).SliderHandleColor(BFInkSignal).OnValueChanged_Lambda(Changed)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f)[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 13)).ColorAndOpacity(BFInkDim).Text_Lambda([Value]() { return FText::FromString(FString::Printf(TEXT("%.2f"), *Value)); })]]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 11.f)[SNew(STextBlock).Font(BFFont(TEXT("Regular"), 10)).ColorAndOpacity(BFInkDim).Text(Hint)];
}

TSharedRef<SWidget> SBFMenu::Toggle(const FText& Label, bool* Value)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(230.f)[SNew(STextBlock).Font(BFFont(TEXT("Regular"), 15)).ColorAndOpacity(BFInk).Text(Label)]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder").OnClicked_Lambda([Value]() { *Value = !*Value; return FReply::Handled(); })[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 15)).ColorAndOpacity_Lambda([Value]() { return FSlateColor(*Value ? BFInkSignal : BFInkDim); }).Text_Lambda([Value]() { return *Value ? LOCTEXT("On", "On") : LOCTEXT("Off", "Off"); })]];
}

TSharedRef<SWidget> SBFMenu::Row(const FText& Key, const FText& Does)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(230.f)[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 13)).ColorAndOpacity(BFInkSignal).Text(Key)]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(BFFont(TEXT("Regular"), 14)).ColorAndOpacity(BFInk).Text(Does)];
}

TSharedRef<SWidget> SBFMenu::Build(EBFPage Page)
{
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	auto Add = [&V](TSharedRef<SWidget> W, float Gap = 0.f) { V->AddSlot().AutoHeight().Padding(0.f, Gap, 0.f, 0.f)[W]; };
	auto Go = [](EBFPage To) { return FAction([To](ABFPlayerController& PC) { PC.OpenPage(To); }); };
	auto Mode = [](ABFPlayerController& PC) { return PC.GetWorld()->GetAuthGameMode<ABFGameMode>(); };
	UBFSettings* S = UBFSettings::Get();
	const FAction Quit = [](ABFPlayerController& PC) { UKismetSystemLibrary::QuitGame(PC.GetWorld(), &PC, EQuitPreference::Quit, false); };
	const FAction Again = [Mode](ABFPlayerController& PC) { if (ABFGameMode* G = Mode(PC)) { G->Restart(); } };
	const FAction ToMenu = [Mode](ABFPlayerController& PC) { if (ABFGameMode* G = Mode(PC)) { G->ReturnToMenu(); } };
	switch (Page)
	{
	case EBFPage::Main:
		Add(Title(LOCTEXT("Name", "BLACKFERN"), 64)); Add(Body(LOCTEXT("Tag", "Team Three went into the bog at midnight. You have their last three cameras to find, one pistol and one light.")), 6.f);
		Add(Button(LOCTEXT("Start", "Start mission"), Go(EBFPage::Briefing)), 44.f); Add(Button(LOCTEXT("Options", "Options"), Go(EBFPage::Options))); Add(Button(LOCTEXT("Controls", "Controls"), Go(EBFPage::Controls))); Add(Button(LOCTEXT("Quit", "Quit to desktop"), Quit));
		break;
	case EBFPage::Briefing:
		Add(Title(LOCTEXT("BriefT", "Before you go in"), 32));
		Add(Body(LOCTEXT("Brief1", "Find three body cameras. One is at the hikers' tent, one out on the peat cuttings, one in the hunters' hut. Each blinks red and beeps.")), 18.f);
		Add(Body(LOCTEXT("Brief2", "Take them to the relay under the ridge mast. Starting it is loud. It puts power back in the ranger station, where you can boot the terminal and call the recovery car.")), 12.f);
		Add(Body(LOCTEXT("Brief3", "They hear running and gunfire. They see your light long before they see you. Aim for the head, and count your rounds. If something huge gets up, do not fight it. Drive until you see the sun.")), 12.f);
		Add(Button(LOCTEXT("GoIn", "Turn the camera on"), [Mode](ABFPlayerController& PC) { if (ABFGameMode* G = Mode(PC)) { G->StartMission(); } }), 34.f); Add(Button(LOCTEXT("Back", "Back"), [](ABFPlayerController& PC) { PC.Back(); }));
		break;
	case EBFPage::Options:
		Add(Title(LOCTEXT("OptT", "Options"), 32));
		Add(Slider(LOCTEXT("Sens", "Look sensitivity"), 0.1f, 3.f, &S->Sensitivity, LOCTEXT("SensH", "Mouse and right stick")), 22.f);
		Add(Slider(LOCTEXT("Shake", "Camera movement"), 0.f, 1.5f, &S->CameraShake, LOCTEXT("ShakeH", "Lower this if the body camera makes you feel sick")));
		Add(Slider(LOCTEXT("Lens", "Lens and compression"), 0.f, 1.5f, &S->LensEffect, LOCTEXT("LensH", "Wide lens, sensor noise and video compression")));
		Add(Slider(LOCTEXT("Bright", "Brightness"), -1.5f, 2.5f, &S->Brightness, LOCTEXT("BrightH", "Exposure, in stops")));
		Add(Slider(LOCTEXT("Vol", "Volume"), 0.f, 1.f, &S->Volume, LOCTEXT("VolH", "Everything")));
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(230.f)[SNew(STextBlock).Font(BFFont(TEXT("Regular"), 15)).ColorAndOpacity(BFInk).Text(LOCTEXT("Quality", "Graphics quality"))]]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder").OnClicked_Lambda([this, S]() { S->Quality = (S->Quality + 1) % 4; if (Owner.IsValid()) { S->ApplyQuality(Owner->GetWorld()); } return FReply::Handled(); })[SNew(STextBlock).Font(BFFont(TEXT("Mono"), 15)).ColorAndOpacity(BFInkSignal).Text_Lambda([S]() { static const FText N[] = {LOCTEXT("Q0", "Low"), LOCTEXT("Q1", "Medium"), LOCTEXT("Q2", "High"), LOCTEXT("Q3", "Epic")}; return N[FMath::Clamp(S->Quality, 0, 3)]; })]]);
		Add(Toggle(LOCTEXT("Caps", "Captions"), &S->bCaptions), 8.f); Add(Toggle(LOCTEXT("Inv", "Invert vertical look"), &S->bInvertY), 8.f);
		Add(Button(LOCTEXT("SaveBack", "Save and go back"), [S](ABFPlayerController& PC) { S->Store(); PC.Back(); }), 26.f);
		break;
	case EBFPage::Controls:
		Add(Title(LOCTEXT("ConT", "Controls"), 32)); Add(SNew(SSpacer).Size(FVector2D(1.f, 16.f)));
		Add(Row(LOCTEXT("K1", "W A S D"), LOCTEXT("D1", "Move")), 4.f); Add(Row(LOCTEXT("K2", "Shift"), LOCTEXT("D2", "Run. Loud, and you tire")), 4.f); Add(Row(LOCTEXT("K3", "Ctrl or C"), LOCTEXT("D3", "Crouch. Quiet")), 4.f); Add(Row(LOCTEXT("K4", "Right mouse"), LOCTEXT("D4", "Steady aim")), 4.f); Add(Row(LOCTEXT("K5", "Left mouse"), LOCTEXT("D5", "Fire")), 4.f);
		Add(Row(LOCTEXT("K6", "R"), LOCTEXT("D6", "Reload, and check your rounds")), 4.f); Add(Row(LOCTEXT("K7", "F"), LOCTEXT("D7", "Light on or off")), 4.f); Add(Row(LOCTEXT("K8", "E"), LOCTEXT("D8", "Take or use (hold)")), 4.f); Add(Row(LOCTEXT("K9", "Z / X"), LOCTEXT("D9", "Lean left or right")), 4.f); Add(Row(LOCTEXT("K10", "Space"), LOCTEXT("D10", "Jump")), 4.f); Add(Row(LOCTEXT("K11", "Esc or P"), LOCTEXT("D11", "Pause")), 4.f);
		Add(Row(LOCTEXT("K12", "In the car"), LOCTEXT("D12", "W and S drive and brake, A and D steer, Space is the handbrake")), 4.f);
		Add(Body(LOCTEXT("Pad", "Gamepads work too: triggers aim and fire, or brake and accelerate in the car. X reloads, Y uses, D-pad up is the light.")), 14.f); Add(Button(LOCTEXT("Back", "Back"), [](ABFPlayerController& PC) { PC.Back(); }), 24.f);
		break;
	case EBFPage::Pause:
		Add(Title(LOCTEXT("PauseT", "Recording paused"), 32)); Add(Button(LOCTEXT("Resume", "Resume"), [](ABFPlayerController& PC) { PC.Resume(); }), 28.f); Add(Button(LOCTEXT("Options", "Options"), Go(EBFPage::Options))); Add(Button(LOCTEXT("Controls", "Controls"), Go(EBFPage::Controls))); Add(Button(LOCTEXT("Restart", "Restart mission"), Again)); Add(Button(LOCTEXT("LeaveM", "Leave to main menu"), ToMenu));
		break;
	case EBFPage::Dead: case EBFPage::Won:
	{
		const ABFGameMode* G = Owner.IsValid() ? Mode(*Owner) : nullptr; const BFCore::FMission M = G ? G->GetMission() : BFCore::FMission();
		const bool bWon = Page == EBFPage::Won; const int32 T = int32(M.Elapsed);
		Add(Title(bWon ? LOCTEXT("WonT", "Camera four recovered") : LOCTEXT("DeadT", "Signal lost"), 40));
		Add(Body(bWon ? LOCTEXT("WonB", "You drove out into the morning. The forest road stays closed. Nobody has asked for the bodies back.") : LOCTEXT("DeadB", "Camera four is still recording. The next search team is already on the road.")), 10.f);
		Add(Body(FText::FromString(FString::Printf(TEXT("Time %d:%02d     Cameras %d/3     Put down %d     Shots %d, hit %d%%"), T / 60, T % 60, M.FoundCount(), M.Kills, M.Shots, M.Shots ? M.Hits * 100 / M.Shots : 0)), 760.f), 18.f);
		Add(Button(bWon ? LOCTEXT("Again", "Play again") : LOCTEXT("Retry", "Send another searcher"), Again), 30.f); Add(Button(LOCTEXT("LeaveM", "Leave to main menu"), ToMenu));
		break;
	}
	default: break;
	}
	return V;
}
#undef LOCTEXT_NAMESPACE
