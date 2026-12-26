// Small effect actors: smoke and blood puffs, brass, burning flares.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFProps.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

enum class EBFPuff : uint8 { Smoke, Blood, Dust };

/** A few soft camera-facing cards that swell and fade. */
UCLASS(NotPlaceable)
class ABFPuff : public AActor
{
	GENERATED_BODY()
public:
	ABFPuff();
	static void Spawn(UWorld* World, const FVector& Where, const FVector& Velocity, EBFPuff Kind);
	virtual void Tick(float DeltaSeconds) override;
private:
	void Start(const FVector& InVelocity, EBFPuff Kind);
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cards;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Mats;
	TArray<FVector> Drift;
	FVector Vel = FVector::ZeroVector;
	float T = 0.f, Life = 0.5f, Size0 = 0.05f, Size1 = 0.4f, Opacity = 0.5f, Gravity = 0.f;
};

UCLASS(NotPlaceable)
class ABFCasing : public AActor
{
	GENERATED_BODY()
public:
	ABFCasing();
	static void Spawn(UWorld* World, const FVector& Where, const FVector& Velocity);
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	FVector Vel = FVector::ZeroVector; FRotator Spin = FRotator::ZeroRotator; int32 Bounces = 0;
};

/** Road flare: hot red light that gutters, plus hiss. */
UCLASS()
class BLACKFERN_API ABFFlare : public AActor
{
	GENERATED_BODY()
public:
	ABFFlare();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Blackfern") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Blackfern") TObjectPtr<UPointLightComponent> Light;
	/** Only burns once the pickup has been called. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blackfern") bool bWaitForRelay = true;
private:
	float Clock = 0.f, Seed = 0.f, SmokeTimer = 0.f; bool bLit = false;
};
