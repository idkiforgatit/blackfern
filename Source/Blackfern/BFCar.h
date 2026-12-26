// The recovery car: drives itself to the station, then the player drives it out.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFCore.h"
#include "BFCar.generated.h"

class ABFCharacter;
class ABFInteractable;
class UAudioComponent;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS()
class BLACKFERN_API ABFCar : public AActor
{
	GENERATED_BODY()
public:
	ABFCar();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Summon();
	void Honk();
	void Board(ABFCharacter* InDriver);
	/** The King's blow, or a tree. Strength in m/s of closing speed. */
	void Batter(float Strength, const FVector& Push);
	bool HasDriver() const { return Driver.IsValid(); }
	float SpeedMs() const { return Sim.Speed(); }
	/** Metres of road between the car and the end of the drive. */
	float RoadLeft() const;
	float GetCondition() const { return Condition; }
	USceneComponent* SeatPoint() const { return Seat; }
	/** Where a hand holds the steering wheel, in world space. The hands follow the rim and then let it slip through. */
	FTransform WheelGrip(bool bRight) const;
	float TakeYawDelta() { const float D = YawDelta; YawDelta = 0.f; return D; }

	/** The whole forest road, from the south barrier to the north one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blackfern") TArray<FVector> Road;
	/** Road point where it stops for the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Blackfern") int32 StationIndex = 0;

private:
	void Place(float Dt, bool bSnap);
	bool Ground(const FVector& At, FVector& Out) const;

	UPROPERTY(VisibleAnywhere, Category = "Blackfern") TObjectPtr<USceneComponent> Chassis;
	UPROPERTY() TObjectPtr<USceneComponent> Seat;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Body;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Knuckles;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> SteerWheel;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Lamps;
	UPROPERTY() TObjectPtr<UPointLightComponent> TailLight;
	UPROPERTY() TObjectPtr<UPointLightComponent> DashLight;
	UPROPERTY() TObjectPtr<UAudioComponent> EngineLoop;
	UPROPERTY() TObjectPtr<UAudioComponent> TyreLoop;
	UPROPERTY() TObjectPtr<ABFInteractable> Door;
	UPROPERTY() TArray<TObjectPtr<AActor>> GroundActors;
	TWeakObjectPtr<ABFCharacter> Driver;
	BFCore::FCar Sim;
	std::vector<BFCore::FV3> Path;
	size_t PathIndex = 0;
	enum class EState : uint8 { Hidden, Arriving, Parked, Driven } State = EState::Hidden;
	BFCore::FSpring BodyZ{1.9f, 0.32f}, BodyPitch{1.7f, 0.34f}, BodyRoll{1.6f, 0.36f};
	float WheelZ[4] = {0.f, 0.f, 0.f, 0.f};
	float Condition = 1.f, YawDelta = 0.f, CrashCooldown = 0.f, LastVx = 0.f, StuckTime = 0.f, Clock = 0.f;
	FVector Up = FVector::UpVector;
};
