#include "BFCar.h"
#include "BFAssets.h"
#include "BFCharacter.h"
#include "BFForest.h"
#include "BFGameMode.h"
#include "BFInteractable.h"
#include "BFKing.h"
#include "BFProps.h"
#include "BFZombie.h"
#include "Blackfern.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

using namespace BFCore;

namespace { const FVector2D CarCorners[4] = {{135.f, -80.f}, {135.f, 80.f}, {-135.f, -80.f}, {-135.f, 80.f}}; constexpr float CarTyreR = 40.f; }

ABFCar::ABFCar()
{
	PrimaryActorTick.bCanEverTick = true;
	Chassis = CreateDefaultSubobject<USceneComponent>(TEXT("Chassis")); RootComponent = Chassis;
	Seat = CreateDefaultSubobject<USceneComponent>(TEXT("Seat")); Seat->SetupAttachment(Chassis); Seat->SetRelativeLocation(FVector(-22.f, -42.f, 104.f)); // the chest camera sits 46 above the pawn centre
	auto Part = [this](const TCHAR* N, USceneComponent* P) { UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(N); C->SetupAttachment(P); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); return C; };
	for (const TCHAR* N : {TEXT("Paint"), TEXT("Trim"), TEXT("Glass"), TEXT("LampGlass")}) { Body.Add(Part(N, Chassis)); }
	SteerWheel = Part(TEXT("SteerWheel"), Chassis); SteerWheel->SetRelativeLocation(FVector(40.f, -42.f, 117.f));
	for (int32 i = 0; i < 4; ++i)
	{
		USceneComponent* K = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Knuckle%d"), i)); K->SetupAttachment(Chassis); Knuckles.Add(K); Wheels.Add(Part(*FString::Printf(TEXT("Wheel%d"), i), K));
	}
	// Halogen headlamps plus a roof bar: warm, uneven, and full of fog.
	for (int32 i = 0; i < 3; ++i)
	{
		USpotLightComponent* L = CreateDefaultSubobject<USpotLightComponent>(*FString::Printf(TEXT("Lamp%d"), i)); L->SetupAttachment(Chassis); L->SetMobility(EComponentMobility::Movable);
		L->SetRelativeLocationAndRotation(i < 2 ? FVector(232.f, i ? 66.f : -66.f, 96.f) : FVector(60.f, 0.f, 206.f), FRotator(i < 2 ? -3.5f : -2.5f, i < 2 ? (i ? 2.f : -2.f) : 0.f, 0.f));
		L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(i < 2 ? 9000.f : 5200.f); L->SetInnerConeAngle(i < 2 ? 6.f : 9.f); L->SetOuterConeAngle(i < 2 ? 27.f : 23.f); /* the roof bar must clear the bonnet or it blinds the camera */ L->SetAttenuationRadius(11000.f);
		L->SetUseTemperature(true); L->SetTemperature(i < 2 ? 3300.f : 5200.f); L->SetVolumetricScatteringIntensity(1.1f); L->SetCastShadows(i != 1); Lamps.Add(L);
	}
	TailLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("Tail")); TailLight->SetupAttachment(Chassis); TailLight->SetRelativeLocation(FVector(-262.f, 0.f, 90.f)); TailLight->SetLightColor(FLinearColor(1.f, 0.03f, 0.01f)); TailLight->SetIntensityUnits(ELightUnits::Candelas); TailLight->SetIntensity(14.f); TailLight->SetAttenuationRadius(900.f); TailLight->SetCastShadows(false);
	DashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("Dash")); DashLight->SetupAttachment(Chassis); DashLight->SetRelativeLocation(FVector(34.f, -42.f, 122.f)); DashLight->SetLightColor(FLinearColor(0.35f, 1.f, 0.55f)); DashLight->SetIntensityUnits(ELightUnits::Candelas); DashLight->SetIntensity(0.35f); DashLight->SetAttenuationRadius(130.f); DashLight->SetCastShadows(false);
}

void ABFCar::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Names[] = {TEXT("SM_Rover_Paint"), TEXT("SM_Rover_Trim"), TEXT("SM_Rover_Glass"), TEXT("SM_Rover_Lamps")};
	for (int32 i = 0; i < 4; ++i) { if (UStaticMesh* M = BFAssets::Mesh(Names[i])) { Body[i]->SetStaticMesh(M); } }
	if (UStaticMesh* M = BFAssets::Mesh(TEXT("SM_Rover_Steer"))) { SteerWheel->SetStaticMesh(M); }
	// The wheel mesh shows its outer face towards -Y in Unreal, so the right-hand wheels turn round.
	if (UStaticMesh* M = BFAssets::Mesh(TEXT("SM_Rover_Wheel"))) { for (int32 i = 0; i < 4; ++i) { Wheels[i]->SetStaticMesh(M); } }
	for (const FVector& P : Road) { Path.push_back({float(P.X) / 100.f, float(P.Y) / 100.f, 0.f}); }
	SetActorHiddenInGame(true);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It) { if (It->ActorHasTag(TEXT("Ground"))) { GroundActors.Add(*It); } }
	if (Path.size() < 2) { UE_LOG(LogBlackfern, Error, TEXT("The car has no road. Rebuild the level with Content/Python/build_blackfern.py.")); }
}

bool ABFCar::Ground(const FVector& At, FVector& Out) const
{
	FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFWheel), true, this);
	if (Driver.IsValid()) { Q.AddIgnoredActor(Driver.Get()); }
	if (Door) { Q.AddIgnoredActor(Door.Get()); }
	for (TActorIterator<ABFForest> It(GetWorld()); It; ++It) { Q.AddIgnoredActor(*It); break; } // never climb a tree
	if (!GetWorld()->LineTraceSingleByChannel(H, At + FVector(0.f, 0.f, 120.f), At - FVector(0.f, 0.f, 400.f), ECC_Visibility, Q)) { return false; }
	Out = H.ImpactPoint;
	return true;
}

void ABFCar::Summon()
{
	if (State != EState::Hidden || Path.size() < 2) { return; }
	State = EState::Arriving; SetActorHiddenInGame(false);
	const FVector A = Road[0], B = Road[1];
	Sim = FCar(); Sim.X = float(A.X) / 100.f; Sim.Y = float(A.Y) / 100.f; Sim.Yaw = FMath::DegreesToRadians(float((B - A).Rotation().Yaw)); Sim.Vx = 6.f; PathIndex = 1;
	SetActorLocationAndRotation(A, FRotator(0.f, FMath::RadiansToDegrees(Sim.Yaw), 0.f)); Place(0.f, true);
	EngineLoop = BFAssets::Loop(Chassis, TEXT("EngineLoop"), 0.9f, 9000.f, true); TyreLoop = BFAssets::Loop(Chassis, TEXT("TyreLoop"), 0.01f, 5000.f, true);
}

FTransform ABFCar::WheelGrip(bool bRight) const
{
	constexpr float Rim = 18.4f, High = 0.62f; // hands at ten and two
	const float Turn = FMath::Clamp(-Sim.Steer * 5.5f * 0.6f, -0.95f, 0.95f), Side = bRight ? 1.f : -1.f;
	const FQuat Wheel = FRotator(-24.f, 0.f, 0.f).Quaternion();
	const FVector At = FVector(40.f, -42.f, 117.f) + Wheel.RotateVector(FVector(0.f, Side * Rim * FMath::Cos(High + Side * Turn), Rim * FMath::Sin(High + Side * Turn)));
	const FQuat Arm = FQuat(FVector::ForwardVector, Side * High * 0.8f + Turn) * FRotator(-6.f, Side * 17.f, 0.f).Quaternion();
	return FTransform(Arm, At - Arm.RotateVector(FVector(-2.4f, 0.f, -4.5f))) * Chassis->GetComponentTransform();
}

float ABFCar::RoadLeft() const
{
	if (Path.size() < 2) { return 0.f; }
	size_t Near = 0; float Best = 1e9f;
	for (size_t I = 0; I < Path.size(); ++I) { const float D = std::hypot(Path[I].X - Sim.X, Path[I].Y - Sim.Y); if (D < Best) { Best = D; Near = I; } }
	float Left = 0.f; for (size_t I = Near; I + 1 < Path.size(); ++I) { Left += std::hypot(Path[I + 1].X - Path[I].X, Path[I + 1].Y - Path[I].Y); }
	return Left;
}

void ABFCar::Honk() { BFAssets::PlayAt(this, TEXT("Horn"), GetActorLocation(), 0.9f, 1.f, 8000.f); }

void ABFCar::Board(ABFCharacter* InDriver)
{
	if (State != EState::Parked || !InDriver) { return; }
	Driver = InDriver; State = EState::Driven; YawDelta = 0.f;
	BFAssets::Play2D(this, TEXT("CarDoor"), 0.9f); BFAssets::Play2D(this, TEXT("EngineStart"), 0.9f); BFAssets::Play2D(this, TEXT("ChaseMusic"), 0.5f);
	InDriver->SetCar(this);
	if (Door) { Door->Destroy(); Door = nullptr; }
}

void ABFCar::Batter(float Strength, const FVector& Push)
{
	Condition = FMath::Max(0.f, Condition - FMath::Clamp((Strength - 3.f) * 0.022f, 0.f, 0.3f));
	const FVector L = GetActorRotation().UnrotateVector(Push); Sim.Vx += float(L.X); Sim.Vy += float(L.Y); Sim.R += float(L.Y) * 0.12f;
	BodyRoll.Kick(float(L.Y) * 9.f); BodyPitch.Kick(-float(L.X) * 7.f); BodyZ.Kick(Strength * 5.f);
	BFAssets::PlayAt(this, TEXT("CarCrash"), GetActorLocation(), FMath::Clamp(Strength / 9.f, 0.25f, 1.f), FMath::FRandRange(0.9f, 1.1f), 7000.f, 3);
	if (ABFCharacter* D = Driver.Get()) { D->Jolt(FMath::Clamp(Strength * 0.55f, 0.6f, 6.f)); D->Hurt(FMath::Clamp((Strength - 5.f) * 1.6f, 0.f, 24.f), GetActorLocation() - Push); }
	// Broken lamps make every later metre harder.
	if (Condition < 0.65f && Lamps[0]->IsVisible()) { Lamps[0]->SetVisibility(false); } else if (Condition < 0.35f && Lamps[2]->IsVisible()) { Lamps[2]->SetVisibility(false); }
}

void ABFCar::Tick(float Dt)
{
	Super::Tick(Dt);
	if (State == EState::Hidden) { return; }
	Clock += Dt; CrashCooldown -= Dt;
	ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>();
	float Throttle = 0.f, Steer = 0.f; bool bHand = State == EState::Parked;
	if (State == EState::Arriving)
	{
		FAutopilot::Drive(Sim, Path, PathIndex, size_t(FMath::Max(1, StationIndex)), Throttle, Steer);
		// It is polite: it brakes for anyone standing in the road.
		if (const APawn* P = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr) { const FVector L = GetActorTransform().InverseTransformPosition(P->GetActorLocation()); if (L.X > 0.f && L.X < 850.f && FMath::Abs(L.Y) < 150.f) { Throttle = Sim.Vx > 0.3f ? -1.f : 0.f; StuckTime = -2.f; } }
		StuckTime = Sim.Speed() < 0.5f ? StuckTime + Dt : 0.f;
		if (FVector::Dist2D(GetActorLocation(), Road[FMath::Clamp(StationIndex, 0, Road.Num() - 1)]) < 450.f && Sim.Speed() < 0.6f)
		{
			State = EState::Parked;
			Door = GetWorld()->SpawnActor<ABFInteractable>(ABFInteractable::StaticClass(), GetActorTransform());
			if (Door) { Door->Item = EBFItem::Car; Door->UseRadius = 330.f; Door->HoldTime = 0.4f; Door->SetActorEnableCollision(false); Door->AttachToComponent(Seat, FAttachmentTransformRules::SnapToTargetNotIncludingScale); }
			if (G) { G->CarArrived(); }
		}
		// If something wedged it, put it back on the road where nobody is looking.
		else if (StuckTime > 14.f || (StuckTime > 4.f && !WasRecentlyRendered(0.5f))) { const size_t I = std::min(PathIndex + 2, Path.size() - 2); Sim.X = Path[I].X; Sim.Y = Path[I].Y; Sim.Yaw = std::atan2(Path[I + 1].Y - Path[I].Y, Path[I + 1].X - Path[I].X); Sim.Vx = 5.f; Sim.Vy = Sim.R = 0.f; StuckTime = 0.f; }
	}
	ABFCharacter* D = Driver.Get();
	if (State == EState::Driven && D && D->IsAlive()) { Throttle = float(D->GetMoveAxis().X); Steer = float(D->GetMoveAxis().Y); bHand = D->HandbrakeDown(); }

	ABFForest* F = ABFForest::Find(GetWorld());
	const bool bWet = F && F->IsWet(GetActorLocation());
	const FVector Fwd = GetActorForwardVector(), Right = GetActorRightVector();
	const FVector Before = GetActorLocation(); const float YawBefore = Sim.Yaw;
	Sim.Step(Throttle * FMath::Lerp(0.72f, 1.f, Condition), Steer, bHand, bWet ? 0.42f : 0.66f, float(981.0 * 0.01 * (Up.X * Fwd.X + Up.Y * Fwd.Y)), float(981.0 * 0.01 * (Up.X * Right.X + Up.Y * Right.Y)), Dt);
	const FVector Next(Sim.X * 100.f, Sim.Y * 100.f, Before.Z);

	// Solid things: sweep a box a little above the ground, so banks and roots pass underneath.
	FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFCarSweep), false, this);
	if (D) { Q.AddIgnoredActor(D); }
	if (Door) { Q.AddIgnoredActor(Door.Get()); }
	for (AActor* A : GroundActors) { Q.AddIgnoredActor(A); } // slopes are the wheels' business
	for (TActorIterator<ABFZombie> It(GetWorld()); It; ++It)
	{
		Q.AddIgnoredActor(*It);
		if (It->IsAlive() && It->IsAwake() && Sim.Speed() > 4.f)
		{
			const FVector L = GetActorTransform().InverseTransformPosition(It->GetActorLocation());
			if (FMath::Abs(L.X) < 265.f && FMath::Abs(L.Y) < 115.f) { It->TakeBullet(It->GetActorLocation(), GetActorForwardVector() * 2.5f, EZone::Head, TEXT("pelvis")); Batter(4.2f, -Fwd * 0.9f); }
		}
	}
	const FVector Lift(0.f, 0.f, 95.f);
	if (GetWorld()->SweepSingleByChannel(H, Before + Lift, Next + Lift, FQuat(FRotator(0.f, FMath::RadiansToDegrees(Sim.Yaw), 0.f)), ECC_Pawn, FCollisionShape::MakeBox(FVector(222.f, 90.f, 34.f)), Q) && H.ImpactNormal.Z < 0.6f && !(H.GetActor() && H.GetActor()->ActorHasTag(TEXT("Gate"))))
	{
		FVector N = H.ImpactNormal.GetSafeNormal2D(); if (N.IsNearlyZero()) { N = -Fwd; }
		const float Into = Sim.Bounce(float(N.X), float(N.Y));
		const FVector Safe = Before + (Next - Before) * FMath::Max(0.f, H.Time - 0.02f) + N * 3.f; Sim.X = float(Safe.X) / 100.f; Sim.Y = float(Safe.Y) / 100.f;
		if (H.bStartPenetrating) { Sim.X += float(N.X) * 0.05f; Sim.Y += float(N.Y) * 0.05f; }
		if (Into > 2.f && CrashCooldown <= 0.f) { CrashCooldown = 0.35f; Batter(Into, N * 0.4f); ABFPuff::Spawn(GetWorld(), H.ImpactPoint, N * 90.f, EBFPuff::Dust); }
	}
	else if (H.GetActor() && H.GetActor()->ActorHasTag(TEXT("Gate")) && State == EState::Driven)
	{
		// Straight through the barrier and out onto the moor.
		BFAssets::Play2D(this, TEXT("GateSmash"), 1.f); if (D) { D->Jolt(5.f); } Sim.Vx *= 0.8f;
		if (G) { G->GateBroken(); }
	}
	YawDelta += FMath::RadiansToDegrees(Sim.Yaw - YawBefore);
	SetActorLocation(FVector(Sim.X * 100.f, Sim.Y * 100.f, Before.Z));
	Place(Dt, false);
	if (State == EState::Driven && Road.Num() > 0 && G && FVector::Dist2D(GetActorLocation(), Road.Last()) < 1200.f) { G->Extracted(); }

	const float V = Sim.Speed();
	if (EngineLoop) { EngineLoop->SetPitchMultiplier(0.6f + Sim.Rpm * 1.35f); EngineLoop->SetVolumeMultiplier(0.45f + 0.5f * FMath::Abs(Throttle) + 0.1f * Sim.Rpm); }
	if (TyreLoop) { TyreLoop->SetVolumeMultiplier(FMath::Clamp(V / 16.f + Sim.Slip * 0.8f, 0.01f, 1.f)); TyreLoop->SetPitchMultiplier(0.75f + V * 0.02f); }
	TailLight->SetIntensity(Throttle < 0.f && Sim.Vx > 0.5f ? 60.f : 14.f);
	if (D && V > 3.f) { D->Jolt(0.36f * V * Dt * FMath::FRandRange(0.f, 1.f)); }
	if (V > 5.f && Sim.Slip > 0.12f && FMath::Fmod(Clock, 0.09f) < Dt) { ABFPuff::Spawn(GetWorld(), GetActorLocation() - Fwd * 150.f + Right * FMath::FRandRange(-80.f, 80.f) + FVector(0.f, 0.f, 15.f), -Fwd * 120.f + FVector(0.f, 0.f, 90.f), EBFPuff::Dust); }
}

void ABFCar::Place(float Dt, bool bSnap)
{
	const FRotator Flat(0.f, FMath::RadiansToDegrees(Sim.Yaw), 0.f); const FVector Base(Sim.X * 100.f, Sim.Y * 100.f, GetActorLocation().Z);
	FVector P[4]; float Mean = 0.f;
	for (int32 i = 0; i < 4; ++i) { const FVector W = Base + Flat.RotateVector(FVector(CarCorners[i].X, CarCorners[i].Y, 0.f)); if (!Ground(W, P[i])) { P[i] = W; } Mean += float(P[i].Z) * 0.25f; }
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(float((P[0].Z + P[1].Z - P[2].Z - P[3].Z) * 0.5), 270.f)), Roll = FMath::RadiansToDegrees(FMath::Atan2(float((P[0].Z + P[2].Z - P[1].Z - P[3].Z) * 0.5), 160.f));
	Up = FVector::CrossProduct(P[0] - P[3], P[1] - P[2]).GetSafeNormal(); if (Up.Z < 0.f) { Up = -Up; } if (Up.IsNearlyZero()) { Up = FVector::UpVector; }
	if (bSnap) { BodyZ.X = Mean; BodyPitch.X = Pitch; BodyRoll.X = Roll; LastVx = Sim.Vx; }
	const float Accel = Dt > 0.f ? FMath::Clamp((Sim.Vx - LastVx) / Dt, -9.f, 9.f) : 0.f; LastVx = Sim.Vx;
	const float Z = bSnap ? Mean : BodyZ.Step(Mean, Dt), Pt = bSnap ? Pitch : BodyPitch.Step(Pitch + Accel * 0.32f, Dt), Rl = bSnap ? Roll : BodyRoll.Step(Roll + FMath::Clamp(Sim.Vx * Sim.R, -8.f, 8.f) * -0.42f, Dt);
	SetActorLocationAndRotation(FVector(Base.X, Base.Y, Z), FRotator(Pt, Flat.Yaw, Rl));
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector L = GetActorTransform().InverseTransformPosition(P[i]); const float Want = FMath::Clamp(float(L.Z), -16.f, 13.f); WheelZ[i] = bSnap ? Want : FMath::FInterpTo(WheelZ[i], Want, Dt, 24.f);
		const bool bRight = CarCorners[i].Y > 0.f;
		Knuckles[i]->SetRelativeLocationAndRotation(FVector(CarCorners[i].X, CarCorners[i].Y, CarTyreR + WheelZ[i]), FRotator(0.f, (i < 2 ? FMath::RadiansToDegrees(Sim.Steer) : 0.f) + (bRight ? 180.f : 0.f), 0.f));
		Wheels[i]->SetRelativeRotation(FRotator(FMath::Fmod(FMath::RadiansToDegrees(Sim.Wheel), 360.f) * (bRight ? 1.f : -1.f), 0.f, 0.f));
	}
	SteerWheel->SetRelativeRotation((FRotationMatrix(FRotator(-24.f, 0.f, 0.f)).ToQuat() * FQuat(FVector::ForwardVector, -Sim.Steer * 5.5f)).Rotator());
}
