#include "BFPlayerController.h"
#include "BFAssets.h"
#include "BFCharacter.h"
#include "BFCore.h"
#include "BFGameMode.h"
#include "BFScreens.h"
#include "BFSettings.h"
#include "Blackfern.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

ABFPlayerController::ABFPlayerController() { bShowMouseCursor = false; bAutoManageActiveCameraTarget = true; }

void ABFPlayerController::BeginPlay()
{
	Super::BeginPlay();
	UGameViewportClient* V = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!IsLocalController() || !V) { return; }
	SAssignNew(Hud, SBFHud).Owner(this);
	SAssignNew(Menu, SBFMenu).Owner(this);
	V->AddViewportWidgetContent(Hud.ToSharedRef(), 5);
	V->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	BFAssets::Loop(GetRootComponent(), TEXT("ForestLoop"), 0.75f, 0.f, false);
	if (!bInMission)
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->ActorHasTag(TEXT("MenuCam"))) { continue; }
			MenuCam = *It; MenuCamBase = It->GetActorLocation(); MenuCamRot = It->GetActorRotation(); SetViewTarget(*It);
			if (ACameraActor* Cam = Cast<ACameraActor>(*It))
			{
				MenuView = Cam->GetCameraComponent();
				MenuLens = BFAssets::AddScreenEffect(MenuView, TEXT("M_BodycamLens")); MenuCodec = BFAssets::AddScreenEffect(MenuView, TEXT("M_BodycamCodec"));
			}
			break;
		}
		if (APawn* P = GetPawn()) { P->SetActorHiddenInGame(true); }
		MenuDrone = BFAssets::Loop(GetRootComponent(), TEXT("MenuDrone"), 0.55f, 0.f, false);
		OpenPage(EBFPage::Main);
	}
}

void ABFPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGameViewportClient* V = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		if (Menu) { V->RemoveViewportWidgetContent(Menu.ToSharedRef()); }
		if (Hud) { V->RemoveViewportWidgetContent(Hud.ToSharedRef()); }
	}
	Menu.Reset(); Hud.Reset();
	Super::EndPlay(Reason);
}

void ABFPlayerController::UseMenuInput(bool bMenu)
{
	SetShowMouseCursor(bMenu);
	if (bMenu)
	{
		FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); M.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		if (Menu) { M.SetWidgetToFocus(Menu); }
		SetInputMode(M);
	}
	else { SetInputMode(FInputModeGameOnly()); }
}

void ABFPlayerController::OpenPage(EBFPage Page)
{
	if (Page == EBFPage::Main || Page == EBFPage::Pause || Page == EBFPage::Dead || Page == EBFPage::Won) { Root_ = Page; }
	Page_ = Page;
	if (Menu) { Menu->Show(Page); }
	UseMenuInput(Page != EBFPage::None);
	SetPause(bInMission && Page != EBFPage::None && Root_ == EBFPage::Pause);
	if (ABFCharacter* C = Cast<ABFCharacter>(GetPawn())) { C->SetControlEnabled(bInMission && Page == EBFPage::None); }
}

void ABFPlayerController::Back() { OpenPage(Root_); }
void ABFPlayerController::Resume() { OpenPage(EBFPage::None); }

void ABFPlayerController::EnterMission()
{
	bInMission = true; EndDelay = -1.f;
	if (MenuDrone) { MenuDrone->FadeOut(1.5f, 0.f); MenuDrone = nullptr; }
	if (APawn* P = GetPawn()) { P->SetActorHiddenInGame(false); SetViewTarget(P); }
	OpenPage(EBFPage::None);
	BFAssets::Play2D(this, TEXT("CameraOn"), 0.7f);
}

void ABFPlayerController::EndMission(bool bWon)
{
	bEndWon = bWon; EndDelay = bWon ? 1.6f : 4.2f;
	if (ABFCharacter* C = Cast<ABFCharacter>(GetPawn())) { C->SetControlEnabled(false); }
}

void ABFPlayerController::PlayerTick(float Dt)
{
	Super::PlayerTick(Dt);
	Clock += Dt;
	if (AActor* A = MenuCam.Get(); A && !bInMission)
	{
		// The menu is a camera somebody dropped: almost still, still recording.
		// The menu is this camera's live picture, so it goes through the same lens.
		const float Look = 0.9f * UBFSettings::Get()->LensEffect;
		if (MenuView) { MenuView->SetFieldOfView(BFAssets::LensFov(85.5f, Look)); }
		if (MenuLens) { MenuLens->SetScalarParameterValue(TEXT("Strength"), Look); }
		if (MenuCodec) { MenuCodec->SetScalarParameterValue(TEXT("Strength"), Look); }
		A->SetActorLocationAndRotation(MenuCamBase + FVector(0.f, 0.f, 0.5f * BFCore::Noise1(Clock * 0.3f, 71)), MenuCamRot + FRotator(0.35f * BFCore::Noise1(Clock * 0.21f, 72), 0.5f * BFCore::Noise1(Clock * 0.17f, 73), 0.3f * BFCore::Noise1(Clock * 0.19f, 74)));
	}
	if (EndDelay > 0.f) { EndDelay -= Dt; if (EndDelay <= 0.f) { OpenPage(bEndWon ? EBFPage::Won : EBFPage::Dead); } }
	if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::P) || WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
	{
		if (Page_ == EBFPage::None && bInMission && EndDelay <= 0.f) { OpenPage(EBFPage::Pause); }
	}
}
