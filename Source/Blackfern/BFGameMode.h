// Runs the mission: stages, spawning, noise, bullets, captions.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BFCore.h"
#include "BFGameMode.generated.h"

class ABFZombie;
class ABFForest;
class ABFCharacter;
class ABFCar;
class ABFKing;
class ADirectionalLight;
class UMaterialInterface;
class UStaticMeshComponent;

UCLASS()
class BLACKFERN_API ABFGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ABFGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void StartMission();
	void ReturnToMenu();
	void Restart();

	void ReportNoise(const FVector& Where, float Loudness, float Radius);
	void FireBullet(ABFCharacter* Shooter, const FVector& From, const FVector& Dir);
	void EjectCasing(const FVector& Where, const FVector& Velocity);
	bool RecorderFound(int32 Index);
	bool RelayStarted();
	/** The terminal has finished booting and the car was called: it drives itself in, and the King wakes. */
	bool CarCalled();
	void CarArrived();
	void EnterCar(ABFCharacter* Driver);
	ABFCar* GetCar() const { return Car; }
	ABFKing* GetKing() const { return King; }
	/** The car has gone through the north barrier, out of the trees and into the light. */
	void GateBroken();
	void Extracted();
	void PlayerDied();
	void ZombieDied(ABFZombie* Z);
	void Say(const FText& Line, float Seconds);

	const BFCore::FMission& GetMission() const { return Mission; }
	float GetThreat() const { return Mission.Threat(); }
	FText Objective() const;
	FText Caption() const { return CaptionLeft > 0.f ? CaptionText : FText::GetEmpty(); }
	float EndFade() const { return EndT; }

private:
	void WakeKing();
	/** Lights at the ranger station come on with the relay, so you can see where to go from across the bog. */
	void StationPower(bool bOn);
	void DirectorTick(float Dt);
	void SpawnTick(float Dt);
	void SpawnOne(bool bAllowDormant);
	void QueueLog(int32 Index);

	BFCore::FMission Mission;
	BFCore::FRng Rng{1u};
	TWeakObjectPtr<ABFForest> Forest;
	UPROPERTY() TArray<TObjectPtr<ABFZombie>> Zombies;
	struct FLine { FText Text; float Seconds; };
	TArray<FLine> Lines;
	FText CaptionText;
	float CaptionLeft = 0.f, FlowTimer = 0.f, SpawnTimer = 0.f, EndT = 0.f, AmbientTimer = 12.f;
	int32 LastSpot = -1;
	UPROPERTY() TObjectPtr<ABFCar> Car;
	UPROPERTY() TObjectPtr<ABFKing> King;
	float KingTimer = -1.f, CueStep = 0.f, LastHealth = 100.f;
	int32 CueSteps = 0, LastShots = 0;
	FVector CueAt = FVector::ZeroVector;
	BFCore::FDirector Director;
	/** Turns the light tagged Sun. Its yaw comes from the level: it points down the last stretch of the road. */
	void DawnTick(float Dt);
	BFCore::FDawn Dawn;
	UPROPERTY() TObjectPtr<ADirectionalLight> Sun;
};
