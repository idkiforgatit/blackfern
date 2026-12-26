// The player: a searcher wearing a chest camera. The gun leads, the camera follows.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BFCore.h"
#include "BFCharacter.generated.h"

class UCameraComponent;
class USpotLightComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UAudioComponent;
class ABFForest;
class ABFGameMode;
class ABFInteractable;
class ABFCar;

UCLASS()
class BLACKFERN_API ABFCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	ABFCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;

	void SetControlEnabled(bool bEnabled) { bControl = bEnabled; }
	void Hurt(float Amount, const FVector& From);
	bool GiveAmmo(int32 Rounds);
	bool GiveHealth(float Amount);
	bool IsAlive() const { return Health > 0.f; }
	bool TorchOn() const { return bTorch && !bTorchBlink; }
	FVector TorchOrigin() const;
	FVector TorchDirection() const;
	FVector EyeLocation() const;
	float GetHealth() const { return Health; }
	float GetStamina() const { return Stamina; }
	const BFCore::FPistol& GetPistol() const { return Pistol; }
	ABFInteractable* GetFocus() const { return Focus.Get(); }
	float GetHoldAlpha() const { return HoldAlpha; }
	void ApplyOptions();
	/** Sit in or leave the recovery car. While seated the car reads the movement keys. */
	void SetCar(ABFCar* NewCar);
	bool InCar() const { return Car.IsValid(); }
	FVector2D GetMoveAxis() const { return MoveAxis; }
	bool HandbrakeDown() const { return bHandbrake; }
	/** Knock the camera about. 1 = a hard footstep, 6 = a crash. */
	void Jolt(float Strength);
	/** The torch contact plays up for a moment. */
	void FlickerTorch(float Seconds) { FlickerLeft = Seconds; }
	/** Seconds since the magazine was last checked; the HUD fades the ammo readout. */
	float AmmoShown = 0.f;

private:
	void ReadInput(float Dt);
	void UpdateMovement(float Dt);
	void UpdateCamera(float Dt);
	void UpdateWeapon(float Dt);
	void UpdateFocus(float Dt);
	void UpdateMotes(float Dt);
	void UpdateLens(float Dt);
	void Shoot();
	void Footstep(bool bHeavy);

	UPROPERTY() TObjectPtr<USceneComponent> ChestMount;
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<USceneComponent> WeaponRoot;
	UPROPERTY() TObjectPtr<USceneComponent> LeftHand;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Frame;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Slide;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Barrel;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Trigger;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Magazine;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ArmR;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ArmL;
	UPROPERTY() TObjectPtr<USpotLightComponent> Torch;
	UPROPERTY() TObjectPtr<USpotLightComponent> TorchSpill;
	UPROPERTY() TObjectPtr<UPointLightComponent> Flash;
	UPROPERTY() TObjectPtr<UPointLightComponent> HandFill;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Motes;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LensMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CodecMat;
	UPROPERTY() TObjectPtr<UAudioComponent> Breath;
	UPROPERTY() TObjectPtr<UAudioComponent> Heart;
	TWeakObjectPtr<ABFInteractable> Focus;
	TWeakObjectPtr<ABFCar> Car;
	bool bHandbrake = false;
	float FlickerLeft = 0.f;
	TWeakObjectPtr<ABFForest> Forest;
	TWeakObjectPtr<ABFGameMode> Game;

	BFCore::FPistol Pistol;
	BFCore::FRng Rng{20261u};
	float Health = 100.f, Stamina = 1.f, HoldAlpha = 0.f, SinceHurt = 99.f;
	bool bControl = false, bTorch = true, bTorchBlink = false, bAim = false, bSprint = false, bCrouch = false, bExhausted = false;
	FVector2D MoveAxis = FVector2D::ZeroVector;
	float AimYaw = 0.f, AimPitch = 0.f, CamYaw = 0.f, CamPitch = 0.f, MouseVX = 0.f, MouseVY = 0.f;
	float StepPhase = 0.f, StrideSpeed = 0.f, Clock = 0.f, AimBlend = 0.f, LowerBlend = 0.f, SlideBack = 0.f, TriggerPull = 0.f, FlashLeft = 0.f, Lean = 0.f, WallBlend = 0.f, DeathT = 0.f, Damage01 = 0.f, ShotShock = 0.f;
	int32 LastStep = 0;
	FRotator LastView = FRotator::ZeroRotator;
	FVector LastEye = FVector::ZeroVector;
	float ShearX = 0.f, ShearY = 0.f, Motion = 0.f, FlashRow = 0.f;
	BFCore::FSpring RecoilBack{7.5f, 0.55f}, RecoilPitch{6.0f, 0.42f}, RecoilRoll{7.0f, 0.40f}, SwayYaw{3.6f, 0.55f}, SwayPitch{3.8f, 0.55f};
	BFCore::FSpring ShockZ{5.5f, 0.34f}, ShockPitch{6.5f, 0.32f}, ShockRoll{5.0f, 0.30f}, ShockYaw{5.8f, 0.36f};
	TArray<FVector> MotePos;
	TArray<float> MoteSeed;
};
