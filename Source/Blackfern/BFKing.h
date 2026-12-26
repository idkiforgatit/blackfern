// The Mired King. He cannot be killed, only slowed. He follows the trail you leave.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BFCore.h"
#include "BFKing.generated.h"

class UAnimSequence;
class UAudioComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

UCLASS()
class BLACKFERN_API ABFKing : public AActor
{
	GENERATED_BODY()
public:
	ABFKing();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	float TraceBody(const FVector& From, const FVector& Dir, float MaxDist) const;
	void TakeBullet(const FVector& Where);

private:
	void PlayClip(const TCHAR* Clip, bool bLoop, float Fade);
	UPROPERTY() TObjectPtr<USceneComponent> Base;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Skin;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Crown;
	UPROPERTY() TMap<FName, TObjectPtr<UAnimSequence>> Clips;
	UPROPERTY() TObjectPtr<UAudioComponent> Breath;
	TArray<FVector> Crumbs;
	enum class EDo : uint8 { Rise, Hunt, Strike, Halt } Do = EDo::Rise;
	float T = 0.f, Slowed = 0.f, Speed = 0.f, StepTimer = 0.f, RoarTimer = 5.f, GroundZ = 0.f, StrikeWait = 0.f;
	bool bLanded = false;
	FName Now = NAME_None;
};
