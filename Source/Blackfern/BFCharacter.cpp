#include "BFCharacter.h"
#include "BFAssets.h"
#include "BFCar.h"
#include "BFForest.h"
#include "BFGameMode.h"
#include "BFInteractable.h"
#include "BFSettings.h"
#include "BFZombie.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr float BodyWalkSpeed = 205.f, BodyAimSpeed = 125.f, BodySprintSpeed = 460.f, BodyCrouchSpeed = 105.f;
	/** Pistol grip relative to the camera (cm): hip-ready, aimed, and lowered. */
	const FVector PistolHipPos(40.f, 4.5f, -4.2f), PistolAimPos(38.f, 0.f, -7.4f), PistolLowPos(37.f, 5.f, -15.f);
	/** Before the lens shader bends the picture; about 108 and 95 degrees across afterwards. */
	constexpr float BodyCamFov = 112.f, BodyCamAimFov = 99.5f;
}

ABFCharacter::ABFCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(30.f, 90.f);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = BodyWalkSpeed; Move->MaxAcceleration = 900.f; Move->BrakingDecelerationWalking = 700.f; Move->GroundFriction = 5.f;
	Move->MaxStepHeight = 42.f; Move->SetWalkableFloorAngle(48.f); Move->JumpZVelocity = 320.f; Move->AirControl = 0.05f;

	ChestMount = CreateDefaultSubobject<USceneComponent>(TEXT("ChestMount"));
	ChestMount->SetupAttachment(GetCapsuleComponent());
	ChestMount->SetRelativeLocation(FVector(10.f, 0.f, 46.f)); // about 1.36 m above the ground: breast-bone height
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("BodyCamera"));
	Camera->SetupAttachment(ChestMount);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(BodyCamFov);
	WeaponRoot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponRoot"));
	WeaponRoot->SetupAttachment(ChestMount);
	LeftHand = CreateDefaultSubobject<USceneComponent>(TEXT("LeftHand"));
	LeftHand->SetupAttachment(WeaponRoot);

	auto Part = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(true);
		return C;
	};
	Frame = Part(TEXT("Frame"), WeaponRoot); Slide = Part(TEXT("Slide"), WeaponRoot); Barrel = Part(TEXT("Barrel"), WeaponRoot); Trigger = Part(TEXT("Trigger"), WeaponRoot);
	Lens = Part(TEXT("Lens"), WeaponRoot); ArmR = Part(TEXT("ArmR"), WeaponRoot); ArmL = Part(TEXT("ArmL"), LeftHand); Magazine = Part(TEXT("Magazine"), WeaponRoot);

	// About 900 lumens: a tight hot spot plus a wide dim spill, as real weapon lights have.
	Torch = CreateDefaultSubobject<USpotLightComponent>(TEXT("Torch"));
	Torch->SetupAttachment(WeaponRoot);
	Torch->SetRelativeLocation(FVector(14.8f, 0.f, -0.5f));
	Torch->SetIntensityUnits(ELightUnits::Candelas);
	Torch->SetIntensity(4800.f); Torch->SetInnerConeAngle(4.5f); Torch->SetOuterConeAngle(16.f); Torch->SetAttenuationRadius(9000.f);
	Torch->SetSourceRadius(0.8f); Torch->SetUseTemperature(true); Torch->SetTemperature(5900.f); Torch->SetVolumetricScatteringIntensity(0.5f);
	TorchSpill = CreateDefaultSubobject<USpotLightComponent>(TEXT("TorchSpill"));
	TorchSpill->SetupAttachment(WeaponRoot);
	TorchSpill->SetRelativeLocation(FVector(14.8f, 0.f, -0.5f));
	TorchSpill->SetIntensityUnits(ELightUnits::Candelas);
	TorchSpill->SetIntensity(420.f); TorchSpill->SetInnerConeAngle(20.f); TorchSpill->SetOuterConeAngle(46.f); TorchSpill->SetAttenuationRadius(3500.f);
	TorchSpill->SetUseTemperature(true); TorchSpill->SetTemperature(5600.f); TorchSpill->SetVolumetricScatteringIntensity(0.3f);
	// Torch light thrown back by the forest. Without it the hands and pistol are black cut-outs against the beam.
	HandFill = CreateDefaultSubobject<UPointLightComponent>(TEXT("HandFill"));
	HandFill->SetupAttachment(Camera);
	HandFill->SetRelativeLocation(FVector(5.f, -22.f, 24.f));
	HandFill->SetIntensityUnits(ELightUnits::Candelas);
	HandFill->SetIntensity(0.9f); HandFill->SetAttenuationRadius(114.f); HandFill->SetSourceRadius(8.f); HandFill->SetCastShadows(false); HandFill->SetVolumetricScatteringIntensity(0.f);
	Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlash"));
	Flash->SetupAttachment(WeaponRoot);
	Flash->SetRelativeLocation(FVector(20.f, 0.f, 4.4f));
	Flash->SetIntensityUnits(ELightUnits::Candelas);
	Flash->SetIntensity(0.f); Flash->SetAttenuationRadius(2500.f); Flash->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f)); Flash->SetCastShadows(true);

	Motes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Motes"));
	Motes->SetupAttachment(GetCapsuleComponent());
	Motes->SetUsingAbsoluteLocation(true); Motes->SetUsingAbsoluteRotation(true); Motes->SetUsingAbsoluteScale(true);
	Motes->SetCollisionEnabled(ECollisionEnabled::NoCollision); Motes->SetCastShadow(false);
	GetMesh()->SetVisibility(false);
}

void ABFCharacter::BeginPlay()
{
	Super::BeginPlay();
	auto Set = [](UStaticMeshComponent* C, const TCHAR* N) { if (UStaticMesh* M = BFAssets::Mesh(N)) { C->SetStaticMesh(M); } };
	Set(Frame, TEXT("SM_Pistol_Frame")); Set(Slide, TEXT("SM_Pistol_Slide")); Set(Barrel, TEXT("SM_Pistol_Barrel")); Set(Trigger, TEXT("SM_Pistol_Trigger"));
	Set(Magazine, TEXT("SM_Pistol_Mag")); Set(Lens, TEXT("SM_Pistol_Lens")); Set(ArmR, TEXT("SM_Arm_R")); Set(ArmL, TEXT("SM_Arm_L"));
	Forest = ABFForest::Find(GetWorld());
	Game = GetWorld()->GetAuthGameMode<ABFGameMode>();
	AimYaw = CamYaw = GetActorRotation().Yaw;

	LensMat = BFAssets::AddScreenEffect(Camera, TEXT("M_BodycamLens")); CodecMat = BFAssets::AddScreenEffect(Camera, TEXT("M_BodycamCodec"));
	LastView = Camera->GetComponentRotation(); LastEye = Camera->GetComponentLocation();
	if (UStaticMesh* M = BFAssets::Mesh(TEXT("SM_Mote")))
	{
		Motes->SetStaticMesh(M);
		TArray<FTransform> Init;
		for (int32 i = 0; i < 220; ++i)
		{
			MotePos.Add(GetActorLocation() + FVector(Rng.Range(-450.f, 450.f), Rng.Range(-450.f, 450.f), Rng.Range(-120.f, 260.f)));
			MoteSeed.Add(Rng.Range(0.f, 100.f));
			Init.Add(FTransform(FRotator::ZeroRotator, MotePos[i], FVector(Rng.Range(0.5f, 1.6f))));
		}
		Motes->AddInstances(Init, false, true, false);
	}
	Breath = BFAssets::Loop(GetCapsuleComponent(), TEXT("BreathLoop"), 0.5f, 0.f, false);
	Heart = BFAssets::Loop(GetCapsuleComponent(), TEXT("HeartLoop"), 0.01f, 0.f, false);
	ApplyOptions();
}

void ABFCharacter::ApplyOptions()
{
	const UBFSettings* S = UBFSettings::Get();
	FPostProcessSettings& P = Camera->PostProcessSettings;
	P.bOverride_AutoExposureMethod = true; P.AutoExposureMethod = AEM_Histogram;
	P.bOverride_AutoExposureMinBrightness = true; P.AutoExposureMinBrightness = -1.5f;
	P.bOverride_AutoExposureMaxBrightness = true; P.AutoExposureMaxBrightness = 10.f;
	// Cheap sensors hunt: quick to stop down when the torch hits something, slow to recover.
	P.bOverride_AutoExposureSpeedUp = true; P.AutoExposureSpeedUp = 3.2f;
	P.bOverride_AutoExposureSpeedDown = true; P.AutoExposureSpeedDown = 1.1f;
	P.bOverride_AutoExposureBias = true; P.AutoExposureBias = -0.35f + S->Brightness;
	P.bOverride_MotionBlurAmount = true; P.MotionBlurAmount = 0.45f;
	P.bOverride_MotionBlurMax = true; P.MotionBlurMax = 3.f;
	P.bOverride_BloomIntensity = true; P.BloomIntensity = 0.85f;
	P.bOverride_DepthOfFieldFstop = true; P.DepthOfFieldFstop = 32.f;
}

FVector ABFCharacter::EyeLocation() const { return Camera->GetComponentLocation(); }
FVector ABFCharacter::TorchOrigin() const { return Torch->GetComponentLocation(); }
FVector ABFCharacter::TorchDirection() const { return Torch->GetForwardVector(); }

void ABFCharacter::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt; SinceHurt += Dt; AmmoShown = FMath::Max(0.f, AmmoShown - Dt); Damage01 = FMath::Max(0.f, Damage01 - Dt * 0.55f);
	if (bControl && IsAlive()) { ReadInput(Dt); }
	else { MoveAxis = FVector2D::ZeroVector; bSprint = bAim = false; }
	if (IsAlive() && SinceHurt > 9.f && Health < 35.f) { Health = FMath::Min(35.f, Health + Dt * 3.f); }
	Pistol.Tick(Dt);
	UpdateMovement(Dt); UpdateCamera(Dt); UpdateWeapon(Dt); UpdateFocus(Dt); UpdateMotes(Dt); UpdateLens(Dt);
}

void ABFCharacter::ReadInput(float Dt)
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) { return; }
	const UBFSettings* S = UBFSettings::Get();
	float MX = 0.f, MY = 0.f;
	PC->GetInputMouseDelta(MX, MY);
	const float Sens = 0.95f * S->Sensitivity * (bAim ? 0.62f : 1.f);
	auto Stick = [PC](const FKey& K) { const float V = PC->GetInputAnalogKeyState(K); return FMath::Abs(V) < 0.16f ? 0.f : FMath::Sign(V) * FMath::Square((FMath::Abs(V) - 0.16f) / 0.84f); };
	const float Inv = S->bInvertY ? -1.f : 1.f;
	float DYaw = MX * Sens + Stick(EKeys::Gamepad_RightX) * 165.f * Dt * S->Sensitivity * (bAim ? 0.5f : 1.f);
	float DPitch = (MY * Sens + Stick(EKeys::Gamepad_RightY) * 115.f * Dt * S->Sensitivity * (bAim ? 0.5f : 1.f)) * Inv;
	AimYaw += DYaw; AimPitch = FMath::Clamp(AimPitch + DPitch, -72.f, 72.f);
	MouseVX = FMath::FInterpTo(MouseVX, DYaw / FMath::Max(Dt, 0.001f), Dt, 14.f);
	MouseVY = FMath::FInterpTo(MouseVY, DPitch / FMath::Max(Dt, 0.001f), Dt, 14.f);

	MoveAxis.X = (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f) + (InCar() ? 0.f : Stick(EKeys::Gamepad_LeftY));
	MoveAxis.Y = (PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftX);
	bHandbrake = PC->IsInputKeyDown(EKeys::SpaceBar) || PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
	if (InCar())
	{
		MoveAxis.X += Stick(EKeys::Gamepad_RightTriggerAxis) - Stick(EKeys::Gamepad_LeftTriggerAxis);
		MoveAxis.X = FMath::Clamp(MoveAxis.X, -1.0, 1.0); MoveAxis.Y = FMath::Clamp(MoveAxis.Y, -1.0, 1.0); bSprint = bAim = bCrouch = false; Lean = 0.f;
		return;
	}
	if (MoveAxis.SizeSquared() > 1.f) { MoveAxis.Normalize(); }
	if (PC->WasInputKeyJustPressed(EKeys::LeftControl) || PC->WasInputKeyJustPressed(EKeys::C) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right)) { bCrouch = !bCrouch; }
	const bool bWantSprint = (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::Gamepad_LeftThumbstick)) && MoveAxis.X > 0.4f && !Pistol.IsReloading();
	if (bWantSprint) { bCrouch = false; }
	bSprint = bWantSprint && !bExhausted;
	bAim = !bSprint && (PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis) > 0.4f);
	Lean = FMath::FInterpTo(Lean, (PC->IsInputKeyDown(EKeys::X) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::Z) ? 1.f : 0.f), Dt, 7.f);
	if (PC->WasInputKeyJustPressed(EKeys::SpaceBar) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom)) { if (Stamina > 0.12f) { bCrouch = false; Jump(); Stamina -= 0.08f; } }
	if (PC->WasInputKeyJustPressed(EKeys::F) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up)) { bTorch = !bTorch; BFAssets::Play2D(this, TEXT("TorchClick"), 0.6f); }
	if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton) || PC->WasInputKeyJustPressed(EKeys::Gamepad_RightTrigger)) { if (!bSprint) { Shoot(); } }
	if (PC->WasInputKeyJustPressed(EKeys::R) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left))
	{
		AmmoShown = 4.f;
		const bool bWasEmpty = !Pistol.bChambered;
		if (Pistol.StartReload()) { BFAssets::Play2D(this, bWasEmpty ? TEXT("ReloadEmpty") : TEXT("Reload"), 0.85f); }
	}
}

void ABFCharacter::SetCar(ABFCar* NewCar)
{
	Car = NewCar;
	const bool bIn = NewCar != nullptr;
	GetCapsuleComponent()->SetCollisionEnabled(bIn ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	if (bIn) { GetCharacterMovement()->StopMovementImmediately(); GetCharacterMovement()->DisableMovement(); AttachToComponent(NewCar->SeatPoint(), FAttachmentTransformRules::SnapToTargetNotIncludingScale); AimYaw = CamYaw = NewCar->GetActorRotation().Yaw; AimPitch = CamPitch = 0.f; }
	else { DetachFromActor(FDetachmentTransformRules::KeepWorldTransform); GetCharacterMovement()->SetMovementMode(MOVE_Walking); }
	WeaponRoot->SetVisibility(!bIn, true);
	if (bIn) { bTorch = false; AddTickPrerequisiteActor(NewCar); ArmR->SetVisibility(true); ArmL->SetVisibility(true); }
}

void ABFCharacter::Jolt(float K)
{
	ShockZ.Kick(-30.f * K); ShockPitch.Kick(Rng.Range(-30.f, 30.f) * K); ShockRoll.Kick(Rng.Range(-34.f, 34.f) * K); ShockYaw.Kick(Rng.Range(-20.f, 20.f) * K);
}

void ABFCharacter::UpdateMovement(float Dt)
{
	if (ABFCar* C = Car.Get())
	{
		// The body turns with the car; the mouse only looks around the cabin.
		const float D = C->TakeYawDelta(); AimYaw += D; CamYaw += D;
		const float CarYaw = float(C->GetActorRotation().Yaw), Off = FMath::Clamp(FMath::FindDeltaAngleDegrees(CarYaw, AimYaw), -105.f, 105.f);
		AimYaw = CarYaw + Off * FMath::Exp(-Dt * (FMath::Abs(MouseVX) < 2.f ? 0.8f : 0.f)); StrideSpeed = 0.f;
		SetActorRelativeRotation(FRotator(0.f, FMath::FindDeltaAngleDegrees(CarYaw, CamYaw), 0.f));
		if (Breath) { Breath->SetVolumeMultiplier(0.8f); }
		return;
	}
	const float Speed2D = float(GetVelocity().Size2D());
	const bool bWet = Forest.IsValid() && Forest->IsWet(GetActorLocation());
	if (bSprint && Speed2D > 220.f) { Stamina -= Dt * 0.115f; } else { Stamina += Dt * (Speed2D < 20.f ? 0.13f : 0.075f); }
	Stamina = FMath::Clamp(Stamina, 0.f, 1.f);
	if (Stamina <= 0.f) { bExhausted = true; } else if (Stamina > 0.3f) { bExhausted = false; }
	float Max = bSprint ? BodySprintSpeed : (bCrouch ? BodyCrouchSpeed : (bAim ? BodyAimSpeed : BodyWalkSpeed));
	if (bWet) { Max *= 0.72f; }
	if (Health < 35.f) { Max *= 0.88f; }
	if (MoveAxis.X < 0.f) { Max *= 0.78f; }
	GetCharacterMovement()->MaxWalkSpeed = Max;
	if (!MoveAxis.IsNearlyZero())
	{
		const FRotator Yaw(0.f, AimYaw, 0.f);
		AddMovementInput(Yaw.RotateVector(FVector(MoveAxis.X, MoveAxis.Y, 0.f)), 1.f);
	}
	SetActorRotation(FRotator(0.f, CamYaw, 0.f));

	// Footfalls come from distance walked, so sound, camera shock and stride always agree.
	StrideSpeed = FMath::FInterpTo(StrideSpeed, GetCharacterMovement()->IsMovingOnGround() ? Speed2D : 0.f, Dt, 9.f);
	const float Stride = FMath::GetMappedRangeValueClamped(FVector2D(100.f, 460.f), FVector2D(58.f, 118.f), StrideSpeed);
	StepPhase += StrideSpeed * Dt / Stride;
	const int32 StepIndex = FMath::FloorToInt(StepPhase);
	if (StepIndex != LastStep && StrideSpeed > 25.f) { LastStep = StepIndex; Footstep(bSprint); }
	if (Breath) { Breath->SetVolumeMultiplier(FMath::Lerp(1.1f, 0.22f, Stamina) * (IsAlive() ? 1.f : 0.f)); Breath->SetPitchMultiplier(FMath::Lerp(1.22f, 0.9f, Stamina)); }
	if (Heart) { Heart->SetVolumeMultiplier(FMath::GetMappedRangeValueClamped(FVector2D(20.f, 60.f), FVector2D(0.9f, 0.01f), Health)); }
}

void ABFCharacter::Footstep(bool bHeavy)
{
	const bool bWet = Forest.IsValid() && Forest->IsWet(GetActorLocation());
	FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFStep), false, this);
	const FVector A = GetActorLocation();
	bool bWood = false;
	if (GetWorld()->LineTraceSingleByChannel(Hit, A, A - FVector(0.f, 0.f, 130.f), ECC_Visibility, Q) && Hit.GetActor()) { bWood = Hit.GetActor()->ActorHasTag(TEXT("Wood")); }
	const float K = bHeavy ? 1.f : (bCrouch ? 0.28f : 0.55f);
	BFAssets::Play2D(this, bWood ? TEXT("StepWood") : (bWet ? TEXT("StepMud") : TEXT("StepForest")), 0.25f + 0.55f * K, Rng.Range(0.93f, 1.07f), 5);
	const float Side = (LastStep & 1) ? 1.f : -1.f;
	ShockZ.Kick(-34.f * K); ShockPitch.Kick(-26.f * K + Rng.Range(-5.f, 5.f)); ShockRoll.Kick(Side * 24.f * K + Rng.Range(-6.f, 6.f)); ShockYaw.Kick(Side * -11.f * K);
	if (Game.IsValid()) { Game->ReportNoise(GetActorLocation(), bHeavy ? 0.55f : (bCrouch ? 0.08f : 0.24f), bHeavy ? 2600.f : (bCrouch ? 500.f : 1300.f)); }
}

void ABFCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	ShockZ.Kick(-110.f); ShockPitch.Kick(-95.f); ShockRoll.Kick(Rng.Range(-40.f, 40.f));
	Footstep(true);
}

void ABFCharacter::UpdateCamera(float Dt)
{
	const float Shake = UBFSettings::Get()->CameraShake;
	// The torso turns to face the aim: quick when the gun is far off-axis, lazy near the centre.
	const float YawErr = FMath::FindDeltaAngleDegrees(CamYaw, AimYaw);
	CamYaw += YawErr * (1.f - FMath::Exp(-Dt * (4.2f + FMath::Abs(YawErr) * 0.20f + (bAim ? 5.f : 0.f))));
	const float Left = FMath::FindDeltaAngleDegrees(CamYaw, AimYaw);
	if (FMath::Abs(Left) > 32.f) { CamYaw = AimYaw - FMath::Sign(Left) * 32.f; }
	// A chest camera cannot nod like a head. It follows only part of the pitch.
	CamPitch = FMath::FInterpTo(CamPitch, AimPitch * (bAim ? 0.94f : 0.80f), Dt, bAim ? 11.f : 7.f);

	const float Run = FMath::Clamp(StrideSpeed / 460.f, 0.f, 1.f), Walk = FMath::Clamp(StrideSpeed / 200.f, 0.f, 1.f), Ph = StepPhase * UE_PI;
	const float SZ = ShockZ.Step(0.f, Dt), SP = ShockPitch.Step(0.f, Dt), SR = ShockRoll.Step(0.f, Dt), SY = ShockYaw.Step(0.f, Dt);
	const float BreathRate = FMath::Lerp(2.7f, 1.35f, Stamina), BreathAmp = FMath::Lerp(1.f, 0.28f, Stamina), Br = FMath::Sin(Clock * BreathRate);
	const float N1 = BFCore::Noise1(Clock * 0.55f, 1), N2 = BFCore::Noise1(Clock * 0.62f, 2), N3 = BFCore::Noise1(Clock * 0.47f, 3), J1 = BFCore::Noise1(Clock * 9.5f, 4), J2 = BFCore::Noise1(Clock * 10.5f, 5);
	FVector Off(0.6f * Br * BreathAmp, FMath::Sin(Ph) * (1.0f * Walk + 2.4f * Run), FMath::Abs(FMath::Sin(Ph)) * (1.3f * Walk + 3.4f * Run) + SZ * 0.16f + 0.35f * Br * BreathAmp);
	FRotator Rot(0.55f * N1 + 0.5f * Br * BreathAmp + SP * 0.10f + J1 * (0.10f + 0.55f * Run), 0.5f * N2 + FMath::Sin(Ph) * (0.35f * Walk + 1.5f * Run) + SY * 0.10f + J2 * 0.45f * Run, 0.45f * N3 + FMath::Sin(Ph) * (0.45f * Walk + 1.7f * Run) + SR * 0.10f - FMath::Clamp(MouseVX * 0.006f, -2.2f, 2.2f));
	Off *= Shake; Rot *= Shake;
	float Height = bCrouch ? -8.f : 46.f;
	if (!IsAlive())
	{
		// Falls with the body, then lies still. The recording carries on.
		DeathT = FMath::Min(1.f, DeathT + Dt * 1.15f);
		const float F = DeathT * DeathT, Bounce = DeathT >= 1.f ? 0.f : FMath::Sin(FMath::Max(0.f, DeathT - 0.8f) * 15.f) * 2.5f;
		Height = FMath::Lerp(Height, -78.f + Bounce, F); Rot += FRotator(FMath::Lerp(0.f, 16.f, F), FMath::Lerp(0.f, 24.f, F), FMath::Lerp(0.f, 78.f, F));
	}
	const FVector Cur = ChestMount->GetRelativeLocation();
	ChestMount->SetRelativeLocation(FVector(10.f, FMath::FInterpTo(Cur.Y, Lean * 24.f, Dt, 9.f), IsAlive() ? FMath::FInterpTo(Cur.Z, Height, Dt, 7.f) : Height));
	Camera->SetRelativeLocationAndRotation(Off, FRotator(CamPitch, 0.f, Lean * 9.f) + Rot);
	AimBlend = FMath::FInterpTo(AimBlend, bAim && !Pistol.IsReloading() ? 1.f : 0.f, Dt, 8.5f);
	Camera->SetFieldOfView(BFAssets::LensFov(FMath::Lerp(BodyCamFov, BodyCamAimFov, AimBlend), UBFSettings::Get()->LensEffect));
}

void ABFCharacter::UpdateWeapon(float Dt)
{
	// Barrel close to a wall or trunk: pull the gun back and up instead of clipping through.
	FHitResult Wall; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFWall), false, this);
	const FRotator AimRot(AimPitch, AimYaw, 0.f); const FVector Eye = ChestMount->GetComponentLocation(), Fwd = AimRot.Vector();
	const bool bWall = GetWorld()->LineTraceSingleByChannel(Wall, Eye, Eye + Fwd * 82.f, ECC_Visibility, Q);
	WallBlend = FMath::FInterpTo(WallBlend, bWall ? 1.f - Wall.Distance / 82.f : 0.f, Dt, 10.f);
	const bool bLower = bSprint || !IsAlive();
	LowerBlend = FMath::FInterpTo(LowerBlend, bLower ? 1.f : 0.f, Dt, bLower ? 7.f : 9.f);

	const float RB = RecoilBack.Step(0.f, Dt), RP = RecoilPitch.Step(0.f, Dt), RR = RecoilRoll.Step(0.f, Dt);
	const float SwY = SwayYaw.Step(-FMath::Clamp(MouseVX * 0.018f, -7.f, 7.f), Dt), SwP = SwayPitch.Step(-FMath::Clamp(MouseVY * 0.016f, -6.f, 6.f), Dt);
	const float Steady = FMath::Lerp(1.f, 0.32f, AimBlend) * FMath::Lerp(2.1f, 1.f, Stamina) * (Health < 35.f ? 1.6f : 1.f), Ph = StepPhase * UE_PI, Walk = FMath::Clamp(StrideSpeed / 200.f, 0.f, 1.6f);
	const float NX = BFCore::Noise1(Clock * 0.8f, 11) * 0.75f + BFCore::Noise1(Clock * 6.f, 12) * 0.13f, NY = BFCore::Noise1(Clock * 0.74f, 13) * 0.65f + BFCore::Noise1(Clock * 6.7f, 14) * 0.13f;

	FVector Pos = FMath::Lerp(PistolHipPos, PistolAimPos, AimBlend);
	Pos = FMath::Lerp(Pos, PistolLowPos, LowerBlend);
	FRotator Rot(NY * Steady + SwP, NX * Steady + SwY, SwY * 0.8f + FMath::Lerp(-3.f, 0.f, AimBlend));
	Pos += FVector(0.f, FMath::Sin(Ph) * 0.9f * Walk, -FMath::Abs(FMath::Cos(Ph)) * 0.9f * Walk) * FMath::Lerp(1.f, 0.35f, AimBlend);
	Rot += FRotator(FMath::Cos(Ph * 2.f) * 0.5f * Walk, FMath::Sin(Ph) * 0.8f * Walk, FMath::Sin(Ph) * 0.9f * Walk) * FMath::Lerp(1.f, 0.3f, AimBlend);
	Rot += FRotator(-36.f, -24.f, 10.f) * LowerBlend + FRotator(44.f, -6.f, 0.f) * WallBlend; Pos += FVector(-17.f, 0.f, -4.f) * WallBlend;

	// Reload: tilt the gun in, left hand drops the magazine, returns with a fresh one, racks the slide if it was empty.
	const float A = Pistol.ReloadAlpha(); const bool bRel = Pistol.IsReloading();
	const float In = bRel ? BFCore::Smooth01(A / 0.14f) * (1.f - BFCore::Smooth01((A - 0.84f) / 0.16f)) : 0.f;
	Pos += FVector(-9.f, -1.5f, 1.5f) * In; Rot += FRotator(19.f, 9.f, 27.f) * In;
	FVector Hand = FVector::ZeroVector; FRotator HandRot = FRotator::ZeroRotator; FVector Mag = FVector::ZeroVector; bool bMagVisible = true;
	if (bRel)
	{
		const float Down = BFCore::Smooth01((A - 0.08f) / 0.16f) * (1.f - BFCore::Smooth01((A - 0.36f) / 0.21f));
		Hand = FVector(-12.f, -7.f, -34.f) * Down; HandRot = FRotator(-24.f, 0.f, -18.f) * Down;
		if (A < 0.33f) { const float D = BFCore::Smooth01((A - 0.10f) / 0.14f); Mag = FVector(-6.f, 0.f, -24.f) * D + FVector(0.f, 0.f, -60.f) * D * D; bMagVisible = D < 0.98f; }
		else { const float U = 1.f - BFCore::Smooth01((A - 0.40f) / 0.18f); Mag = FVector(-6.f, 0.f, -26.f) * U; }
		if (Pistol.ReloadTotal > 2.3f && A > 0.68f) { const float R = FMath::Sin(FMath::Clamp((A - 0.68f) / 0.18f, 0.f, 1.f) * UE_PI); Hand = FVector(-4.f, -1.f, 9.f) * R; SlideBack = FMath::Max(SlideBack, R * 3.6f); }
	}
	if (!IsAlive()) { Pos += FVector(8.f, 10.f, -14.f) * DeathT; Rot += FRotator(-30.f, 30.f, 60.f) * DeathT; }
	Pos += FVector(-RB, 0.f, RB * 0.22f); Rot += FRotator(RP, RR * 0.35f, RR);

	// The gun hangs off the chest mount but points where you aim, not where the camera looks.
	const FRotator Local(FMath::Lerp(AimPitch, CamPitch, 0.f), FMath::FindDeltaAngleDegrees(CamYaw, AimYaw), 0.f);
	const FQuat LQ = Local.Quaternion();
	const FQuat CQ = FRotator(FMath::Lerp(AimPitch, CamPitch, AimBlend), FMath::FindDeltaAngleDegrees(CamYaw, AimYaw) * (1.f - 0.35f * AimBlend), 0.f).Quaternion();
	WeaponRoot->SetRelativeLocationAndRotation(CQ.RotateVector(Pos), LQ * Rot.Quaternion());
	SlideBack = Pistol.SlideLocked() && !bRel ? 3.6f : FMath::FInterpConstantTo(SlideBack, 0.f, Dt, 95.f);
	Slide->SetRelativeLocation(FVector(-SlideBack, 0.f, 0.f)); Barrel->SetRelativeRotation(FRotator(SlideBack > 0.4f ? 1.6f : 0.f, 0.f, 0.f));
	TriggerPull = FMath::FInterpTo(TriggerPull, 0.f, Dt, 16.f); Trigger->SetRelativeLocation(FVector(-0.35f * TriggerPull, 0.f, 0.f));
	if (const ABFCar* C = Car.Get()) { const FTransform R = C->WheelGrip(true), L = C->WheelGrip(false); ArmR->SetWorldLocationAndRotation(R.GetLocation(), R.GetRotation()); ArmL->SetWorldLocationAndRotation(L.GetLocation(), L.GetRotation()); }
	else { LeftHand->SetRelativeLocationAndRotation(Hand, HandRot); }
	Magazine->SetRelativeLocation(Mag); Magazine->SetVisibility(bMagVisible && !InCar());

	FlashLeft = FMath::Max(0.f, FlashLeft - Dt); Flash->SetIntensity(FlashLeft > 0.f ? 5200.f * FlashLeft / 0.045f : 0.f);
	// Contacts rattle when the bog is fully awake.
	const float Threat = Game.IsValid() ? Game->GetThreat() : 0.f;
	bTorchBlink = Threat > 0.55f && BFCore::Noise1(Clock * 2.3f, 41) > 0.93f - 0.05f * Threat && BFCore::Noise1(Clock * 31.f, 42) > 0.f;
	if (FlickerLeft > 0.f) { FlickerLeft -= Dt; bTorchBlink = bTorchBlink || BFCore::Noise1(Clock * 27.f, 43) > 0.05f; }
	const bool bOn = TorchOn() && !InCar(); Torch->SetVisibility(bOn); TorchSpill->SetVisibility(bOn); HandFill->SetVisibility(bOn); Lens->SetVisibility(bOn);
}

void ABFCharacter::Shoot()
{
	AmmoShown = 2.2f; TriggerPull = 1.f;
	const BFCore::EFire R = Pistol.Fire();
	if (R == BFCore::EFire::Empty) { BFAssets::Play2D(this, TEXT("DryFire"), 0.7f); AmmoShown = 4.f; return; }
	if (R != BFCore::EFire::Fired) { return; }
	BFAssets::Play2D(this, TEXT("Shot"), 1.f, Rng.Range(0.97f, 1.03f), 3);
	const float K = bAim ? 0.8f : 1.f;
	RecoilBack.Kick(128.f * K); RecoilPitch.Kick((235.f + Rng.Range(-25.f, 25.f)) * K); RecoilRoll.Kick(Rng.Range(-75.f, 95.f) * K);
	AimPitch = FMath::Clamp(AimPitch + Rng.Range(0.35f, 0.7f) * K, -72.f, 72.f); AimYaw += Rng.Range(-0.28f, 0.34f) * K;
	ShockPitch.Kick(46.f); ShockRoll.Kick(Rng.Range(-38.f, 38.f)); ShockYaw.Kick(Rng.Range(-28.f, 28.f)); ShockZ.Kick(12.f);
	SlideBack = 3.6f; FlashLeft = 0.045f; ShotShock = 1.f; FlashRow = FMath::FRandRange(-0.25f, 0.65f);
	const FTransform W = WeaponRoot->GetComponentTransform();
	const FVector Muzzle = W.TransformPosition(FVector(16.f, 0.f, 4.4f)), Dir = W.GetUnitAxis(EAxis::X);
	if (Game.IsValid()) { Game->FireBullet(this, Muzzle, Dir); Game->ReportNoise(GetActorLocation(), 1.f, 7500.f); Game->EjectCasing(W.TransformPosition(FVector(5.f, 1.5f, 4.8f)), W.GetUnitAxis(EAxis::Y) * Rng.Range(150.f, 230.f) + W.GetUnitAxis(EAxis::Z) * Rng.Range(110.f, 170.f) - W.GetUnitAxis(EAxis::X) * Rng.Range(10.f, 60.f) + GetVelocity()); }
}

void ABFCharacter::UpdateFocus(float Dt)
{
	ABFInteractable* Best = nullptr; float BestScore = 0.f;
	if (bControl && IsAlive() && !InCar())
	{
		const FVector Eye = EyeLocation(), Look = FRotator(AimPitch, AimYaw, 0.f).Vector();
		for (TActorIterator<ABFInteractable> It(GetWorld()); It; ++It)
		{
			if (!It->CanUse()) { continue; }
			const FVector To = It->FocusPoint() - Eye; const float D = float(To.Size());
			if (D > It->UseRadius) { continue; }
			const float Facing = float(To.GetSafeNormal() | Look), Score = Facing + (1.f - D / It->UseRadius) * 0.3f;
			if (Facing > 0.55f && Score > BestScore) { BestScore = Score; Best = *It; }
		}
	}
	if (Focus.Get() != Best) { Focus = Best; HoldAlpha = 0.f; }
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const bool bHeld = Best && PC && (PC->IsInputKeyDown(EKeys::E) || PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Top));
	HoldAlpha = bHeld ? HoldAlpha + Dt / FMath::Max(Best->HoldTime, 0.01f) : 0.f;
	if (HoldAlpha >= 1.f) { HoldAlpha = 0.f; Best->Use(this); }
}

void ABFCharacter::UpdateMotes(float Dt)
{
	if (MotePos.Num() == 0) { return; }
	TArray<FTransform> T; T.Reserve(MotePos.Num());
	const FVector C = EyeLocation();
	for (int32 i = 0; i < MotePos.Num(); ++i)
	{
		// Fine drizzle and midges drifting through the beam, wrapped around the player.
		FVector& P = MotePos[i]; const float S = MoteSeed[i]; const bool bMidge = i % 9 == 0;
		P += (bMidge ? FVector(BFCore::Noise1(Clock * 2.f + S, 21), BFCore::Noise1(Clock * 2.f + S, 22), BFCore::Noise1(Clock * 2.f + S, 23)) * 90.f : FVector(14.f + 8.f * BFCore::Noise1(Clock * 0.4f + S, 24), 7.f, -24.f - 14.f * FMath::Frac(S))) * Dt;
		for (int32 A = 0; A < 3; ++A) { const double H = A == 2 ? 260.0 : 450.0; if (P[A] - C[A] > H) { P[A] -= 2.0 * H; } else if (P[A] - C[A] < -H) { P[A] += 2.0 * H; } }
		T.Add(FTransform(FRotator::ZeroRotator, P, FVector(bMidge ? 1.5f : 0.45f + 0.5f * FMath::Frac(S * 7.f))));
	}
	Motes->BatchUpdateInstancesTransforms(0, T, true, true, true);
}

void ABFCharacter::UpdateLens(float Dt)
{
	ShotShock = FMath::Max(0.f, ShotShock - Dt * 6.f);
	// How fast the picture is moving. The lens shader leans it like a rolling shutter, the codec shader loses quality.
	const FRotator View = Camera->GetComponentRotation(); const FVector Eye = Camera->GetComponentLocation();
	const float Step = FMath::Max(Dt, 0.004f), Fov = FMath::Max(Camera->FieldOfView, 30.f), Moved = FVector::Dist(Eye, LastEye);
	const bool bCut = Moved > 400.f; // moved by the game, not by walking or driving
	const float YawRate = bCut ? 0.f : FMath::FindDeltaAngleDegrees(LastView.Yaw, View.Yaw) / Step, PitchRate = bCut ? 0.f : FMath::FindDeltaAngleDegrees(LastView.Pitch, View.Pitch) / Step;
	LastView = View; LastEye = Eye;
	constexpr float ReadOut = 0.022f; // seconds from the first row of the sensor to the last
	ShearX = FMath::FInterpTo(ShearX, FMath::Clamp(YawRate * ReadOut / Fov, -0.07f, 0.07f), Dt, 30.f);
	ShearY = FMath::FInterpTo(ShearY, FMath::Clamp(-PitchRate * ReadOut / (Fov * 0.5625f), -0.07f, 0.07f), Dt, 30.f);
	Motion = FMath::FInterpTo(Motion, bCut ? 0.f : FMath::Min(1.f, (FMath::Abs(YawRate) + FMath::Abs(PitchRate)) / 140.f + Moved / Step / 900.f), Dt, 14.f);

	const float Strength = UBFSettings::Get()->LensEffect, Glitch = FMath::Max(ShotShock * 0.35f, Damage01 * Damage01);
	if (LensMat)
	{
		LensMat->SetScalarParameterValue(TEXT("Strength"), Strength);
		LensMat->SetScalarParameterValue(TEXT("Damage"), Damage01);
		LensMat->SetScalarParameterValue(TEXT("Glitch"), Glitch);
		LensMat->SetScalarParameterValue(TEXT("LowHealth"), FMath::GetMappedRangeValueClamped(FVector2D(10.f, 45.f), FVector2D(1.f, 0.f), Health));
		LensMat->SetScalarParameterValue(TEXT("ShearX"), ShearX);
		LensMat->SetScalarParameterValue(TEXT("ShearY"), ShearY);
		LensMat->SetScalarParameterValue(TEXT("Flash"), FMath::Clamp(FlashLeft / 0.03f, 0.f, 1.f));
		LensMat->SetScalarParameterValue(TEXT("Row"), FlashRow);
	}
	if (CodecMat)
	{
		CodecMat->SetScalarParameterValue(TEXT("Strength"), Strength);
		CodecMat->SetScalarParameterValue(TEXT("Motion"), Motion);
		CodecMat->SetScalarParameterValue(TEXT("Glitch"), Glitch);
	}
}

void ABFCharacter::Hurt(float Amount, const FVector& From)
{
	if (!IsAlive()) { return; }
	Health = FMath::Max(0.f, Health - Amount); SinceHurt = 0.f; Damage01 = 1.f;
	const FVector Local = GetActorTransform().InverseTransformPosition(From);
	ShockRoll.Kick(Local.Y > 0.f ? -230.f : 230.f); ShockPitch.Kick(150.f); ShockYaw.Kick(Local.Y > 0.f ? -170.f : 170.f); ShockZ.Kick(-60.f);
	BFAssets::Play2D(this, TEXT("PlayerHurt"), 0.9f, 1.f, 3); BFAssets::Play2D(this, TEXT("ClothHit"), 0.8f);
	if (!IsAlive()) { bControl = false; GetCharacterMovement()->DisableMovement(); BFAssets::Play2D(this, TEXT("BodyFall"), 0.9f); if (Game.IsValid()) { Game->PlayerDied(); } }
}

bool ABFCharacter::GiveAmmo(int32 Rounds) { constexpr int32 Most = BFCore::FPistol::MaxReserve; if (Pistol.Reserve >= Most) { return false; } Pistol.Reserve = FMath::Min(Most, Pistol.Reserve + Rounds); AmmoShown = 4.f; return true; }
bool ABFCharacter::GiveHealth(float Amount) { if (Health >= 99.f || !IsAlive()) { return false; } Health = FMath::Min(100.f, Health + Amount); return true; }
