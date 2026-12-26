#include "BFKing.h"
#include "Animation/AnimSequence.h"
#include "BFAssets.h"
#include "BFCar.h"
#include "BFCharacter.h"
#include "BFForest.h"
#include "BFGameMode.h"
#include "BFProps.h"
#include "BFZombieAnim.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

using namespace BFCore;
namespace { constexpr float KingTreeLineY = -11900.f; /* north edge of the forest, where the road leaves the trees */ constexpr float KingSize = 1.95f, KingRiseTime = 3.4f, KingStrikeTime = 1.25f, KingStrikeAt = 0.62f; }

ABFKing::ABFKing()
{
	PrimaryActorTick.bCanEverTick = true;
	Base = CreateDefaultSubobject<USceneComponent>(TEXT("Base")); RootComponent = Base;
	Skin = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Skin")); Skin->SetupAttachment(Base); Skin->SetRelativeRotation(FRotator(0.f, -90.f, 0.f)); Skin->SetRelativeScale3D(FVector(KingSize)); Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skin->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Crown = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Crown")); Crown->SetupAttachment(Base); Crown->SetCollisionEnabled(ECollisionEnabled::NoCollision); Crown->SetWorldScale3D(FVector(KingSize));
}

void ABFKing::BeginPlay()
{
	Super::BeginPlay();
	if (USkeletalMesh* M = BFAssets::Load<USkeletalMesh>(TEXT("Mired"), TEXT("SK_Mired_C"))) { Skin->SetSkeletalMesh(M); }
	for (const TCHAR* C : {TEXT("Charge"), TEXT("Attack"), TEXT("Rise"), TEXT("Walk"), TEXT("Stagger")}) { if (UAnimSequence* S = BFAssets::Load<UAnimSequence>(TEXT("Mired"), FString::Printf(TEXT("A_Mired_C_%s"), C))) { Clips.Add(FName(C), S); } }
	Skin->SetAnimInstanceClass(UBFZombieAnim::StaticClass());
	if (UStaticMesh* M = BFAssets::Mesh(TEXT("SM_Crown"))) { Crown->SetStaticMesh(M); }
	GroundZ = float(GetActorLocation().Z); PlayClip(TEXT("Rise"), false, 0.01f);
	BFAssets::PlayAt(this, TEXT("KingRoar"), GetActorLocation(), 1.f, 1.f, 20000.f, 2); Breath = BFAssets::Loop(Base, TEXT("KingBreathLoop"), 1.f, 3500.f, true);
}

void ABFKing::PlayClip(const TCHAR* Clip, bool bLoop, float Fade)
{
	if (Now == FName(Clip) && bLoop) { return; }
	Now = FName(Clip); const TObjectPtr<UAnimSequence>* S = Clips.Find(Now); if (!S || !*S) { return; }
	if (UBFZombieAnim* A = Cast<UBFZombieAnim>(Skin->GetAnimInstance())) { A->Play(*S, bLoop, Fade, bLoop ? 1.f : 0.75f); }
}

void ABFKing::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt; Slowed = FMath::Max(0.f, Slowed - Dt * 0.55f); StrikeWait -= Dt; RoarTimer -= Dt;
	ABFCharacter* P = Cast<ABFCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)); ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>();
	if (!P || !G) { return; }
	ABFCar* Car = P->InCar() ? G->GetCar() : nullptr;
	const FVector Prey = Car ? Car->GetActorLocation() : P->GetActorLocation(); const FVector To = (Prey - GetActorLocation()).GetSafeNormal2D(); const float Dist = float(FVector::Dist2D(Prey, GetActorLocation())) / 100.f;
	if (Crumbs.Num() == 0 || FVector::Dist2D(Crumbs.Last(), Prey) > 160.f) { Crumbs.Add(Prey); if (Crumbs.Num() > 600) { Crumbs.RemoveAt(0, 100); } }
	const float Reach = Car ? 3.9f : 2.5f; FVector Want = FVector::ZeroVector; float Target = 0.f;

	if (Do == EDo::Rise) { if (T > KingRiseTime) { Do = EDo::Hunt; T = 0.f; } }
	else if (Do == EDo::Strike)
	{
		if (!bLanded && T > KingStrikeAt)
		{
			bLanded = true;
			if (Dist < Reach + 0.9f && P->IsAlive()) { if (Car) { Car->Batter(9.5f, To * 3.2f); P->Hurt(14.f, GetActorLocation()); } else { P->Hurt(46.f, GetActorLocation()); P->Jolt(4.f); } }
		}
		if (T > KingStrikeTime) { Do = EDo::Hunt; T = 0.f; StrikeWait = Car ? 1.6f : 0.9f; }
		Want = To; Target = Car ? FMath::Min(Speed, Car->SpeedMs()) : 1.f;
	}
	else if (Do == EDo::Halt)
	{
		// He will not leave the trees by daylight. He watches you go, then the ground takes him back.
		Want = To; Target = 0.f; if (T > 14.f) { Destroy(); return; }
	}
	else if (G->GetMission().bGate && GetActorLocation().Y < KingTreeLineY) { Do = EDo::Halt; T = 0.f; PlayClip(TEXT("Walk"), true, 0.5f); if (UBFZombieAnim* A = Cast<UBFZombieAnim>(Skin->GetAnimInstance())) { A->SetRate(0.12f); } BFAssets::PlayAt(this, TEXT("KingRoar"), GetActorLocation(), 1.f, 0.85f, 30000.f, 2); }
	else if (G->GetMission().Playing())
	{
		// On foot he uses the same map as the others; behind the car he runs in its tracks, which are always clear.
		if (Car) { while (Crumbs.Num() > 1 && FVector::Dist2D(Crumbs[0], GetActorLocation()) < 420.f) { Crumbs.RemoveAt(0); } Want = Dist < 9.f ? To : (Crumbs[0] - GetActorLocation()).GetSafeNormal2D(); }
		else { Crumbs.Reset(); ABFForest* F = ABFForest::Find(GetWorld()); if (Dist < 5.f || !F || !F->FlowDirection(GetActorLocation(), Want)) { Want = To; } }
		Target = KingSpeed(Dist, Car ? Car->SpeedMs() : 0.f, Slowed, Car != nullptr);
		if (Dist < Reach && StrikeWait <= 0.f && P->IsAlive()) { Do = EDo::Strike; T = 0.f; bLanded = false; PlayClip(TEXT("Attack"), false, 0.12f); BFAssets::PlayAt(this, TEXT("MiredAttack"), GetActorLocation(), 1.f, 0.55f, 6000.f, 3); }
		if (RoarTimer <= 0.f) { RoarTimer = FMath::FRandRange(6.f, 13.f); BFAssets::PlayAt(this, TEXT("KingRoar"), GetActorLocation(), 1.f, FMath::FRandRange(0.92f, 1.05f), 16000.f, 2); }
	}
	Speed = FMath::FInterpTo(Speed, Target, Dt, 2.6f);
	FVector At = GetActorLocation(); if (!Want.IsNearlyZero()) { At += Want * Speed * 100.f * Dt; SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Want.Rotation().Yaw, 0.f), Dt, 5.f)); }
	FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFKingFeet), true, this); Q.AddIgnoredActor(P); if (G->GetCar()) { Q.AddIgnoredActor(G->GetCar()); } if (ABFForest* F = ABFForest::Find(GetWorld())) { Q.AddIgnoredActor(F); }
	if (GetWorld()->LineTraceSingleByChannel(H, At + FVector(0.f, 0.f, 220.f), At - FVector(0.f, 0.f, 500.f), ECC_Visibility, Q)) { GroundZ = FMath::FInterpTo(GroundZ, float(H.ImpactPoint.Z), Dt, 12.f); }
	const float Sink = Do == EDo::Halt ? 420.f * Smooth01((T - 8.f) / 6.f) : Do == EDo::Rise ? 300.f * (1.f - Smooth01(FMath::Clamp(T / KingRiseTime * 1.2f, 0.f, 1.f))) : 0.f;
	SetActorLocation(FVector(At.X, At.Y, GroundZ - Sink));
	if (Do == EDo::Hunt) { PlayClip(TEXT("Charge"), true, 0.3f); if (UBFZombieAnim* A = Cast<UBFZombieAnim>(Skin->GetAnimInstance())) { A->SetRate(FMath::Clamp(Speed / (0.64f * KingSize), 0.3f, 3.1f)); } }

	// Crown rides on the skull.
	const FTransform Head = Skin->GetSocketTransform(TEXT("head")); const FVector Neck = Skin->GetBoneLocation(TEXT("neck_01")); const FVector Up = (Head.GetLocation() - Neck).GetSafeNormal();
	Crown->SetWorldLocationAndRotation(Head.GetLocation() + Up * 10.f * KingSize, FRotationMatrix::MakeFromZX(Up, GetActorForwardVector()).Rotator());

	StepTimer += Speed * Dt;
	if (StepTimer > 1.9f && Do != EDo::Rise)
	{
		StepTimer = 0.f; BFAssets::PlayAt(this, TEXT("KingStep"), GetActorLocation(), 1.f, FMath::FRandRange(0.9f, 1.05f), 9000.f, 3); ABFPuff::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 12.f), FVector(0.f, 0.f, 70.f), EBFPuff::Dust);
		P->Jolt(FMath::Clamp(1.6f - Dist * 0.045f, 0.f, 1.4f)); // you feel him before you see him
	}
}

float ABFKing::TraceBody(const FVector& From, const FVector& Dir, float MaxDist) const
{
	const FVector Feet = GetActorLocation(); const FV3 A{float(Feet.X), float(Feet.Y), float(Feet.Z) + 55.f}, B{float(Feet.X), float(Feet.Y), float(Feet.Z) + 290.f};
	return RayCapsule({float(From.X), float(From.Y), float(From.Z)}, {float(Dir.X), float(Dir.Y), float(Dir.Z)}, A, B, 42.f, MaxDist);
}

void ABFKing::TakeBullet(const FVector& Where)
{
	const bool bHead = Where.Z > GetActorLocation().Z + 265.f; Slowed = FMath::Min(1.f, Slowed + (bHead ? 0.8f : 0.25f));
	BFAssets::PlayAt(this, bHead ? TEXT("HitHead") : TEXT("HitFlesh"), Where, 1.f, 0.7f, 4500.f, bHead ? 0 : 3);
}
