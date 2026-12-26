#include "BFProps.h"
#include "BFAssets.h"
#include "BFCore.h"
#include "BFGameMode.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ABFPuff::ABFPuff()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	for (int32 i = 0; i < 3; ++i)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Card%d"), i));
		C->SetupAttachment(RootComponent); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false);
		Cards.Add(C);
	}
}

void ABFPuff::Spawn(UWorld* World, const FVector& Where, const FVector& Velocity, EBFPuff Kind)
{
	FActorSpawnParameters P; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ABFPuff* A = World->SpawnActor<ABFPuff>(ABFPuff::StaticClass(), Where, FRotator::ZeroRotator, P)) { A->Start(Velocity, Kind); }
}

void ABFPuff::Start(const FVector& InVelocity, EBFPuff Kind)
{
	Vel = InVelocity;
	FLinearColor Tint(0.55f, 0.56f, 0.58f);
	if (Kind == EBFPuff::Smoke) { Life = 1.1f; Size0 = 0.05f; Size1 = 0.62f; Opacity = 0.16f; Gravity = 14.f; }
	if (Kind == EBFPuff::Blood) { Life = 0.42f; Size0 = 0.05f; Size1 = 0.36f; Opacity = 0.62f; Gravity = -190.f; Tint = FLinearColor(0.085f, 0.008f, 0.005f); }
	if (Kind == EBFPuff::Dust) { Life = 0.65f; Size0 = 0.05f; Size1 = 0.5f; Opacity = 0.42f; Gravity = -120.f; Tint = FLinearColor(0.10f, 0.075f, 0.05f); }
	UStaticMesh* Plane = BFAssets::Mesh(TEXT("SM_Card")); UMaterialInterface* M = BFAssets::Material(TEXT("M_Puff"));
	if (!Plane || !M) { Destroy(); return; }
	for (UStaticMeshComponent* C : Cards)
	{
		C->SetStaticMesh(Plane);
		UMaterialInstanceDynamic* D = C->CreateDynamicMaterialInstance(0, M);
		D->SetVectorParameterValue(TEXT("Tint"), Tint); D->SetScalarParameterValue(TEXT("Seed"), FMath::FRand());
		Mats.Add(D); Drift.Add(FMath::VRand() * 26.f);
	}
	Tick(0.f);
}

void ABFPuff::Tick(float Dt)
{
	Super::Tick(Dt);
	T += Dt;
	if (T >= Life) { Destroy(); return; }
	Vel *= FMath::Exp(-Dt * 3.2f); Vel.Z += Gravity * Dt; AddActorWorldOffset(Vel * Dt);
	const float A = T / Life, S = FMath::Lerp(Size0, Size1, 1.f - FMath::Square(1.f - A));
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	for (int32 i = 0; i < Cards.Num() && i < Mats.Num(); ++i)
	{
		const FVector P = GetActorLocation() + Drift[i] * A;
		// The card's face looks along +Z in its own space
		const FVector ToCam = Cam ? (Cam->GetCameraLocation() - P).GetSafeNormal() : FVector::UpVector;
		Cards[i]->SetWorldLocationAndRotation(P, FRotationMatrix::MakeFromZX(ToCam, FVector::UpVector.RotateAngleAxis(i * 117.f, ToCam)).Rotator());
		Cards[i]->SetWorldScale3D(FVector(S));
		Mats[i]->SetScalarParameterValue(TEXT("Opacity"), Opacity * FMath::Square(1.f - A));
	}
}

ABFCasing::ABFCasing()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh; Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); Mesh->SetCastShadow(false);
}

void ABFCasing::Spawn(UWorld* World, const FVector& Where, const FVector& Velocity)
{
	FActorSpawnParameters P; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ABFCasing* A = World->SpawnActor<ABFCasing>(ABFCasing::StaticClass(), Where, FMath::VRand().Rotation(), P))
	{
		A->Mesh->SetStaticMesh(BFAssets::Mesh(TEXT("SM_Casing"))); A->Vel = Velocity;
		A->Spin = FRotator(FMath::FRandRange(-1400.f, 1400.f), FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-1400.f, 1400.f)); A->SetLifeSpan(20.f);
	}
}

void ABFCasing::Tick(float Dt)
{
	Super::Tick(Dt);
	Vel.Z -= 980.f * Dt;
	const FVector A = GetActorLocation(), B = A + Vel * Dt; FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(BFCase), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Q))
	{
		SetActorLocation(Hit.ImpactPoint + Hit.ImpactNormal * 0.5f);
		if (Bounces++ == 0) { BFAssets::PlayAt(this, TEXT("Casing"), Hit.ImpactPoint, 0.35f, FMath::FRandRange(0.92f, 1.1f), 900.f); }
		if (Bounces > 3) { SetActorTickEnabled(false); return; }
		Vel = Vel.MirrorByVector(Hit.ImpactNormal) * 0.28f; Spin *= 0.4f;
	}
	else { SetActorLocation(B); }
	AddActorLocalRotation(Spin * Dt);
}

ABFFlare::ABFFlare()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh; Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Mesh); Light->SetRelativeLocation(FVector(15.f, 0.f, 12.f)); Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetLightColor(FLinearColor(1.f, 0.055f, 0.02f)); Light->SetAttenuationRadius(3200.f); Light->SetIntensity(0.f); Light->SetVolumetricScatteringIntensity(3.f);
}

void ABFFlare::BeginPlay() { Super::BeginPlay(); Seed = FMath::FRandRange(0.f, 500.f); }

void ABFFlare::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	const ABFGameMode* G = GetWorld()->GetAuthGameMode<ABFGameMode>();
	const bool bWant = !bWaitForRelay || (G && (G->GetMission().Stage == BFCore::EStage::Extract || G->GetMission().Stage == BFCore::EStage::Won));
	if (bWant && !bLit) { bLit = true; BFAssets::Loop(Mesh, TEXT("FlareLoop"), 0.55f, 1600.f, true); }
	if (!bLit) { return; }
	const float F = 0.78f + 0.22f * BFCore::Noise1(Clock * 13.f + Seed, 61) + 0.14f * BFCore::Noise1(Clock * 37.f + Seed, 62);
	Light->SetIntensity(120.f * FMath::Max(0.2f, F));
	SmokeTimer -= Dt;
	if (SmokeTimer <= 0.f && Mesh->WasRecentlyRendered(0.5f)) { SmokeTimer = 0.28f; ABFPuff::Spawn(GetWorld(), Light->GetComponentLocation(), FVector(FMath::FRandRange(-12.f, 12.f), FMath::FRandRange(-12.f, 12.f), 75.f), EBFPuff::Smoke); }
}
