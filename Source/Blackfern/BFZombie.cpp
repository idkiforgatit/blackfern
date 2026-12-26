#include "BFZombie.h"
#include "Animation/AnimSequence.h"
#include "BFAssets.h"
#include "BFCharacter.h"
#include "BFForest.h"
#include "BFGameMode.h"
#include "BFZombieAnim.h"
#include "Blackfern.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

using namespace BFCore;

namespace
{
	const TCHAR* MiredClipNames[] = {TEXT("Idle"), TEXT("Walk"), TEXT("Charge"), TEXT("Attack"), TEXT("Stagger"), TEXT("Death"), TEXT("Rise")};
	/** Ground speed of each walk and charge loop in cm/s, measured from the motion capture (SourceArt/tools/anim_z.py). */
	const float MiredWalkSpeeds[] = {50.f, 73.f, 67.f}, MiredChargeSpeeds[] = {99.f, 74.f, 64.f};
	struct FMiredLimb { const TCHAR* A; const TCHAR* B; float R; EZone Zone; };
	const FMiredLimb MiredLimbs[] = {
		{TEXT("spine_01"), TEXT("neck_01"), 16.f, EZone::Torso}, {TEXT("pelvis"), TEXT("spine_02"), 15.f, EZone::Torso},
		{TEXT("upperarm_l"), TEXT("lowerarm_l"), 6.5f, EZone::Limb}, {TEXT("lowerarm_l"), TEXT("hand_l"), 5.5f, EZone::Limb}, {TEXT("upperarm_r"), TEXT("lowerarm_r"), 6.5f, EZone::Limb}, {TEXT("lowerarm_r"), TEXT("hand_r"), 5.5f, EZone::Limb},
		{TEXT("thigh_l"), TEXT("calf_l"), 9.f, EZone::Limb}, {TEXT("calf_l"), TEXT("foot_l"), 7.f, EZone::Limb}, {TEXT("thigh_r"), TEXT("calf_r"), 9.f, EZone::Limb}, {TEXT("calf_r"), TEXT("foot_r"), 7.f, EZone::Limb}};
	FV3 ToFV3(const FVector& V) { return {float(V.X), float(V.Y), float(V.Z)}; }
}

ABFZombie::ABFZombie()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	GetCapsuleComponent()->InitCapsuleSize(27.f, 88.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -88.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bRunPhysicsWithNoController = true; M->bOrientRotationToMovement = false; M->MaxAcceleration = 420.f; M->BrakingDecelerationWalking = 500.f; M->MaxStepHeight = 45.f; M->SetWalkableFloorAngle(55.f); M->bUseRVOAvoidance = true; M->AvoidanceConsiderationRadius = 130.f;
	bUseControllerRotationYaw = false;
}

void ABFZombie::BeginPlay()
{
	Super::BeginPlay();
	Forest = ABFForest::Find(GetWorld());
	Game = GetWorld()->GetAuthGameMode<ABFGameMode>();
	Unique = FMath::FRandRange(0.9f, 1.12f); WanderYaw = FMath::FRandRange(0.f, 360.f); VoiceTimer = FMath::FRandRange(1.f, 7.f);
}

void ABFZombie::Setup(int32 InVariant, bool bDormant)
{
	Variant = FMath::Clamp(InVariant, 0, 2);
	const FString Name = FString::Printf(TEXT("SK_Mired_%c"), TCHAR(TEXT('A') + Variant));
	WalkClipSpeed = MiredWalkSpeeds[Variant]; ChargeClipSpeed = MiredChargeSpeeds[Variant];
	if (USkeletalMesh* M = BFAssets::Load<USkeletalMesh>(TEXT("Mired"), Name)) { GetMesh()->SetSkeletalMesh(M); }
	else { UE_LOG(LogBlackfern, Error, TEXT("Missing %s. Run Content/Python/build_blackfern.py."), *Name); }
	for (const TCHAR* C : MiredClipNames)
	{
		if (UAnimSequence* S = BFAssets::Load<UAnimSequence>(TEXT("Mired"), FString::Printf(TEXT("A_Mired_%c_%s"), TCHAR(TEXT('A') + Variant), C))) { Clips.Add(FName(C), S); }
	}
	GetMesh()->SetAnimInstanceClass(UBFZombieAnim::StaticClass());
	bCustomAnim = Cast<UBFZombieAnim>(GetMesh()->GetAnimInstance()) != nullptr;
	SetActorScale3D(FVector(FMath::FRandRange(0.96f, 1.05f)));
	if (bDormant)
	{
		Brain.Set(EMood::Dormant);
		GetMesh()->SetVisibility(false); GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
	Animate();
}

void ABFZombie::PlayClip(const TCHAR* Clip, bool bLoop, float Fade, float Rate)
{
	const TObjectPtr<UAnimSequence>* S = Clips.Find(FName(Clip));
	if (!S || !*S) { return; }
	if (UBFZombieAnim* A = Cast<UBFZombieAnim>(GetMesh()->GetAnimInstance())) { A->Play(*S, bLoop, Fade, Rate, bLoop ? FMath::FRandRange(0.f, 0.8f) : 0.f); }
	else { GetMesh()->PlayAnimation(*S, bLoop); GetMesh()->SetPlayRate(Rate); }
}

void ABFZombie::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Brain.Alive())
	{
		DeadTime += Dt;
		if (bRagdoll && DeadTime > 9.f) { GetMesh()->PutAllRigidBodiesToSleep(); }
		if (DeadTime > 75.f && !WasRecentlyRendered(1.f)) { Destroy(); }
		return;
	}
	SenseTimer -= Dt;
	if (SenseTimer <= 0.f) { SenseTimer = FMath::FRandRange(0.12f, 0.2f); Sense(Dt); }
	const EMood Before = Brain.Mood;
	const bool bHit = Brain.Tick(Senses, Dt);
	Senses.HeardLoudness = 0.f;
	if (bHit)
	{
		if (ABFCharacter* P = Cast<ABFCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			const FVector To = (P->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			if ((To | GetActorForwardVector()) > 0.35f) { P->Hurt(FMath::FRandRange(13.f, 19.f), GetActorLocation()); }
		}
	}
	if (Before == EMood::Dormant && Brain.Mood == EMood::Rising)
	{
		GetMesh()->SetVisibility(true); GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		BFAssets::PlayAt(this, TEXT("MudRise"), GetActorLocation(), 1.f, Unique, 3500.f);
	}
	if (Before != EMood::Chase && Brain.Mood == EMood::Chase && Before != EMood::Attack && Before != EMood::Stagger) { BFAssets::PlayAt(this, TEXT("MiredAlert"), GetActorLocation(), 1.f, Unique, 5500.f, 3); VoiceTimer = 3.f; }
	Move(Dt);
	Animate();
	VoiceTimer -= Dt;
	if (VoiceTimer <= 0.f && Brain.Awake())
	{
		const bool bAngry = Brain.Mood == EMood::Chase;
		BFAssets::PlayAt(this, bAngry ? TEXT("MiredSnarl") : TEXT("MiredMoan"), GetActorLocation(), bAngry ? 0.95f : 0.7f, Unique, bAngry ? 4000.f : 2600.f, 4);
		VoiceTimer = bAngry ? FMath::FRandRange(1.8f, 4.2f) : FMath::FRandRange(5.f, 12.f);
	}
}

void ABFZombie::Sense(float)
{
	const ABFCharacter* P = Cast<ABFCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P) { return; }
	const FVector Head = GetActorLocation() + FVector(0.f, 0.f, 62.f), Eye = P->EyeLocation();
	Senses.Dist = float(FVector::Dist(GetActorLocation(), P->GetActorLocation())) / 100.f; // the brain thinks in metres
	Senses.bPlayerAlive = P->IsAlive();
	FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFSee), false, this); Q.AddIgnoredActor(P);
	const bool bClear = Senses.Dist < 45.f && !GetWorld()->LineTraceSingleByChannel(Hit, Head, Eye, ECC_Visibility, Q);
	const float Facing = float((Eye - Head).GetSafeNormal() | GetActorForwardVector());
	// Night eyes are poor: they see you close up, or from far away once your light is on.
	const float Range = (P->TorchOn() ? 22.f : 9.f) * (Brain.Mood == EMood::Chase ? 1.5f : 1.f);
	Senses.bSeesPlayer = bClear && (Senses.Dist < 3.f || (Senses.Dist < Range && Facing > (Brain.Mood == EMood::Chase ? -0.3f : 0.15f)));
	const FVector Beam = Head - P->TorchOrigin();
	Senses.bLitByTorch = bClear && P->TorchOn() && float(Beam.GetSafeNormal() | P->TorchDirection()) > 0.965f;
}

void ABFZombie::Hear(const FVector& Where, float Loudness, float Radius)
{
	const float D = float(FVector::Dist(Where, GetActorLocation()));
	if (D < Radius && Brain.Alive()) { Senses.HeardLoudness = FMath::Max(Senses.HeardLoudness, Loudness * (1.f - 0.6f * D / Radius)); }
}

void ABFZombie::Move(float Dt)
{
	const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Threat = Game.IsValid() ? Game->GetThreat() : 0.f;
	GetCharacterMovement()->MaxWalkSpeed = FMath::Max(1.f, Brain.Speed(Threat) * 100.f * Unique * (Forest.IsValid() && Forest->IsWet(GetActorLocation()) ? 0.85f : 1.f));
	FVector Want = FVector::ZeroVector;
	if (P && (Brain.Mood == EMood::Chase || Brain.Mood == EMood::Investigate))
	{
		const FVector To = (P->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (Senses.bSeesPlayer && Senses.Dist < 6.f) { Want = To; }
		else if (!Forest.IsValid() || !Forest->FlowDirection(GetActorLocation(), Want)) { Want = To; }
	}
	else if (Brain.Mood == EMood::Wander)
	{
		WanderTimer -= Dt;
		const FVector Ahead = GetActorLocation() + FRotator(0.f, WanderYaw, 0.f).Vector() * 230.f;
		if (WanderTimer <= 0.f || (Forest.IsValid() && Forest->IsBlocked(Ahead))) { WanderTimer = FMath::FRandRange(3.f, 8.f); WanderYaw += FMath::FRandRange(-120.f, 120.f); }
		else { Want = FRotator(0.f, WanderYaw, 0.f).Vector(); }
	}
	Smooth = FMath::VInterpTo(Smooth, Want, Dt, 3.5f);
	if (Brain.Moving() && !Smooth.IsNearlyZero(0.05)) { AddMovementInput(Smooth.GetSafeNormal(), 1.f); }
	FVector Face = Smooth;
	if (P && (Brain.Mood == EMood::Attack || Brain.Mood == EMood::Rising) && !(Brain.Mood == EMood::Attack && Brain.T > 0.4f)) { Face = (P->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(); }
	if (!Face.IsNearlyZero(0.05)) { SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Face.Rotation().Yaw, 0.f), Dt, Brain.Mood == EMood::Attack ? 8.f : 4.f)); }
	// lunge
	if (Brain.Mood == EMood::Attack && Brain.T > 0.25f && Brain.T < 0.55f && Senses.Dist > 0.9f) { GetCharacterMovement()->MaxWalkSpeed = 210.f; AddMovementInput(GetActorForwardVector(), 1.f); }

	const float Speed = float(GetVelocity().Size2D());
	StepTimer += Speed * Dt;
	if (StepTimer > 66.f) { StepTimer = 0.f; BFAssets::PlayAt(this, Forest.IsValid() && Forest->IsWet(GetActorLocation()) ? TEXT("StepMud") : TEXT("StepForest"), GetActorLocation() - FVector(0.f, 0.f, 85.f), 0.55f, Unique * 0.9f, 1700.f, 5); }
}

void ABFZombie::Animate()
{
	const float Speed = float(GetVelocity().Size2D());
	const float RiseA = FMath::Clamp(Brain.T / FBrain::RiseLen, 0.f, 1.f);
	if (Brain.Mood == EMood::Rising) { GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -88.f - 118.f * (1.f - Smooth01(RiseA * 1.35f)))); }
	if (Brain.Mood != Shown)
	{
		if (Shown == EMood::Rising) { GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -88.f)); }
		Shown = Brain.Mood;
		switch (Shown)
		{
		case EMood::Rising: PlayClip(TEXT("Rise"), false, 0.01f, 1.f); break;
		case EMood::Wander: case EMood::Investigate: PlayClip(TEXT("Walk"), true, 0.35f, 1.f); break;
		case EMood::Chase: PlayClip(TEXT("Charge"), true, 0.28f, 1.f); break;
		case EMood::Attack: PlayClip(TEXT("Attack"), false, 0.14f, 1.f); BFAssets::PlayAt(this, TEXT("MiredAttack"), GetActorLocation(), 1.f, Unique, 3000.f, 3); break;
		case EMood::Stagger: PlayClip(TEXT("Stagger"), false, 0.07f, 1.f); break;
		case EMood::Dormant: PlayClip(TEXT("Idle"), true, 0.01f, 1.f); break;
		default: break;
		}
	}
	// Match the feet to the ground: play the loop at the speed the body really moves.
	if (Brain.Moving())
	{
		const float Clip = Brain.Mood == EMood::Chase ? ChargeClipSpeed : WalkClipSpeed;
		const float Rate = FMath::Clamp(Speed / Clip, 0.25f, 2.6f);
		if (UBFZombieAnim* A = Cast<UBFZombieAnim>(GetMesh()->GetAnimInstance())) { A->SetRate(Rate); } else { GetMesh()->SetPlayRate(Rate); }
	}
}

float ABFZombie::TraceBody(const FVector& From, const FVector& Dir, float MaxDist, EZone& OutZone, FName& OutBone) const
{
	if (!Brain.Alive() || !GetMesh()->IsVisible()) { return -1.f; }
	if (float(FMath::PointDistToLine(GetActorLocation(), Dir, From)) > 190.f) { return -1.f; }
	float Best = -1.f; const float S = float(GetActorScale3D().X);
	const FVector Head = GetMesh()->GetBoneLocation(TEXT("head"));
	const FVector Neck = GetMesh()->GetBoneLocation(TEXT("neck_01"));
	const FVector Crown = Head + (Head - Neck).GetSafeNormal() * 11.f * S;
	const float H = RayCapsule(ToFV3(From), ToFV3(Dir), ToFV3(Head + (Crown - Head) * 0.35f), ToFV3(Crown), 10.f * S, MaxDist);
	if (H >= 0.f) { Best = H; OutZone = EZone::Head; OutBone = TEXT("head"); }
	for (const FMiredLimb& L : MiredLimbs)
	{
		const float T = RayCapsule(ToFV3(From), ToFV3(Dir), ToFV3(GetMesh()->GetBoneLocation(L.A)), ToFV3(GetMesh()->GetBoneLocation(L.B)), L.R * S, MaxDist);
		// The skull wins ties, so shots through a raised arm still count as headshots when lined up.
		if (T >= 0.f && (Best < 0.f || (T < Best && !(OutZone == EZone::Head && Best - T < 14.f)))) { Best = T; OutZone = L.Zone; OutBone = L.A; }
	}
	return Best;
}

void ABFZombie::TakeBullet(const FVector& Where, const FVector& Dir, EZone Zone, FName Bone)
{
	const bool bWasDormant = Brain.Mood == EMood::Dormant;
	BFAssets::PlayAt(this, Zone == EZone::Head ? TEXT("HitHead") : TEXT("HitFlesh"), Where, 1.f, Unique, 3500.f, Zone == EZone::Head ? 0 : 3);
	const bool bKilled = Brain.Damage(ZoneDamage(Zone) * FMath::FRandRange(0.92f, 1.08f));
	if (bWasDormant) { GetMesh()->SetVisibility(true); }
	if (bKilled) { Die(Dir, Bone); }
	else { Shown = Brain.Mood == EMood::Stagger ? EMood::Dead : Shown; GetCharacterMovement()->AddImpulse(Dir.GetSafeNormal2D() * 90.f, true); }
}

void ABFZombie::Die(const FVector& Dir, FName Bone)
{
	BFAssets::PlayAt(this, TEXT("MiredDeath"), GetActorLocation(), 0.9f, Unique, 3000.f, 2);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately(); GetCharacterMovement()->DisableMovement();
	SetActorTickInterval(0.5f);
	if (GetMesh()->GetPhysicsAsset())
	{
		bRagdoll = true;
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		GetMesh()->SetSimulatePhysics(true);
		GetMesh()->SetAllPhysicsLinearVelocity(GetVelocity() * 0.7f + Dir * 60.f);
		GetMesh()->AddImpulse(Dir * 210.f, Bone, true);
	}
	else { PlayClip(TEXT("Death"), false, 0.12f, 1.f); SetActorTickInterval(0.f); }
	if (Game.IsValid()) { Game->ZombieDied(this); }
}
