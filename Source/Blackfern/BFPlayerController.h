// Owns the screens and decides when the game listens to the mouse.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BFPlayerController.generated.h"

class UAudioComponent;
class UCameraComponent;
class UMaterialInstanceDynamic;
class SBFMenu;
class SBFHud;

UENUM()
enum class EBFPage : uint8 { None, Main, Briefing, Options, Controls, Pause, Dead, Won };

UCLASS()
class BLACKFERN_API ABFPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	ABFPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float DeltaTime) override;

	void EnterMission();
	void EndMission(bool bWon);
	void OpenPage(EBFPage Page);
	/** Back button: options and controls return to wherever they were opened from. */
	void Back();
	void Resume();
	EBFPage GetPage() const { return Page_; }
	bool InMission() const { return bInMission; }

private:
	void UseMenuInput(bool bMenu);
	TSharedPtr<SBFMenu> Menu;
	TSharedPtr<SBFHud> Hud;
	EBFPage Page_ = EBFPage::None;
	EBFPage Root_ = EBFPage::Main;
	bool bInMission = false;
	float EndDelay = -1.f;
	bool bEndWon = false;
	UPROPERTY() TObjectPtr<UAudioComponent> MenuDrone;
	FVector MenuCamBase = FVector::ZeroVector;
	FRotator MenuCamRot = FRotator::ZeroRotator;
	TWeakObjectPtr<AActor> MenuCam;
	UPROPERTY() TObjectPtr<UCameraComponent> MenuView;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MenuLens;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MenuCodec;
	float Clock = 0.f;
};
